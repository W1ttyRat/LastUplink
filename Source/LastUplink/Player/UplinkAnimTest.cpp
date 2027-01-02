// Checks that the animated body is where the hit volumes are in every stance, and that the forest map dresses players in the ghillie suit.

#include "Misc/AutomationTest.h"

#if WITH_AUTOMATION_TESTS

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Tests/AutomationCommon.h"
#include "UplinkCharacter.h"
#include "UplinkRules.h"
#include "UplinkWeaponData.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FUplinkStanceTest, "LastUplink.Character.Stances", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

void FUplinkStanceTest::GetTests(TArray<FString>& OutNames, TArray<FString>& OutCommands) const
{
	for (const TCHAR* Map : { TEXT("Arena"), TEXT("Forest") })
	{
		OutNames.Add(Map);
		OutCommands.Add(FString(TEXT("/Game/Uplink/Maps/Lvl_")) + Map);
	}
}

bool FUplinkStanceTest::RunTest(const FString& Map)
{
	if (!TestTrue("The map opens", AutomationOpenMap(Map)))
	{
		return false;
	}
	// Standing, crouching and lying, one after another
	const TSharedRef<TWeakObjectPtr<AUplinkCharacter>> Body = MakeShared<TWeakObjectPtr<AUplinkCharacter>>();
	for (int32 Stance = 0; Stance < 3; ++Stance)
	{
		AddCommand(new FFunctionLatentCommand([this, Body, Stance]()
		{
			UWorld* World = AutomationCommon::GetAnyGameWorld();
			if (!TestNotNull("World", World))
			{
				return true;
			}
			if (Stance == 0)
			{
				UClass* Class = LoadClass<AUplinkCharacter>(nullptr, TEXT("/Game/Uplink/Blueprints/BP_UplinkCharacter.BP_UplinkCharacter_C"));
				// The player's own body may be on one of the other starts
				TActorIterator<APlayerStart> Start(World);
				while (Start && Start->PlayerStartTag != FName("Target"))
				{
					++Start;
				}
				if (!TestTrue("A free spot", !!Start))
				{
					return true;
				}
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				*Body = World->SpawnActor<AUplinkCharacter>(Class, FTransform(Start->GetActorRotation(), Start->GetActorLocation()), Params);
				if (!TestTrue("A character", Body->IsValid()))
				{
					return true;
				}
				(*Body)->GetCharacterMovement()->bRunPhysicsWithNoController = true;
				(*Body)->GetCharacterMovement()->SetDefaultMovementMode();
				(*Body)->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				(*Body)->InitForRound(1, { LoadObject<UUplinkWeaponData>(nullptr, TEXT("/Game/Uplink/Weapons/DA_Rifle.DA_Rifle")) }, {}, 0.f);
			}
			else if (Body->IsValid())
			{
				Stance == 1 ? (*Body)->ToggleCrouch() : (*Body)->ToggleProne();
			}
			return true;
		}));
		AddCommand(new FWaitLatentCommand(1.5f));
		AddCommand(new FFunctionLatentCommand([this, Body, Stance, Map]()
		{
			if (!TestTrue("The character is still there", Body->IsValid()))
			{
				return true;
			}
			const AUplinkCharacter& Character = **Body;
			const USkeletalMeshComponent* Mesh = Character.GetMesh();
			const FString Name = Stance == 0 ? TEXT("Standing") : Stance == 1 ? TEXT("Crouching") : TEXT("Lying");
			TestEqual(Name + " is the stance", Character.IsProne() ? 2 : Character.IsCrouched() ? 1 : 0, Stance);
			TestEqual(Name + " outfit", Mesh->GetSkeletalMeshAsset()->GetName(), FString(Map.EndsWith(TEXT("Forest")) ? TEXT("SKM_Ghillie") : TEXT("SKM_Soldier")));

			// The head bone is at the base of the skull, so the middle of the head is 9 cm further along
			const FTransform HeadBone = Mesh->GetSocketTransform("head");
			const FVector Head = HeadBone.GetLocation() + HeadBone.GetUnitAxis(EAxis::X) * 9.f;
			const float HalfHeight = Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const FVector Prone = Stance == 2 ? Character.GetActorForwardVector() : FVector::ZeroVector;
			const auto Hits = [&](const FVector& At, bool& bHead)
			{
				float Distance;
				// Across the body
				const FVector Side = Character.GetActorRightVector() * 200.f;
				return UplinkRules::TraceBody(At - Side, At + Side, Character.GetActorLocation(), HalfHeight, bHead, Distance, Prone);
			};
			bool bHead = false;
			const FVector Local = Character.GetActorTransform().InverseTransformPosition(Head) + FVector(0.f, 0.f, HalfHeight);
			TestTrue(FString::Printf(TEXT("%s head at %s is hit as a head"), *Name, *Local.ToCompactString()), Hits(Head, bHead) && bHead);
			for (const TCHAR* Bone : { TEXT("pelvis"), TEXT("spine_03"), TEXT("calf_l"), TEXT("calf_r") })
			{
				const FVector At = Mesh->GetSocketLocation(Bone);
				const FVector AtLocal = Character.GetActorTransform().InverseTransformPosition(At) + FVector(0.f, 0.f, HalfHeight);
				TestTrue(FString::Printf(TEXT("%s %s at %s is hit"), *Name, Bone, *AtLocal.ToCompactString()), Hits(At, bHead));
			}
			for (const TCHAR* Bone : { TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r"), TEXT("calf_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r") })
			{
				const float Height = Mesh->GetSocketLocation(Bone).Z - Character.GetActorLocation().Z + HalfHeight;
				TestTrue(FString::Printf(TEXT("%s %s is above the ground, at %.1f"), *Name, Bone, Height), Height > 2.f);
			}
			return true;
		}));
	}
	return true;
}

#endif
