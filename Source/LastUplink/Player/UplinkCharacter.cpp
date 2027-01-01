// The networked player: health, guns and shooting.

#include "UplinkCharacter.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EnhancedInputComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "LastUplink.h"
#include "Net/UnrealNetwork.h"
#include "UplinkGameMode.h"
#include "UplinkGameState.h"
#include "UplinkMovementComponent.h"
#include "UplinkPlayerController.h"
#include "UplinkRules.h"
#include "UplinkWeaponData.h"

namespace
{
	constexpr float ShotRange = 20000.f;
	constexpr double SwitchSeconds = 0.4;
	constexpr double ShotTimeTolerance = 0.2;	// network jitter the host accepts
	constexpr float OriginTolerance = 200.f;	// how far the owner's eye may be from where the host has it
	const FName GunSocket("HandGrip_R");
	const FName ArmsSlot("Arms");
}

AUplinkCharacter::AUplinkCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UUplinkMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	bAlwaysRelevant = true; // four players on one small map
	SetNetUpdateFrequency(60.f);
	BaseEyeHeight = 78.f;
	CrouchedEyeHeight = 42.f;

	FirstPersonGun = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("First Person Gun"));
	FirstPersonGun->SetupAttachment(GetFirstPersonMesh(), GunSocket);
	FirstPersonGun->SetCollisionProfileName(FName("NoCollision"));
	FirstPersonGun->SetOnlyOwnerSee(true);
	FirstPersonGun->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;

	ThirdPersonGun = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Third Person Gun"));
	ThirdPersonGun->SetupAttachment(GetMesh(), GunSocket);
	ThirdPersonGun->SetCollisionProfileName(FName("NoCollision"));
	ThirdPersonGun->SetOwnerNoSee(true);
	ThirdPersonGun->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;

	MuzzleFlash = CreateDefaultSubobject<UPointLightComponent>(TEXT("Muzzle Flash"));
	MuzzleFlash->SetupAttachment(GetCapsuleComponent());
	MuzzleFlash->SetRelativeLocation(FVector(90.f, 15.f, 60.f));
	MuzzleFlash->SetLightColor(FLinearColor(1.f, 0.7f, 0.35f));
	MuzzleFlash->SetIntensity(6000.f);
	MuzzleFlash->SetAttenuationRadius(500.f);
	MuzzleFlash->SetCastShadows(false);
	MuzzleFlash->SetVisibility(false);
}

void AUplinkCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AUplinkCharacter, Health);
	DOREPLIFETIME(AUplinkCharacter, Armour);
	DOREPLIFETIME(AUplinkCharacter, Team);
	DOREPLIFETIME(AUplinkCharacter, Weapons);
	DOREPLIFETIME(AUplinkCharacter, ReplicatedSlot);
	DOREPLIFETIME_CONDITION(AUplinkCharacter, bReplicatedAiming, COND_SkipOwner);
}

UUplinkMovementComponent* AUplinkCharacter::Movement() const
{
	return CastChecked<UUplinkMovementComponent>(GetCharacterMovement());
}

const UUplinkWeaponData* AUplinkCharacter::GetWeapon() const
{
	return Weapons.IsValidIndex(Slot) ? Weapons[Slot] : nullptr;
}

bool AUplinkCharacter::IsAiming() const
{
	return IsAlive() && !IsReloading() && (GetLocalRole() == ROLE_SimulatedProxy ? bReplicatedAiming : Movement()->bWantsToAim);
}

bool AUplinkCharacter::CanShootNow() const
{
	const AUplinkGameState* GS = GetWorld()->GetGameState<AUplinkGameState>();
	return IsAlive() && GS && GS->CanShoot();
}

// --- Setup and weapons ---

void AUplinkCharacter::InitForRound(uint8 InTeam, const TArray<UUplinkWeaponData*>& Loadout, float InArmour)
{
	Team = InTeam;
	Armour = InArmour;
	Weapons.Reset();
	for (UUplinkWeaponData* Weapon : Loadout)
	{
		if (ensureMsgf(Weapon, TEXT("The game mode is missing a weapon asset")))
		{
			Weapons.Add(Weapon);
		}
	}
	ReplicatedSlot = FMath::Max(0, Weapons.Num() - 1); // the best gun is last
	OnRep_Weapons();
}

void AUplinkCharacter::OnRep_Weapons()
{
	Ammo.Reset();
	for (const UUplinkWeaponData* Weapon : Weapons)
	{
		Ammo.Add(Weapon ? Weapon->Stats.MagazineSize : 0);
	}
	Slot = ReplicatedSlot;
	ApplyWeaponVisuals();
}

void AUplinkCharacter::OnRep_Slot()
{
	// The owner already switched locally
	if (GetLocalRole() == ROLE_SimulatedProxy)
	{
		Slot = ReplicatedSlot;
		ApplyWeaponVisuals();
	}
}

void AUplinkCharacter::ApplyWeaponVisuals()
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (!Weapon || bDeathShown)
	{
		return;
	}
	FirstPersonGun->SetSkeletalMeshAsset(Weapon->Mesh);
	ThirdPersonGun->SetSkeletalMeshAsset(Weapon->Mesh);
	GetFirstPersonMesh()->SetAnimInstanceClass(Weapon->FirstPersonAnim);
	// The template's arm animation only finds these on ShooterCharacter. Without them the gun keeps its spawn direction.
	if (UAnimInstance* Anim = GetFirstPersonMesh()->GetAnimInstance())
	{
		const auto SetReference = [Anim](const TCHAR* Name, UObject* Value)
		{
			if (const FObjectProperty* Property = FindFProperty<FObjectProperty>(Anim->GetClass(), Name); Property && Value->IsA(Property->PropertyClass))
			{
				Property->SetObjectPropertyValue_InContainer(Anim, Value);
			}
		};
		SetReference(TEXT("First Person Camera"), GetFirstPersonCameraComponent());
		SetReference(TEXT("First Person Mesh"), GetFirstPersonMesh());
	}
	GetMesh()->SetAnimInstanceClass(Weapon->ThirdPersonAnim);
}

void AUplinkCharacter::SetSlot(uint8 NewSlot)
{
	Slot = NewSlot;
	ReloadEndTime = 0.0;
	ApplyWeaponVisuals();
}

void AUplinkCharacter::SwitchWeapon()
{
	if (Weapons.Num() < 2 || !IsAlive())
	{
		return;
	}
	const uint8 NewSlot = (Slot + 1) % Weapons.Num();
	NextShotTime = GetWorld()->GetTimeSeconds() + SwitchSeconds;
	bTriggerHeld = false;
	if (!HasAuthority())
	{
		SetSlot(NewSlot);
	}
	ServerSetSlot(NewSlot);
}

void AUplinkCharacter::ServerSetSlot_Implementation(uint8 NewSlot)
{
	if (!Weapons.IsValidIndex(NewSlot) || !IsAlive())
	{
		return;
	}
	SetSlot(NewSlot);
	ReplicatedSlot = NewSlot;
	NextAllowedShot = GetWorld()->GetTimeSeconds() + SwitchSeconds;
}

void AUplinkCharacter::StartReload()
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (!Weapon || IsReloading() || !CanShootNow() || Ammo[Slot] >= Weapon->Stats.MagazineSize)
	{
		return;
	}
	ReloadEndTime = GetWorld()->GetTimeSeconds() + Weapon->Stats.ReloadSeconds;
	if (UAnimInstance* Anim = GetFirstPersonMesh()->GetAnimInstance(); Anim && Weapon->ReloadAnim)
	{
		const float Rate = Weapon->ReloadAnim->GetPlayLength() / Weapon->Stats.ReloadSeconds;
		Anim->PlaySlotAnimationAsDynamicMontage(Weapon->ReloadAnim, ArmsSlot, 0.15f, 0.2f, Rate);
	}
	ServerReload();
}

void AUplinkCharacter::ServerReload_Implementation()
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (Weapon && !IsReloading() && IsAlive() && Ammo[Slot] < Weapon->Stats.MagazineSize)
	{
		// Slightly early, so jitter does not refuse the owner's first shot after reloading
		ReloadEndTime = GetWorld()->GetTimeSeconds() + Weapon->Stats.ReloadSeconds - ShotTimeTolerance;
	}
}

void AUplinkCharacter::UpdateReload()
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (Weapon && IsReloading() && GetWorld()->GetTimeSeconds() >= ReloadEndTime)
	{
		ReloadEndTime = 0.0;
		Ammo[Slot] = Weapon->Stats.MagazineSize;
	}
}

// --- Input ---

void AUplinkCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		Input->BindAction(FireAction, ETriggerEvent::Started, this, &AUplinkCharacter::StartFire);
		Input->BindAction(FireAction, ETriggerEvent::Completed, this, &AUplinkCharacter::StopFire);
		Input->BindAction(ReloadAction, ETriggerEvent::Started, this, &AUplinkCharacter::StartReload);
		Input->BindAction(SwitchAction, ETriggerEvent::Started, this, &AUplinkCharacter::SwitchWeapon);
		Input->BindAction(CrouchAction, ETriggerEvent::Started, this, &AUplinkCharacter::ToggleCrouch);
		Input->BindActionValueLambda(AimAction, ETriggerEvent::Started, [this](const FInputActionValue&) { SetAim(true); });
		Input->BindActionValueLambda(AimAction, ETriggerEvent::Completed, [this](const FInputActionValue&) { SetAim(false); });
		Input->BindActionValueLambda(SprintAction, ETriggerEvent::Started, [this](const FInputActionValue&) { SetSprint(true); });
		Input->BindActionValueLambda(SprintAction, ETriggerEvent::Completed, [this](const FInputActionValue&) { SetSprint(false); });
	}
}

void AUplinkCharacter::DoAim(float Yaw, float Pitch)
{
	if (!IsAlive())
	{
		return;
	}
	// Keep the crosshair speed on screen the same while zoomed in
	float Scale = 1.f;
	if (const UUplinkWeaponData* Weapon = GetWeapon())
	{
		const float HipFOV = GetFirstPersonCameraComponent()->FieldOfView;
		const float FOV = FMath::Lerp(HipFOV, Weapon->Stats.AimFOV, AimAlpha);
		Scale = FMath::Tan(FMath::DegreesToRadians(FOV / 2.f)) / FMath::Tan(FMath::DegreesToRadians(HipFOV / 2.f));
	}
	Super::DoAim(Yaw * Scale, Pitch * Scale);
}

void AUplinkCharacter::DoMove(float Right, float Forward)
{
	if (IsAlive())
	{
		Super::DoMove(Right, Forward);
	}
}

void AUplinkCharacter::DoJumpStart()
{
	if (IsAlive())
	{
		UnCrouch();
		Super::DoJumpStart();
	}
}

void AUplinkCharacter::SetSprint(bool bOn)
{
	Movement()->bWantsToSprint = bOn;
	if (bOn)
	{
		UnCrouch();
	}
}

void AUplinkCharacter::SetAim(bool bOn)
{
	Movement()->bWantsToAim = bOn;
}

void AUplinkCharacter::ToggleCrouch()
{
	if (!IsAlive())
	{
		return;
	}
	if (IsCrouched())
	{
		UnCrouch();
	}
	else
	{
		Crouch();
	}
}

// --- Shooting ---

void AUplinkCharacter::StartFire()
{
	bTriggerHeld = IsAlive();
}

void AUplinkCharacter::UpdateFiring(float DeltaTime)
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (!bTriggerHeld || !Weapon || !CanShootNow() || IsReloading())
	{
		return;
	}
	Movement()->bWantsToSprint = false; // shooting stops a sprint
	if (Ammo[Slot] <= 0)
	{
		bTriggerHeld = false;
		StartReload();
		return;
	}
	const int32 MaxShots = Weapon->Stats.bAutomatic ? Ammo[Slot] : 1;
	const int32 Shots = UplinkRules::ConsumeShots(GetWorld()->GetTimeSeconds(), DeltaTime, 1.0 / Weapon->Stats.FireRate, NextShotTime, MaxShots);
	for (int32 Shot = 0; Shot < Shots; ++Shot)
	{
		FireOnce();
	}
	if (Shots > 0 && !Weapon->Stats.bAutomatic)
	{
		bTriggerHeld = false;
	}
}

float AUplinkCharacter::GetSpreadDegrees() const
{
	const FUplinkWeaponStats& Stats = GetWeapon()->Stats;
	const float MoveAlpha = FMath::Clamp(GetVelocity().Size() / Movement()->MaxWalkSpeed, 0.f, 1.f);
	return (IsAiming() ? Stats.AimSpread : Stats.HipSpread) + Stats.MoveSpread * MoveAlpha * (IsAiming() ? 0.3f : 1.f);
}

void AUplinkCharacter::FireOnce()
{
	APlayerController* Player = GetController<APlayerController>();
	if (!Player)
	{
		return;
	}
	FVector Origin;
	FRotator View;
	Player->GetPlayerViewPoint(Origin, View);
	const FVector Direction = Player->GetControlRotation().Vector();
	const FUplinkWeaponStats& Stats = GetWeapon()->Stats;
	++ShotSeed;

	// Show the shot now, the host's answer comes later
	const FVector End = Origin + UplinkRules::Spread(Direction, GetSpreadDegrees(), ShotSeed) * ShotRange;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(UplinkShotPreview), false, this);
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Origin, End, ECC_Visibility, Query);
	PlayShotEffects(bHit ? Hit.ImpactPoint : End, bHit);

	if (!HasAuthority())
	{
		--Ammo[Slot];
	}
	ServerFire(Origin, Direction, ShotSeed);

	FRotator Aim = Player->GetControlRotation();
	Aim.Pitch = FMath::ClampAngle(Aim.Pitch + Stats.RecoilPitch, -70.f, 80.f);
	Aim.Yaw += Stats.RecoilYaw * FMath::Sin(ShotSeed * 0.9f);
	Player->SetControlRotation(Aim);
	RecoilToRecover += Stats.RecoilPitch;
	LastShotTime = GetWorld()->GetTimeSeconds();
}

void AUplinkCharacter::UpdateRecoil(float DeltaTime)
{
	// Settle half of the kick back down shortly after the last shot
	if (RecoilToRecover <= 0.f || GetWorld()->GetTimeSeconds() - LastShotTime < 0.15)
	{
		return;
	}
	const float Step = FMath::Min(RecoilToRecover, 12.f * DeltaTime);
	RecoilToRecover -= Step;
	FRotator Aim = GetController()->GetControlRotation();
	Aim.Pitch -= Step * 0.5f;
	GetController()->SetControlRotation(Aim);
}

void AUplinkCharacter::ServerFire_Implementation(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction, int32 Seed)
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	const double Now = GetWorld()->GetTimeSeconds();
	UpdateReload();

	if (!Weapon || !CanShootNow() || IsReloading() || Ammo[Slot] <= 0 || Now + ShotTimeTolerance < NextAllowedShot
		|| FVector(Direction).IsNearlyZero())
	{
		if (Ammo.IsValidIndex(Slot))
		{
			UE_LOG(LogLastUplink, Verbose, TEXT("Shot refused, ammo %d, early by %.3f s"), Ammo[Slot], NextAllowedShot - Now);
			ClientCorrectAmmo(Slot, Ammo[Slot]);
		}
		return;
	}
	NextAllowedShot = FMath::Max(NextAllowedShot, Now) + 1.0 / Weapon->Stats.FireRate;
	--Ammo[Slot];

	// Trust the owner's eye position only if it is close to ours and not through a wall
	const FVector HostEye = GetPawnViewLocation();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(UplinkShotOrigin), false, this);
	const bool bOriginOk = FVector::DistSquared(Origin, HostEye) < FMath::Square(OriginTolerance)
		&& !GetWorld()->LineTraceTestByChannel(HostEye, Origin, ECC_Visibility, Query);

	ResolveShot(bOriginOk ? FVector(Origin) : HostEye, UplinkRules::Spread(FVector(Direction).GetSafeNormal(), GetSpreadDegrees(), Seed));
}

void AUplinkCharacter::ClientCorrectAmmo_Implementation(uint8 InSlot, int32 InAmmo)
{
	if (Ammo.IsValidIndex(InSlot))
	{
		Ammo[InSlot] = InAmmo;
	}
}

AUplinkCharacter::FSnapshot AUplinkCharacter::GetSnapshotAt(double Time) const
{
	for (int32 Index = History.Num() - 1; Index > 0; --Index)
	{
		const FSnapshot& Before = History[Index - 1];
		const FSnapshot& After = History[Index];
		if (Before.Time <= Time && Time <= After.Time)
		{
			const float Alpha = (Time - Before.Time) / FMath::Max(After.Time - Before.Time, UE_SMALL_NUMBER);
			return { Time, FMath::Lerp(Before.Location, After.Location, Alpha), After.HalfHeight };
		}
	}
	if (!History.IsEmpty() && Time < History[0].Time)
	{
		return History[0];
	}
	return { Time, GetActorLocation(), GetCapsuleComponent()->GetScaledCapsuleHalfHeight() };
}

void AUplinkCharacter::ResolveShot(const FVector& Origin, const FVector& Direction)
{
	FVector End = Origin + Direction * ShotRange;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(UplinkShot), false, this);
	for (TActorIterator<AUplinkCharacter> It(GetWorld()); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}
	FHitResult WorldHit;
	const bool bHitWorld = GetWorld()->LineTraceSingleByChannel(WorldHit, Origin, End, ECC_Visibility, Query);
	if (bHitWorld)
	{
		End = WorldHit.ImpactPoint;
	}

	// Rewind enemies to what the shooter saw. The host measures the ping itself, so a client cannot ask for more.
	const double Now = GetWorld()->GetTimeSeconds();
	const float Ping = IsLocallyControlled() || !GetPlayerState() ? 0.f : GetPlayerState()->GetPingInMilliseconds() / 1000.f;
	const double SeenTime = Now - FMath::Clamp(Ping, 0.f, UplinkRules::MaxRewindSeconds);

	AUplinkCharacter* Victim = nullptr;
	bool bHead = false;
	float Distance = FVector::Dist(Origin, End);
	for (TActorIterator<AUplinkCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == this || !It->IsAlive() || It->Team == Team)
		{
			continue; // no friendly fire
		}
		const FSnapshot Seen = It->GetSnapshotAt(SeenTime);
		bool bThisHead;
		float ThisDistance;
		if (UplinkRules::TraceBody(Origin, End, Seen.Location, Seen.HalfHeight, bThisHead, ThisDistance) && ThisDistance < Distance)
		{
			Victim = *It;
			bHead = bThisHead;
			Distance = ThisDistance;
		}
	}

	MulticastShot(Victim ? Origin + Direction * Distance : End, bHitWorld && !Victim);
	if (Victim)
	{
		Victim->TakeShot(UplinkRules::ShotDamage(GetWeapon()->Stats, Distance, bHead), this, bHead);
	}
}

void AUplinkCharacter::TakeShot(float Damage, AUplinkCharacter* Shooter, bool bHead)
{
	const AUplinkGameState* GS = GetWorld()->GetGameState<AUplinkGameState>();
	if (!GS || GS->Phase != EUplinkPhase::Playing)
	{
		return; // warm-up
	}
	UplinkRules::ApplyDamage(Damage, Armour, Health);
	UE_LOG(LogLastUplink, Verbose, TEXT("%s hit team %d for %.0f%s, health %.0f"), *Shooter->GetWeapon()->GetName(), Team, Damage, bHead ? TEXT(" (head)") : TEXT(""), Health);
	if (AUplinkPlayerController* Player = Shooter->GetController<AUplinkPlayerController>())
	{
		Player->ClientHitConfirmed(bHead, !IsAlive());
	}
	if (!IsAlive())
	{
		Die();
	}
}

void AUplinkCharacter::MulticastShot_Implementation(FVector_NetQuantize End, bool bHitWorld)
{
	// The owner already showed its own shot
	if (!IsLocallyControlled())
	{
		PlayShotEffects(End, bHitWorld);
	}
}

void AUplinkCharacter::PlayShotEffects(const FVector& End, bool bHitWorld)
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (!Weapon || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const FVector Muzzle = IsLocallyControlled() ? MuzzleFlash->GetComponentLocation() : ThirdPersonGun->GetSocketLocation(FName("Muzzle"));
	UGameplayStatics::PlaySoundAtLocation(this, Weapon->FireSound, Muzzle, 1.f, 1.f, 0.f, ShotAttenuation);
	MuzzleFlash->SetVisibility(true);
	FlashEndTime = GetWorld()->GetTimeSeconds() + 0.04;
	if (UAnimInstance* Anim = GetFirstPersonMesh()->GetAnimInstance(); Anim && Weapon->FireMontage)
	{
		Anim->Montage_Play(Weapon->FireMontage);
	}

	const FVector Line = End - Muzzle;
	if (Line.SizeSquared() > FMath::Square(150.f))
	{
		SpawnBox(Muzzle + Line * 0.5f, Line.Rotation(), FVector(Line.Size(), 1.f, 1.f), TracerMaterial, 0.05f);
	}
	if (bHitWorld)
	{
		SpawnBox(End, Line.Rotation(), FVector(4.f), ImpactMaterial, 10.f);
	}
}

void AUplinkCharacter::SpawnBox(const FVector& Location, const FRotator& Rotation, const FVector& SizeCm, UMaterialInterface* Material, float Life) const
{
	// Movable from the start, a static actor cannot be given a mesh while the game runs
	const FTransform Transform(Rotation, Location, SizeCm / 100.f);
	AStaticMeshActor* Box = GetWorld()->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Box)
	{
		return;
	}
	Box->SetMobility(EComponentMobility::Movable);
	UStaticMeshComponent* BoxComponent = Box->GetStaticMeshComponent();
	BoxComponent->SetStaticMesh(BoxMesh);
	BoxComponent->SetMaterial(0, Material);
	BoxComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BoxComponent->SetCastShadow(false);
	Box->InitialLifeSpan = Life;
	Box->FinishSpawning(Transform);
}

// --- Death ---

void AUplinkCharacter::FellOutOfWorld(const UDamageType& DamageType)
{
	if (HasAuthority() && IsAlive())
	{
		Die();
	}
}

void AUplinkCharacter::Die()
{
	Health = 0.f;
	ShowDeath();
	ForceNetUpdate();
	if (AUplinkGameMode* GameMode = GetWorld()->GetAuthGameMode<AUplinkGameMode>())
	{
		GameMode->OnCharacterDied(this);
	}
}

void AUplinkCharacter::OnRep_Health()
{
	if (!IsAlive())
	{
		ShowDeath();
	}
}

void AUplinkCharacter::ShowDeath()
{
	if (bDeathShown)
	{
		return;
	}
	bDeathShown = true;
	bTriggerHeld = false;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Leave the camera where it was, and show the body to everyone including the owner
	GetFirstPersonMesh()->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	GetFirstPersonMesh()->SetVisibility(false);
	FirstPersonGun->SetVisibility(false);
	GetMesh()->SetOwnerNoSee(false);
	ThirdPersonGun->SetOwnerNoSee(false);
	GetMesh()->SetCollisionProfileName(FName("Ragdoll"));
	GetMesh()->SetSimulatePhysics(true);
}

// --- Every frame ---

void AUplinkCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const double Now = GetWorld()->GetTimeSeconds();
	if (FlashEndTime > 0.0 && Now >= FlashEndTime)
	{
		FlashEndTime = 0.0;
		MuzzleFlash->SetVisibility(false);
	}
	if (!IsAlive())
	{
		return;
	}

	if (HasAuthority())
	{
		bReplicatedAiming = Movement()->bWantsToAim;
		History.Add({ Now, GetActorLocation(), GetCapsuleComponent()->GetScaledCapsuleHalfHeight() });
		const double Oldest = Now - UplinkRules::MaxRewindSeconds - 0.1;
		const int32 FirstKept = History.IndexOfByPredicate([Oldest](const FSnapshot& Entry) { return Entry.Time >= Oldest; });
		if (FirstKept > 0)
		{
			History.RemoveAt(0, FirstKept, EAllowShrinking::No);
		}
	}

	UpdateReload();
	const float AimSeconds = GetWeapon() ? GetWeapon()->Stats.AimSeconds : 0.2f;
	AimAlpha = FMath::FInterpConstantTo(AimAlpha, IsAiming() ? 1.f : 0.f, DeltaTime, 1.f / FMath::Max(AimSeconds, 0.01f));

	if (IsLocallyControlled())
	{
		UpdateFiring(DeltaTime);
		UpdateRecoil(DeltaTime);
		UpdateCrouchView(DeltaTime);
	}
}

void AUplinkCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);

	const UUplinkWeaponData* Weapon = GetWeapon();
	if (AimAlpha <= 0.f || !Weapon)
	{
		return;
	}
	// Bring the eye to the sights instead of the gun to the eye, because the camera hangs on the arms mesh
	const FVector Sight = FirstPersonGun->GetComponentTransform().TransformPosition(Weapon->SightOffset);
	const FVector AimEye = Sight - OutResult.Rotation.Vector() * Weapon->EyeRelief;
	const float Alpha = FMath::SmoothStep(0.f, 1.f, AimAlpha);
	OutResult.Location = FMath::Lerp(OutResult.Location, AimEye, Alpha);
	OutResult.FOV = FMath::Lerp(OutResult.FOV, Weapon->Stats.AimFOV, Alpha);
}

// --- Crouching ---
// shortcut: the template has no crouch animation, so the body sinks into the floor to match the lower hit volume.
// Replace with real crouch animations when we make our own character.

void AUplinkCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	const float OldZ = GetMesh()->GetRelativeLocation().Z;
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	BaseTranslationOffset.Z = GetDefault<AUplinkCharacter>(GetClass())->GetMesh()->GetRelativeLocation().Z - HalfHeightAdjust;
	GetMesh()->SetRelativeLocation(FVector(BaseTranslationOffset.X, BaseTranslationOffset.Y,
		IsLocallyControlled() ? OldZ + HalfHeightAdjust : BaseTranslationOffset.Z));
}

void AUplinkCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	const float OldZ = GetMesh()->GetRelativeLocation().Z;
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (IsLocallyControlled())
	{
		GetMesh()->SetRelativeLocation(FVector(BaseTranslationOffset.X, BaseTranslationOffset.Y, OldZ - HalfHeightAdjust));
	}
}

void AUplinkCharacter::UpdateCrouchView(float DeltaTime)
{
	FVector Location = GetMesh()->GetRelativeLocation();
	if (!FMath::IsNearlyEqual(Location.Z, BaseTranslationOffset.Z))
	{
		Location.Z = FMath::FInterpConstantTo(Location.Z, BaseTranslationOffset.Z, DeltaTime, 400.f);
		GetMesh()->SetRelativeLocation(Location);
	}
}
