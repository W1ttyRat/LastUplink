// Animates the player model in code. The state is read on the game thread in PreUpdate, the pose is made on a worker thread in Evaluate.
// Poses are worked out in the mesh's own space: +Y is ahead, +X is the character's left, +Z is up, and the origin is between the feet.

#include "UplinkAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UplinkCharacter.h"
#include "UplinkWeaponData.h"

namespace
{
	// How fast the clips' feet move at normal speed
	constexpr float WalkClipSpeed = 300.f;
	constexpr float JogClipSpeed = 610.f;
	constexpr float JogFrom = 450.f;
	constexpr float CrawlLength = 75.f; // ground covered by one left and right pull

	FQuat TipForward(float Degrees)
	{
		return FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Degrees));
	}

	struct FPlayingClip
	{
		const UAnimSequenceBase* Clip = nullptr;
		float Time = 0.f;
		float Weight = 0.f;
	};

	/** A whole pose in the mesh's space, with the edits we need */
	struct FBodyPose
	{
		TArray<FTransform, TInlineAllocator<100>> Bones;
		TArray<int32, TInlineAllocator<100>> Parents;

		explicit FBodyPose(const FCompactPose& Local)
		{
			const FBoneContainer& Container = Local.GetBoneContainer();
			for (const FCompactPoseBoneIndex Bone : Local.ForEachBoneIndex())
			{
				const int32 Parent = Container.GetParentBoneIndex(Bone).GetInt();
				Parents.Add(Parent);
				Bones.Add(Parent == INDEX_NONE ? Local[Bone] : Local[Bone] * Bones[Parent]);
			}
		}

		FTransform Local(int32 Bone) const
		{
			return Parents[Bone] == INDEX_NONE ? Bones[Bone] : Bones[Bone].GetRelativeTransform(Bones[Parents[Bone]]);
		}

		FVector At(int32 Bone) const { return Bones[Bone].GetLocation(); }

		/** Parents always come before their children */
		template <typename TEdit>
		void EditFrom(int32 First, TEdit Edit)
		{
			TBitArray<TInlineAllocator<4>> Below(false, Bones.Num());
			for (int32 Bone = First; Bone < Bones.Num(); ++Bone)
			{
				if (Bone == First || (Parents[Bone] != INDEX_NONE && Below[Parents[Bone]]))
				{
					Below[Bone] = true;
					Edit(Bones[Bone]);
				}
			}
		}

		void Move(int32 Bone, const FVector& Offset)
		{
			EditFrom(Bone, [&Offset](FTransform& Each) { Each.AddToTranslation(Offset); });
		}

		void TurnAround(int32 Bone, const FVector& Pivot, const FQuat& Turn)
		{
			EditFrom(Bone, [&Pivot, &Turn](FTransform& Each)
			{
				Each.SetLocation(Pivot + Turn.RotateVector(Each.GetLocation() - Pivot));
				Each.SetRotation((Turn * Each.GetRotation()).GetNormalized());
			});
		}

		void Turn(int32 Bone, const FQuat& Turn) { TurnAround(Bone, At(Bone), Turn); }

		/** Bends an arm or a leg so its end reaches the target, with the elbow or knee towards Pole */
		void Reach(const int32 (&Limb)[3], const FTransform& Target, const FVector& Pole)
		{
			const FVector Root = At(Limb[0]);
			const double Upper = FVector::Dist(Root, At(Limb[1]));
			const double Lower = FVector::Dist(At(Limb[1]), At(Limb[2]));
			const FVector Direction = (Target.GetLocation() - Root).GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector);
			const double Distance = FMath::Clamp(FVector::Dist(Target.GetLocation(), Root), FMath::Abs(Upper - Lower) + 1.0, (Upper + Lower) * 0.998);
			const double Cosine = FMath::Clamp((Upper * Upper + Distance * Distance - Lower * Lower) / (2.0 * Upper * Distance), -1.0, 1.0);
			const FVector Side = FVector::VectorPlaneProject(Pole, Direction).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
			const FVector Joint = Root + Direction * Upper * Cosine + Side * Upper * FMath::Sqrt(1.0 - Cosine * Cosine);

			Turn(Limb[0], FQuat::FindBetweenVectors(At(Limb[1]) - Root, Joint - Root));
			Turn(Limb[1], FQuat::FindBetweenVectors(At(Limb[2]) - At(Limb[1]), Root + Direction * Distance - At(Limb[1])));
			Turn(Limb[2], Target.GetRotation() * Bones[Limb[2]].GetRotation().Inverse());
		}
	};

	/** Where the bones we edit are in the current pose */
	struct FBodyBones
	{
		uint16 Container = 0;
		bool bValid = false;
		int32 Pelvis, Spine[5], Neck[2], Head, Clavicle[2];
		int32 Arm[2][3], Leg[2][3];			// left, right
		int32 ForearmTwist[2][2];			// near the wrist, near the elbow

		void Find(const FBoneContainer& Required)
		{
			if (Container == Required.GetSerialNumber())
			{
				return;
			}
			Container = Required.GetSerialNumber();
			bValid = true;
			const auto Get = [this, &Required](const FString& Name)
			{
				const int32 Bone = Required.GetPoseBoneIndexForBoneName(FName(Name));
				const int32 Index = Bone == INDEX_NONE ? INDEX_NONE : Required.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bone)).GetInt();
				bValid &= Index != INDEX_NONE;
				return Index;
			};
			Pelvis = Get(TEXT("pelvis"));
			Head = Get(TEXT("head"));
			for (int32 Index = 0; Index < 5; ++Index)
			{
				Spine[Index] = Get(FString::Printf(TEXT("spine_%02d"), Index + 1));
			}
			Neck[0] = Get(TEXT("neck_01"));
			Neck[1] = Get(TEXT("neck_02"));
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FString End = Side == 0 ? TEXT("_l") : TEXT("_r");
				Clavicle[Side] = Get(TEXT("clavicle") + End);
				Arm[Side][0] = Get(TEXT("upperarm") + End);
				Arm[Side][1] = Get(TEXT("lowerarm") + End);
				Arm[Side][2] = Get(TEXT("hand") + End);
				Leg[Side][0] = Get(TEXT("thigh") + End);
				Leg[Side][1] = Get(TEXT("calf") + End);
				Leg[Side][2] = Get(TEXT("foot") + End);
				ForearmTwist[Side][0] = Get(TEXT("lowerarm_twist_01") + End);
				ForearmTwist[Side][1] = Get(TEXT("lowerarm_twist_02") + End);
			}
		}
	};

	/** Blends in a pose, where Weight is its part of the result */
	void BlendIn(FCompactPose& Pose, const FCompactPose& Other, float Weight)
	{
		for (const FCompactPoseBoneIndex Bone : Pose.ForEachBoneIndex())
		{
			Pose[Bone].BlendWith(Other[Bone], Weight);
		}
	}
}

struct FUplinkAnimProxy : public FAnimInstanceProxy
{
	explicit FUplinkAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	// First person arms
	FPlayingClip Single;
	FVector ShoulderShift = FVector::ZeroVector, HandShift = FVector::ZeroVector;

	// Body, all read from the character
	TArray<FPlayingClip> Legs;	// idle, falling and the walking clips that are fading in or out
	FPlayingClip Idle, Reload;
	float Crouch = 0.f, Prone = 0.f, Moving = 0.f, Sprint = 0.f, Pitch = 0.f, Kick = 0.f, Dip = 0.f, Crawl = 0.f;
	bool bWasFalling = false;
	FBodyBones Find;

	virtual void PreUpdate(UAnimInstance* Instance, float DeltaTime) override
	{
		FAnimInstanceProxy::PreUpdate(Instance, DeltaTime);
		if (Single.Clip)
		{
			Single.Time = FMath::Fmod(Single.Time + DeltaTime, Single.Clip->GetPlayLength());
			return;
		}
		const AUplinkCharacter* Character = Cast<AUplinkCharacter>(Instance->GetOwningActor());
		const UUplinkWeaponData* Weapon = Character ? Character->GetWeapon() : nullptr;
		if (!Weapon || !Character->IsAlive())
		{
			return;
		}

		const FVector Velocity = Character->GetActorRotation().UnrotateVector(Character->GetVelocity());
		const float Speed = Velocity.Size2D();
		const bool bFalling = Character->GetCharacterMovement()->IsFalling();
		const bool bProne = Character->IsProne();
		if (bWasFalling && !bFalling)
		{
			Dip = 1.f;
		}
		bWasFalling = bFalling;
		const auto Step = [DeltaTime](float& Value, float Target, float Seconds) { Value = FMath::FInterpConstantTo(Value, Target, DeltaTime, 1.f / Seconds); };
		Step(Crouch, Character->IsCrouched() && !bProne ? 1.f : 0.f, 0.2f);
		Step(Prone, bProne ? 1.f : 0.f, 0.35f);
		Step(Moving, Speed > 20.f ? 1.f : 0.f, 0.15f);
		Step(Sprint, Speed > JogFrom && !bFalling ? 1.f : 0.f, 0.2f);
		Step(Dip, 0.f, 0.3f);
		Kick = Character->GetGunKick();
		Pitch = FMath::FInterpTo(Pitch, FRotator::NormalizeAxis(Character->GetBaseAimRotation().Pitch), DeltaTime, 20.f);
		Crawl = FMath::Fmod(Crawl + Speed * DeltaTime / CrawlLength, 1.f);

		// One clip is wanted at a time, the others fade out. Keys only give eight directions, and the clips take different
		// numbers of steps, so mixing neighbours would only blur the feet.
		const bool bJog = Speed > JogFrom;
		const TArray<TObjectPtr<UAnimSequenceBase>>& Clips = bJog ? Weapon->JogAnims : Weapon->WalkAnims;
		const int32 Direction = FMath::RoundToInt32(FMath::RadiansToDegrees(FMath::Atan2(Velocity.Y, Velocity.X)) / 45.f) & 7;
		const UAnimSequenceBase* Wanted = Weapon->IdleAnim;
		if (bFalling)
		{
			Wanted = Weapon->FallAnim;
		}
		else if (Speed > 20.f && !bProne && Clips.IsValidIndex(Direction))
		{
			Wanted = Clips[Direction];
		}
		if (Wanted && !Legs.ContainsByPredicate([Wanted](const FPlayingClip& Each) { return Each.Clip == Wanted; }))
		{
			const bool bFirst = Legs.IsEmpty();
			// Keep the stride going when only the direction changes
			const FPlayingClip* Strongest = Algo::MaxElementBy(Legs, &FPlayingClip::Weight);
			Legs.Add({ Wanted, Strongest ? Strongest->Time / Strongest->Clip->GetPlayLength() * Wanted->GetPlayLength() : 0.f, bFirst ? 1.f : 0.f });
		}
		for (FPlayingClip& Each : Legs)
		{
			const bool bWalks = Weapon->WalkAnims.Contains(Each.Clip);
			const bool bJogs = Weapon->JogAnims.Contains(Each.Clip);
			const float Rate = bWalks ? Speed / WalkClipSpeed : bJogs ? Speed / JogClipSpeed : 1.f;
			Each.Time = FMath::Fmod(Each.Time + DeltaTime * FMath::Min(Rate, 1.6f), Each.Clip->GetPlayLength());
			Step(Each.Weight, Each.Clip == Wanted ? 1.f : 0.f, 0.15f);
		}
		Legs.RemoveAll([](const FPlayingClip& Each) { return Each.Weight <= 0.f; });

		Idle.Clip = Weapon->IdleAnim;
		Idle.Time = Idle.Clip ? FMath::Fmod(Idle.Time + DeltaTime, Idle.Clip->GetPlayLength()) : 0.f;
		if (Character->IsReloadShown() && Weapon->ReloadAnim)
		{
			if (Reload.Clip != Weapon->ReloadAnim || Reload.Weight <= 0.f)
			{
				Reload = { Weapon->ReloadAnim, 0.f, 0.f };
			}
			Reload.Time = FMath::Min(Reload.Time + DeltaTime * Reload.Clip->GetPlayLength() / FMath::Max(Character->GetStats().ReloadSeconds, 0.1f), Reload.Clip->GetPlayLength());
			Step(Reload.Weight, 1.f, 0.2f);
		}
		else
		{
			Step(Reload.Weight, 0.f, 0.2f);
		}
	}

	static void Sample(const FPlayingClip& Playing, FPoseContext& Out)
	{
		FAnimationPoseData Data(Out);
		Playing.Clip->GetAnimationPose(Data, FAnimExtractContext(static_cast<double>(Playing.Time)));
		// The clips move the root, here the character does
		const FCompactPoseBoneIndex Root(0);
		Out.Pose[Root] = Out.Pose.GetRefPose(Root);
	}

	/** Spreads a turned wrist along the forearm, so the sleeve does not wring at the glove */
	void UntwistForearms(FCompactPose& Pose) const
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FCompactPoseBoneIndex Hand(Find.Arm[Side][2]);
			FQuat Swing, Twist;
			(Pose.GetRefPose(Hand).GetRotation().Inverse() * Pose[Hand].GetRotation()).ToSwingTwist(FVector::XAxisVector, Swing, Twist);
			const double Angle = FMath::UnwindRadians(Twist.GetTwistAngle(FVector::XAxisVector));
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const FCompactPoseBoneIndex Bone(Find.ForearmTwist[Side][Index]);
				Pose[Bone].SetRotation(Pose.GetRefPose(Bone).GetRotation() * FQuat(FVector::XAxisVector, Angle * (Index == 0 ? 0.67 : 0.33)));
			}
		}
	}

	virtual bool Evaluate(FPoseContext& Output) override
	{
		Output.ResetToRefPose();
		Find.Find(Output.Pose.GetBoneContainer());
		if (Single.Clip)
		{
			Sample(Single, Output);
			if (Find.bValid)
			{
				if (!HandShift.IsNearlyZero() || !ShoulderShift.IsNearlyZero())
				{
					FBodyPose Body(Output.Pose);
					FTransform Hand = Body.Bones[Find.Arm[0][2]];
					Hand.AddToTranslation(HandShift);
					Body.Move(Find.Clavicle[0], ShoulderShift);
					Body.Reach(Find.Arm[0], Hand, FVector(0.5f, 0.f, -1.f));
					for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
					{
						Output.Pose[Bone] = Body.Local(Bone.GetInt());
					}
					Output.Pose.NormalizeRotations();
				}
				UntwistForearms(Output.Pose);
			}
			return true;
		}
		if (!Idle.Clip || Legs.IsEmpty())
		{
			return true;
		}

		// Legs from the walking clips, and the upper body from the idle one, so the gun stays on target
		float Total = 0.f;
		for (const FPlayingClip& Each : Legs)
		{
			FPoseContext Other(Output);
			Sample(Each, Other);
			Total += Each.Weight;
			BlendIn(Output.Pose, Other.Pose, Total > 0.f ? Each.Weight / Total : 1.f);
		}
		Output.Pose.NormalizeRotations();
		if (!Find.bValid)
		{
			return true;
		}
		FPoseContext Upper(Output);
		Sample(Idle, Upper);
		if (Reload.Weight > 0.f)
		{
			FPoseContext Other(Output);
			Sample(Reload, Other);
			BlendIn(Upper.Pose, Other.Pose, FMath::SmoothStep(0.f, 1.f, Reload.Weight));
		}
		BlendIn(Upper.Pose, Output.Pose, Sprint * (1.f - Reload.Weight));
		Upper.Pose.NormalizeRotations();

		const FBodyPose UpperBody(Upper.Pose);
		FBodyPose Body(Output.Pose);
		const int32 Waist = Find.Spine[0];
		const FTransform Onto = UpperBody.Bones[Waist].Inverse() * FTransform(UpperBody.Bones[Waist].GetRotation(), Body.At(Waist));
		for (int32 Bone = Waist; Bone < Body.Bones.Num(); ++Bone)
		{
			if (Bone == Waist || IsBelow(Body, Bone, Waist))
			{
				Body.Bones[Bone] = UpperBody.Bones[Bone] * Onto;
			}
		}

		const FBodyPose Lying = Prone > 0.f ? LieDown(Output.Pose, UpperBody) : Body;
		if (Prone < 1.f)
		{
			CrouchDown(Body);
			AimUpOrDown(Body);
			Recoil(Body);
		}
		const float Down = FMath::SmoothStep(0.f, 1.f, Prone);
		for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
		{
			FTransform Local = Body.Local(Bone.GetInt());
			if (Down > 0.f)
			{
				Local.BlendWith(Lying.Local(Bone.GetInt()), Down);
			}
			Local.NormalizeRotation();
			Output.Pose[Bone] = Local;
		}
		UntwistForearms(Output.Pose);
		return true;
	}

	static bool IsBelow(const FBodyPose& Body, int32 Bone, int32 Above)
	{
		while (Bone > Above)
		{
			Bone = Body.Parents[Bone];
		}
		return Bone == Above;
	}

	/** The back bends part of the way, and the arms and head do the rest */
	void AimUpOrDown(FBodyPose& Body) const
	{
		for (const int32 Bone : Find.Spine)
		{
			Body.Turn(Bone, TipForward(-Pitch * 0.55f / 5.f));
		}
		const FVector Chest = Body.At(Find.Spine[4]);
		for (const int32 Bone : { Find.Clavicle[0], Find.Clavicle[1], Find.Neck[0] })
		{
			Body.TurnAround(Bone, Chest, TipForward(-Pitch * 0.45f));
		}
	}

	void Recoil(FBodyPose& Body) const
	{
		const FVector Chest = Body.At(Find.Spine[4]);
		for (const int32 Bone : Find.Clavicle)
		{
			Body.TurnAround(Bone, Chest, TipForward(-2.f * Kick));
			Body.Move(Bone, FVector(0.f, -2.5f * Kick, 0.f));
		}
	}

	/** Squats with the back bent, down on the right knee when still. Also softens landings. */
	void CrouchDown(FBodyPose& Body) const
	{
		const float Low = FMath::SmoothStep(0.f, 1.f, Crouch);
		const float Bend = FMath::Sin(Dip * UE_PI) * (1.f - Low);
		if (Low <= 0.f && Bend <= 0.f)
		{
			return;
		}
		FTransform Feet[2] = { Body.Bones[Find.Leg[0][2]], Body.Bones[Find.Leg[1][2]] };

		Body.Turn(Find.Pelvis, TipForward(40.f * Low + 8.f * Bend));
		Body.Move(Find.Pelvis, FVector(0.f, -10.f * Low - 3.f * Bend, -52.f * Low - 14.f * Bend));
		for (int32 Index = 1; Index < 5; ++Index)
		{
			Body.Turn(Find.Spine[Index], TipForward(-7.f * Low - 2.f * Bend));
		}
		const FVector Chest = Body.At(Find.Spine[4]);
		for (const int32 Bone : { Find.Clavicle[0], Find.Clavicle[1], Find.Neck[0] })
		{
			Body.TurnAround(Bone, Chest, TipForward(-12.f * Low));
		}

		const float Kneel = Low * (1.f - Moving);
		const FVector KneelAt[2] = { FVector(15.f, 16.f, 8.f), FVector(-15.f, -46.f, 14.f) };
		for (int32 Side = 0; Side < 2; ++Side)
		{
			// The heels come up as the knees bend
			const float Heel = FMath::Lerp(18.f * Low, Side == 0 ? 0.f : 55.f, Kneel);
			FTransform& Foot = Feet[Side];
			Foot.AddToTranslation(FVector(0.f, 0.f, 4.f * Low));
			Foot.SetLocation(FMath::Lerp(Foot.GetLocation(), KneelAt[Side], Kneel));
			Foot.SetRotation(TipForward(Heel) * Foot.GetRotation());
			const float Out = Side == 0 ? 1.f : -1.f;
			Body.Reach(Find.Leg[Side], Foot, FVector(0.35f * Out, 1.f, Side == 1 ? -0.9f * Kneel : 0.f));
		}
	}

	/** Flat on the belly and up on the elbows. Made from the resting pose, with only the grip taken from the clips. */
	FBodyPose LieDown(const FCompactPose& Pose, const FBodyPose& Upper) const
	{
		FCompactPose Rest;
		Rest.SetBoneContainer(&Pose.GetBoneContainer());
		Rest.ResetToRefPose();
		const FBodyPose Straight(Rest);
		// Take over the fingers, whose parents are the hands
		for (const FCompactPoseBoneIndex Bone : Rest.ForEachBoneIndex())
		{
			if (IsBelow(Straight, Bone.GetInt(), Find.Arm[0][2]) || IsBelow(Straight, Bone.GetInt(), Find.Arm[1][2]))
			{
				Rest[Bone] = Upper.Local(Bone.GetInt());
			}
		}
		FBodyPose Body(Rest);

		const float Cycle = Crawl * UE_TWO_PI;
		const float Crawling = Moving;
		const float Sway = FMath::Sin(Cycle) * Crawling;
		const float Look = FMath::Clamp(Pitch, -12.f, 40.f);

		Body.Move(Find.Pelvis, FVector(0.f, -31.f, 13.f) - Body.At(Find.Pelvis));
		Body.Turn(Find.Pelvis, FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(5.f * Sway)) * TipForward(92.f));
		for (const int32 Bone : Find.Spine)
		{
			Body.Turn(Bone, TipForward(-3.f));
		}
		Body.Turn(Find.Neck[0], TipForward(-18.f));
		Body.Turn(Find.Neck[1], TipForward(-14.f));
		Body.Turn(Find.Head, TipForward(-38.f - Look * 0.6f));

		const FVector Head = Body.At(Find.Head);
		const FVector UpperHead = Upper.At(Find.Head);
		const FQuat Aim = TipForward(-Look);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float Out = Side == 0 ? 1.f : -1.f;
			const FTransform& Grip = Upper.Bones[Find.Arm[Side][2]];
			const FVector FromHead = Grip.GetLocation() - UpperHead + FVector(0.f, 4.f - 2.5f * Kick, 9.f);
			FTransform Hand(Aim * Grip.GetRotation(), Head + Aim.RotateVector(FromHead) + FVector(0.f, 5.f * FMath::Cos(Cycle) * Crawling, 0.f));
			Body.Reach(Find.Arm[Side], Hand, FVector(0.8f * Out, 0.1f, -1.f));

			// Each leg pulls up in turn, knee out to the side
			const float Pull = FMath::Max(0.f, FMath::Sin(Cycle + (Side == 0 ? 0.f : UE_PI))) * Crawling;
			const FQuat Toes = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(-18.f * Out)) * TipForward(150.f);
			const FTransform Foot(Toes * Straight.Bones[Find.Leg[Side][2]].GetRotation(), FVector((17.f + 7.f * Pull) * Out, -119.f + 26.f * Pull, 9.f));
			Body.Reach(Find.Leg[Side], Foot, FVector(Out, 0.3f, -0.15f));
		}
		return Body;
	}
};

FAnimInstanceProxy* UUplinkAnimInstance::CreateAnimInstanceProxy()
{
	return new FUplinkAnimProxy(this);
}

void UUplinkAnimInstance::PlayClip(UAnimSequenceBase* Clip)
{
	GetProxyOnGameThread<FUplinkAnimProxy>().Single = { Clip, 0.f, 1.f };
}

void UUplinkAnimInstance::MoveLeftArm(const FVector& Shoulder, const FVector& Hand)
{
	FUplinkAnimProxy& Proxy = GetProxyOnGameThread<FUplinkAnimProxy>();
	Proxy.ShoulderShift = Shoulder;
	Proxy.HandShift = Hand;
}
