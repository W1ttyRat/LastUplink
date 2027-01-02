// The networked player: health, guns and shooting.

#include "UplinkCharacter.h"
#include "Animation/AnimSequenceBase.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "LastUplink.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "UplinkAnimInstance.h"
#include "UplinkGameMode.h"
#include "UplinkGameState.h"
#include "UplinkMovementComponent.h"
#include "UplinkPlayerController.h"
#include "UplinkRules.h"
#include "UplinkSettings.h"
#include "UplinkWeaponData.h"

namespace
{
	constexpr float ShotRange = 20000.f;
	constexpr float TracerSpeed = 60000.f;
	constexpr float TracerLength = 300.f;		// the same as in Art/Effects/build_effects.py
	constexpr float BulletHoleSeconds = 20.f;
	constexpr double SwitchSeconds = 0.4;
	constexpr double ShotTimeTolerance = 0.2;	// network jitter the host accepts
	constexpr float OriginTolerance = 200.f;	// how far the owner's eye may be from where the host has it
	const FName GunSocket("HandGrip_R");
	constexpr double AimTapSeconds = 0.2;		// a shorter right click is a tap
	constexpr float FocusFOVScale = 0.9f;
	constexpr float SuppressedVolume = 0.3f;
	constexpr float StepLength = 160.f;
	constexpr float QuietSpeed = 250.f;			// crouching and walking while aiming make no sound
	constexpr float LandingSpeed = 200.f;
	constexpr float OwnStepVolume = 0.35f;
	constexpr float RackAt = 0.76f;			// the pump or bolt moves after this part of a reload
	constexpr float ProneEyeHeight = -14.f;		// from the centre of the crouched capsule, so 46 cm above the ground
	constexpr double ClickBufferSeconds = 0.15;	// a click this early still fires
	// A reload tips the gun towards the left hand
	const FVector ReloadOffset(8.f, -1.f, 7.f);
	const FRotator ReloadTilt(12.f, -16.f, 32.f);
	const FVector MagazineDrop(0.f, -6.f, -34.f);	// out of view, in the gun mesh's space

	/** Rises from 0 to 1 and falls back to 0 */
	float Pulse(float Phase, float Start, float Full, float Ending, float End)
	{
		return FMath::SmoothStep(Start, Full, Phase) * (1.f - FMath::SmoothStep(Ending, End, Phase));
	}
}

AUplinkCharacter::AUplinkCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UUplinkMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	bAlwaysRelevant = true; // four players on one small map
	SetNetUpdateFrequency(60.f);
	BaseEyeHeight = 78.f;
	CrouchedEyeHeight = 42.f;

	// The eye sits on the capsule, and the arms are placed in front of it every frame by UpdateViewmodel
	GetFirstPersonCameraComponent()->SetupAttachment(GetCapsuleComponent());
	GetFirstPersonCameraComponent()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, BaseEyeHeight), FRotator::ZeroRotator);

	// The host needs the pose of bodies it does not draw too, its own among them, because hits are tested against it
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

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
	DOREPLIFETIME(AUplinkCharacter, PartIds);
	DOREPLIFETIME(AUplinkCharacter, ReplicatedSlot);
	DOREPLIFETIME_CONDITION(AUplinkCharacter, bReplicatedAiming, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AUplinkCharacter, bReplicatedProne, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AUplinkCharacter, bReplicatedReloading, COND_SkipOwner);
}

UUplinkMovementComponent* AUplinkCharacter::Movement() const
{
	return CastChecked<UUplinkMovementComponent>(GetCharacterMovement());
}

const UUplinkWeaponData* AUplinkCharacter::GetWeapon() const
{
	return Weapons.IsValidIndex(Slot) ? Weapons[Slot] : nullptr;
}

const FUplinkWeaponStats& AUplinkCharacter::GetStats() const
{
	static const FUplinkWeaponStats NoGun;
	return WeaponStats.IsValidIndex(Slot) ? WeaponStats[Slot] : NoGun;
}

bool AUplinkCharacter::IsAiming() const
{
	return IsAlive() && !IsReloading() && (GetLocalRole() == ROLE_SimulatedProxy ? bReplicatedAiming : Movement()->bWantsToScope);
}

bool AUplinkCharacter::IsProne() const
{
	return GetLocalRole() == ROLE_SimulatedProxy ? bReplicatedProne && IsCrouched() : Movement()->IsProne();
}

bool AUplinkCharacter::CanShootNow() const
{
	const AUplinkGameState* GS = GetWorld()->GetGameState<AUplinkGameState>();
	return IsAlive() && GS && GS->CanShoot();
}

// --- Setup and weapons ---

void AUplinkCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// Every machine has the same map open, so the outfit needs no network traffic
	const FString Level = UGameplayStatics::GetCurrentLevelName(this);
	if (GhillieBody && GhillieArms && (Level == TEXT("Lvl_Forest") || Level == TEXT("Lvl_Field")))
	{
		GetMesh()->SetSkeletalMeshAsset(GhillieBody);
		GetFirstPersonMesh()->SetSkeletalMeshAsset(GhillieArms);
	}
	OnRep_Team();
}

void AUplinkCharacter::OnRep_Team()
{
	if (TeamMaterials.IsValidIndex(Team))
	{
		GetMesh()->SetMaterialByName(FName("Team"), TeamMaterials[Team]);
		GetFirstPersonMesh()->SetMaterialByName(FName("Team"), TeamMaterials[Team]);
	}
}

void AUplinkCharacter::InitForRound(uint8 InTeam, const TArray<UUplinkWeaponData*>& Loadout, const TArray<FName>& InParts, float InArmour)
{
	Team = InTeam;
	OnRep_Team();
	PartIds = InParts;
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

void AUplinkCharacter::SetParts(const TArray<FName>& InParts)
{
	PartIds = InParts;
	OnRep_Weapons();
}

void AUplinkCharacter::OnRep_Weapons()
{
	Ammo.Reset();
	WeaponStats.Reset();
	for (const UUplinkWeaponData* Weapon : Weapons)
	{
		WeaponStats.Add(Weapon ? Weapon->GetStats(PartIds) : FUplinkWeaponStats());
		Ammo.Add(Weapon ? WeaponStats.Last().MagazineSize : 0);
	}
	SetSlot(ReplicatedSlot);
	if (!HasAuthority() && IsLocallyControlled())
	{
		ServerSetSlot(Slot); // a switch may have crossed these guns on the way, so settle on one slot
	}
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
	FirstPersonGun->SetRelativeRotation(Weapon->GripRotation);
	ThirdPersonGun->SetRelativeRotation(Weapon->GripRotation);
	for (UStaticMeshComponent* Part : GunParts)
	{
		Part->DestroyComponent();
	}
	GunParts.Reset();
	CyclingParts.Reset();
	ReloadPhase = 0.f;
	DrawTime = GetWorld()->GetTimeSeconds();
	const TArray<FUplinkWeaponPart> Parts = Weapon->GetParts(PartIds);
	AttachParts(FirstPersonGun, Parts);
	AttachParts(ThirdPersonGun, Parts);
	const FUplinkWeaponPart* Optic = Parts.FindByPredicate([](const FUplinkWeaponPart& Part) { return Part.bOptic; });
	OpticMount = Optic ? Optic->Mount : NAME_None;
	bScope = Optic && Optic->ScopeFOV > 0.f;
	if (Optic)
	{
		OpticOffset = Optic->SightOffset;
		OpticRelief = Optic->EyeRelief;
	}
	if (UUplinkAnimInstance* Arms = GetArms())
	{
		Arms->PlayClip(Weapon->IdleAnim);
	}
}

UUplinkAnimInstance* AUplinkCharacter::GetArms() const
{
	return Cast<UUplinkAnimInstance>(GetFirstPersonMesh()->GetAnimInstance());
}

void AUplinkCharacter::AttachParts(USkeletalMeshComponent* Gun, const TArray<FUplinkWeaponPart>& Parts)
{
	for (const FUplinkWeaponPart& Part : Parts)
	{
		if (!ensureMsgf(Part.Mesh && Gun->DoesSocketExist(Part.Mount), TEXT("%s has a part without a mesh or with an unknown mount %s"), *GetNameSafe(GetWeapon()), *Part.Mount.ToString()))
		{
			continue;
		}
		UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
		Component->SetStaticMesh(Part.Mesh);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetOnlyOwnerSee(Gun->bOnlyOwnerSee);
		Component->SetOwnerNoSee(Gun->bOwnerNoSee);
		Component->FirstPersonPrimitiveType = Gun->FirstPersonPrimitiveType;
		Component->SetupAttachment(Gun, Part.Mount);
		Component->RegisterComponent();
		GunParts.Add(Component);
		if (Part.Mount == FName("Magazine"))
		{
			(Gun == FirstPersonGun ? FirstPersonMagazine : ThirdPersonMagazine) = Component;
		}
		if (!Part.CycleOffset.IsZero() || !Part.CycleTurn.IsZero())
		{
			CyclingParts.Add({ Component, Part.CycleOffset, Part.CycleTurn });
		}
	}
}

void AUplinkCharacter::UpdateCycling()
{
	// Turn open, pull back, push forward and turn shut, inside the time between two shots or at the end of a reload
	const float Phase = ReloadPhase > RackAt ? (ReloadPhase - RackAt) / (1.f - RackAt) : (GetWorld()->GetTimeSeconds() - CycleStartTime) * GetStats().FireRate;
	const float Turn = Pulse(Phase, 0.2f, 0.32f, 0.75f, 0.87f);
	const float Slide = Pulse(Phase, 0.32f, 0.48f, 0.55f, 0.75f);
	for (const FCyclingPart& Part : CyclingParts)
	{
		if (Part.Component.IsValid())
		{
			Part.Component->SetRelativeLocationAndRotation(Part.Offset * Slide, Part.Turn * Turn);
		}
	}
}

void AUplinkCharacter::SetSlot(uint8 NewSlot)
{
	Slot = NewSlot;
	ReloadEndTime = 0.0;
	Bloom = 0.f;
	CycleStartTime = -100.0;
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
	SetScope(false);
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
	if (!Weapon || IsReloading() || !CanShootNow() || Ammo[Slot] >= GetStats().MagazineSize)
	{
		return;
	}
	ReloadEndTime = GetWorld()->GetTimeSeconds() + GetStats().ReloadSeconds;
	bTriggerHeld &= GetStats().bAutomatic; // an early click must not fire when the reload ends
	ServerReload();
}

void AUplinkCharacter::ServerReload_Implementation()
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (Weapon && !IsReloading() && IsAlive() && Ammo[Slot] < GetStats().MagazineSize)
	{
		// Slightly early, so jitter does not refuse the owner's first shot after reloading
		ReloadEndTime = GetWorld()->GetTimeSeconds() + GetStats().ReloadSeconds - ShotTimeTolerance;
	}
}

void AUplinkCharacter::UpdateReload()
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (Weapon && IsReloading() && GetWorld()->GetTimeSeconds() >= ReloadEndTime)
	{
		ReloadEndTime = 0.0;
		Ammo[Slot] = GetStats().MagazineSize;
	}
}

void AUplinkCharacter::UpdateReloadView(float DeltaTime)
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (!Weapon)
	{
		return;
	}
	const float Before = ReloadPhase;
	ReloadPhase = IsReloadShown() ? FMath::Min(1.f, ReloadPhase + DeltaTime / FMath::Max(GetStats().ReloadSeconds, 0.1f)) : 0.f;
	const auto PlayAt = [this, Before](float Moment, USoundBase* Sound)
	{
		if (Before < Moment && ReloadPhase >= Moment)
		{
			UGameplayStatics::PlaySoundAtLocation(this, Sound, GetPawnViewLocation(), 1.f, FMath::FRandRange(0.95f, 1.05f), 0.f, StepAttenuation);
		}
	};

	// The hand comes up from below, takes the magazine down out of view and brings a new one, or pushes in shell after shell
	const float HandIn = Pulse(ReloadPhase, 0.f, 0.16f, 0.66f, 0.8f);
	FVector Magazine = FVector::ZeroVector;
	FVector Hand = Weapon->ReloadHandOffset;
	if (Weapon->bLoadsShells)
	{
		constexpr int32 Shells = 4;
		constexpr float From = 0.14f, Each = 0.13f;
		for (int32 Shell = 0; Shell < Shells; ++Shell)
		{
			PlayAt(From + Each * (Shell + 0.5f), ShellSound);
		}
		const float Push = FMath::Clamp((ReloadPhase - From) / Each, 0.f, float(Shells));
		Hand += FVector(0.f, -4.f, -9.f) * FMath::Square(FMath::Cos(Push * UE_PI));
	}
	else
	{
		Magazine = MagazineDrop * Pulse(ReloadPhase, 0.18f, 0.32f, 0.42f, 0.6f);
		Hand += Magazine;
		PlayAt(0.19f, MagazineOutSound);
		PlayAt(0.57f, MagazineInSound);
	}
	if (!CyclingParts.IsEmpty())
	{
		PlayAt(RackAt + 0.05f, RackSound);
	}

	if (FirstPersonMagazine.IsValid())
	{
		FirstPersonMagazine->SetRelativeLocation(Magazine);
	}
	if (ThirdPersonMagazine.IsValid())
	{
		// The body's reload clip has the hand at the belt in the middle
		ThirdPersonMagazine->SetVisibility(Weapon->bLoadsShells || ReloadPhase < 0.2f || ReloadPhase > 0.5f);
	}
	if (UUplinkAnimInstance* Arms = GetArms())
	{
		const FQuat GunToArms = GetFirstPersonMesh()->GetComponentQuat().Inverse() * FirstPersonGun->GetComponentQuat();
		const FVector Low = FVector(0.f, -10.f, -35.f) * (Weapon->bHideLeftArm ? 1.f - HandIn : 0.f);
		// Keeps the open end of the sleeve out of view
		const FVector Shoulder = FVector(0.f, -14.f, -32.f) * (Weapon->bHideLeftArm && ReloadPhase > 0.f ? 1.f : Pulse(ReloadPhase, 0.f, 0.14f, 0.84f, 1.f));
		const FVector Shift = (Hand + Low) * (Weapon->bHideLeftArm ? 1.f : HandIn);
		Arms->MoveLeftArm(GunToArms.RotateVector(Shoulder), ReloadPhase > 0.f ? GunToArms.RotateVector(Shift) : FVector::ZeroVector);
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
		Input->BindAction(AimAction, ETriggerEvent::Started, this, &AUplinkCharacter::PressAim);
		Input->BindAction(AimAction, ETriggerEvent::Completed, this, &AUplinkCharacter::ReleaseAim);
		Input->BindActionValueLambda(SprintAction, ETriggerEvent::Started, [this](const FInputActionValue&) { SetSprint(true); });
		Input->BindActionValueLambda(SprintAction, ETriggerEvent::Completed, [this](const FInputActionValue&) { SetSprint(false); });
	}
}

void AUplinkCharacter::MouseLookInput(const FInputActionValue& Value)
{
	const UUplinkSettings& Settings = UUplinkSettings::Get();
	const FVector2D Look = Value.Get<FVector2D>() * Settings.MouseSensitivity * FMath::Lerp(1.f, Settings.AimSensitivity, AimAlpha);
	DoAim(Look.X, Settings.bInvertMouseY ? -Look.Y : Look.Y);
}

void AUplinkCharacter::DoAim(float Yaw, float Pitch)
{
	if (!IsAlive())
	{
		return;
	}
	// Keep the crosshair speed on screen the same while zoomed in
	const float Scale = FMath::Tan(FMath::DegreesToRadians(GetAimedFOV() / 2.f)) / FMath::Tan(FMath::DegreesToRadians(GetHipFOV() / 2.f));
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
		StandUp();
		Super::DoJumpStart();
	}
}

void AUplinkCharacter::SetSprint(bool bOn)
{
	bSprintHeld = bOn;
	Movement()->bWantsToSprint = bOn;
	if (bOn)
	{
		StandUp();
		SetScope(false);
	}
}

void AUplinkCharacter::PressAim()
{
	if (Movement()->bWantsToScope)
	{
		SetScope(false);
		AimPressTime = -1.0;
		return;
	}
	Movement()->bWantsToAim = true;
	AimPressTime = GetWorld()->GetTimeSeconds();
}

void AUplinkCharacter::ReleaseAim()
{
	Movement()->bWantsToAim = false;
	if (AimPressTime >= 0.0 && GetWorld()->GetTimeSeconds() - AimPressTime < AimTapSeconds)
	{
		SetScope(true);
	}
	AimPressTime = -1.0;
}

void AUplinkCharacter::SetScope(bool bOn)
{
	Movement()->bWantsToScope = bOn;
}

void AUplinkCharacter::ToggleCrouch()
{
	if (!IsAlive())
	{
		return;
	}
	if (IsProne())
	{
		Movement()->bWantsToProne = false; // up to a crouch
	}
	else if (IsCrouched())
	{
		UnCrouch();
	}
	else
	{
		Crouch();
	}
}

void AUplinkCharacter::ToggleProne()
{
	if (!IsAlive())
	{
		return;
	}
	if (IsProne())
	{
		StandUp();
	}
	else
	{
		Movement()->bWantsToProne = true;
		Crouch();
	}
}

void AUplinkCharacter::StandUp()
{
	Movement()->bWantsToProne = false;
	UnCrouch();
}

// --- Shooting ---

void AUplinkCharacter::StartFire()
{
	bTriggerHeld = IsAlive();
}

void AUplinkCharacter::StopFire()
{
	const double Early = NextShotTime - GetWorld()->GetTimeSeconds();
	const bool bBuffered = GetWeapon() && !GetStats().bAutomatic && Early > 0.0 && Early < ClickBufferSeconds;
	bTriggerHeld &= bBuffered;
}

void AUplinkCharacter::UpdateFiring(float DeltaTime)
{
	// Shooting stops a sprint, which goes on afterwards if the key is still down
	if (bSprintHeld && !bTriggerHeld && GetWorld()->GetTimeSeconds() - LastShotTime > 0.25)
	{
		Movement()->bWantsToSprint = true;
	}
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (!bTriggerHeld || !Weapon || !CanShootNow() || IsReloading())
	{
		return;
	}
	Movement()->bWantsToSprint = false;
	if (Ammo[Slot] <= 0)
	{
		bTriggerHeld = false;
		StartReload();
		return;
	}
	const int32 MaxShots = GetStats().bAutomatic ? Ammo[Slot] : 1;
	const int32 Shots = UplinkRules::ConsumeShots(GetWorld()->GetTimeSeconds(), DeltaTime, 1.0 / GetStats().FireRate, NextShotTime, MaxShots);
	for (int32 Shot = 0; Shot < Shots; ++Shot)
	{
		FireOnce();
	}
	if (Shots > 0 && !GetStats().bAutomatic)
	{
		bTriggerHeld = false;
	}
}

float AUplinkCharacter::GetSpreadDegrees() const
{
	const float MoveAlpha = FMath::Clamp(GetVelocity().Size() / Movement()->MaxWalkSpeed, 0.f, 1.f);
	return GetWeapon() ? UplinkRules::SpreadDegrees(GetStats(), MoveAlpha, Bloom, FocusAlpha, AimAlpha) : 0.f;
}

void AUplinkCharacter::AddBloom()
{
	const FUplinkWeaponStats& Stats = GetStats();
	Bloom = FMath::Min(Bloom + Stats.BloomPerShot, Stats.BloomMax);
	LastShotTime = GetWorld()->GetTimeSeconds();
}

bool AUplinkCharacter::IsFiringPaused() const
{
	return GetWeapon() && GetWorld()->GetTimeSeconds() - LastShotTime > 1.3 / GetStats().FireRate;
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
	const FUplinkWeaponStats& Stats = GetStats();
	++ShotSeed;

	// Show the shot now, the host's answer comes later
	FCollisionQueryParams Query(SCENE_QUERY_STAT(UplinkShotPreview), false, this);
	TArray<FVector_NetQuantize> Ends;
	uint16 HitWorld = 0;
	for (const FVector& Pellet : UplinkRules::PelletDirections(Stats, Direction, GetSpreadDegrees(), ShotSeed))
	{
		const FVector End = Origin + Pellet * ShotRange;
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Origin, End, ECC_Visibility, Query);
		HitWorld |= uint16(bHit && !Cast<AUplinkCharacter>(Hit.GetActor())) << Ends.Num();
		Ends.Add(bHit ? Hit.ImpactPoint : End);
	}
	PlayShotEffects(Ends, HitWorld);

	if (!HasAuthority())
	{
		--Ammo[Slot];
		AddBloom();
	}
	ServerFire(Origin, Direction, ShotSeed);

	// Mostly up, drifting to one side and then the other, with some randomness. UpdateRecoil turns the view.
	RecoilToApply.X += Stats.RecoilYaw * (FMath::Sin(ShotSeed * 0.45f) + FMath::FRandRange(-0.6f, 0.6f));
	RecoilToApply.Y += Stats.RecoilPitch * FMath::FRandRange(0.85f, 1.15f);
}

void AUplinkCharacter::UpdateRecoil(float DeltaTime)
{
	FRotator Aim = GetController()->GetControlRotation();
	const float Pitch = FRotator::NormalizeAxis(Aim.Pitch);
	// What the player already pulled down does not need to settle
	RecoilToRecover = FMath::Max(0.f, RecoilToRecover - FMath::Max(0.f, LastPitch - Pitch));
	LastPitch = Pitch;

	// A fast push instead of a jump
	const FVector2D Push = RecoilToApply * FMath::Min(1.f, 25.f * DeltaTime);
	RecoilToApply -= Push;
	RecoilToRecover += Push.Y * 0.5f; // the other half is for the player to pull down
	float Settle = 0.f;
	if (IsFiringPaused())
	{
		Settle = FMath::Min(RecoilToRecover, 8.f * DeltaTime);
		RecoilToRecover -= Settle;
	}
	if (Push.IsNearlyZero(1.e-4) && Settle <= 0.f)
	{
		return;
	}
	LastPitch = FMath::Clamp(Pitch + Push.Y - Settle, -70.f, 80.f);
	Aim.Pitch = LastPitch;
	Aim.Yaw += Push.X;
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
	NextAllowedShot = FMath::Max(NextAllowedShot, Now) + 1.0 / GetStats().FireRate;
	--Ammo[Slot];

	// Trust the owner's eye position only if it is close to ours and not through a wall
	const FVector HostEye = GetPawnViewLocation();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(UplinkShotOrigin), false, this);
	const bool bOriginOk = FVector::DistSquared(Origin, HostEye) < FMath::Square(OriginTolerance)
		&& !GetWorld()->LineTraceTestByChannel(HostEye, Origin, ECC_Visibility, Query);

	const float SpreadNow = GetSpreadDegrees();
	AddBloom();
	ResolveShot(bOriginOk ? FVector(Origin) : HostEye, UplinkRules::PelletDirections(GetStats(), FVector(Direction).GetSafeNormal(), SpreadNow, Seed));
}

void AUplinkCharacter::ClientCorrectAmmo_Implementation(uint8 InSlot, int32 InAmmo)
{
	if (Ammo.IsValidIndex(InSlot))
	{
		Ammo[InSlot] = InAmmo;
	}
}

TArray<FUplinkHitVolume> AUplinkCharacter::GetHitVolumes() const
{
	const auto At = [this](const TCHAR* Bone) { return GetMesh()->GetSocketLocation(Bone); };
	// Sizes fitted to the soldier. The ghillie suit's loose strands do not count.
	const FTransform Head = GetMesh()->GetSocketTransform("head"); // at the base of the skull, X points to the top
	return {
		{ Head.GetLocation(), Head.GetLocation() + Head.GetUnitAxis(EAxis::X) * 7.f, 10.f },
		{ At(TEXT("pelvis")), At(TEXT("spine_05")), 17.f },
		{ At(TEXT("upperarm_l")), At(TEXT("lowerarm_l")), 7.f }, { At(TEXT("upperarm_r")), At(TEXT("lowerarm_r")), 7.f },
		{ At(TEXT("lowerarm_l")), At(TEXT("hand_l")), 6.f }, { At(TEXT("lowerarm_r")), At(TEXT("hand_r")), 6.f },
		{ At(TEXT("thigh_l")), At(TEXT("calf_l")), 10.f }, { At(TEXT("thigh_r")), At(TEXT("calf_r")), 10.f },
		{ At(TEXT("calf_l")), At(TEXT("foot_l")), 7.5f }, { At(TEXT("calf_r")), At(TEXT("foot_r")), 7.5f },
		{ At(TEXT("foot_l")), At(TEXT("ball_l")), 6.5f }, { At(TEXT("foot_r")), At(TEXT("ball_r")), 6.5f } };
}

AUplinkCharacter::FSnapshot AUplinkCharacter::MakeSnapshot(double Time) const
{
	return { Time, GetHitVolumes() };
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
			FSnapshot Result{ Time, After.Body };
			for (int32 Part = 0; Part < Result.Body.Num(); ++Part)
			{
				Result.Body[Part].A = FMath::Lerp(Before.Body[Part].A, After.Body[Part].A, Alpha);
				Result.Body[Part].B = FMath::Lerp(Before.Body[Part].B, After.Body[Part].B, Alpha);
			}
			return Result;
		}
	}
	if (!History.IsEmpty() && Time < History[0].Time)
	{
		return History[0];
	}
	return MakeSnapshot(Time);
}

void AUplinkCharacter::ResolveShot(const FVector& Origin, const TArray<FVector>& Directions)
{
	// Rewind enemies to what the shooter saw. The host measures the ping itself, so a client cannot ask for more.
	const double Now = GetWorld()->GetTimeSeconds();
	const float Ping = IsLocallyControlled() || !GetPlayerState() ? 0.f : GetPlayerState()->GetPingInMilliseconds() / 1000.f;
	// One frame more, because the shooter aimed at the picture drawn before this frame.
	const double SeenTime = Now - FMath::Clamp(Ping, 0.f, UplinkRules::MaxRewindSeconds) - FMath::Min(GetWorld()->GetDeltaSeconds(), 0.05f);

	struct FTarget
	{
		AUplinkCharacter* Character;
		FSnapshot Seen;
		float Damage = 0.f;
		int32 Hits = 0;
		int32 HeadHits = 0;
	};
	TArray<FTarget> Targets;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(UplinkShot), false, this);
	for (TActorIterator<AUplinkCharacter> It(GetWorld()); It; ++It)
	{
		Query.AddIgnoredActor(*It);
		if (*It != this && It->IsAlive() && It->Team != Team) // no friendly fire
		{
			Targets.Add({ *It, It->GetSnapshotAt(SeenTime) });
		}
	}

	TArray<FVector_NetQuantize> Ends;
	uint16 HitWorld = 0;
	for (const FVector& Direction : Directions)
	{
		FVector End = Origin + Direction * ShotRange;
		FHitResult WorldHit;
		const bool bHitWorld = GetWorld()->LineTraceSingleByChannel(WorldHit, Origin, End, ECC_Visibility, Query);
		if (bHitWorld)
		{
			End = WorldHit.ImpactPoint;
		}
		FTarget* Victim = nullptr;
		bool bHead = false;
		float Distance = FVector::Dist(Origin, End);
		for (FTarget& Target : Targets)
		{
			bool bThisHead;
			float ThisDistance;
			if (UplinkRules::TraceBody(Origin, End, Target.Seen.Body, bThisHead, ThisDistance) && ThisDistance < Distance)
			{
				Victim = &Target;
				bHead = bThisHead;
				Distance = ThisDistance;
			}
		}
		if (Victim)
		{
			Victim->Damage += UplinkRules::ShotDamage(GetStats(), Distance, bHead);
			++Victim->Hits;
			Victim->HeadHits += bHead;
			End = Origin + Direction * Distance;
		}
		HitWorld |= uint16(bHitWorld && !Victim) << Ends.Num();
		Ends.Add(End);
	}

	MulticastShot(Ends, HitWorld);
	// One hit per player however many pellets landed, and a headshot if most of them did
	for (const FTarget& Target : Targets)
	{
		if (Target.Hits > 0)
		{
			Target.Character->TakeShot(Target.Damage, this, Target.HeadHits * 2 > Target.Hits);
		}
	}
}

void AUplinkCharacter::TakeShot(float Damage, AUplinkCharacter* Shooter, bool bHead)
{
	const AUplinkGameState* GS = GetWorld()->GetGameState<AUplinkGameState>();
	if (!GS || !GS->CanDamage())
	{
		// Warm-up: only show that it hit
		if (AUplinkPlayerController* Player = Shooter->GetController<AUplinkPlayerController>())
		{
			Player->ClientHitConfirmed(bHead, false);
		}
		return;
	}
	UplinkRules::ApplyDamage(Damage, Armour, Health);
	UE_LOG(LogLastUplink, Verbose, TEXT("%s hit team %d for %.0f%s, health %.0f"), *Shooter->GetWeapon()->GetName(), Team, Damage, bHead ? TEXT(" (head)") : TEXT(""), Health);
	if (AUplinkPlayerController* Player = Shooter->GetController<AUplinkPlayerController>())
	{
		Player->ClientHitConfirmed(bHead, !IsAlive());
	}
	if (AUplinkPlayerController* Player = GetController<AUplinkPlayerController>())
	{
		Player->ClientDamaged(Shooter->GetActorLocation());
	}
	if (!IsAlive())
	{
		Die(Shooter, bHead);
	}
}

void AUplinkCharacter::MulticastShot_Implementation(const TArray<FVector_NetQuantize>& Ends, uint16 HitWorld)
{
	// The owner already showed its own shot
	if (!IsLocallyControlled())
	{
		PlayShotEffects(Ends, HitWorld);
	}
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// Only the host knows who was hit. A shot that stopped early without hitting the level hit a player.
	for (int32 Pellet = 0; Pellet < Ends.Num(); ++Pellet)
	{
		const FVector Back = GetActorLocation() - Ends[Pellet];
		if (!(HitWorld & (1 << Pellet)) && Back.SizeSquared() < FMath::Square(ShotRange - OriginTolerance))
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, BloodEffect, Ends[Pellet], Back.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
		}
	}
}

void AUplinkCharacter::PlayShotEffects(const TArray<FVector_NetQuantize>& Ends, uint16 HitWorld)
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (!Weapon || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	GunKick = 1.f;
	CycleStartTime = GetWorld()->GetTimeSeconds();
	const FVector Muzzle = IsLocallyControlled() ? MuzzleFlash->GetComponentLocation() : ThirdPersonGun->GetSocketLocation(FName("Muzzle"));
	UGameplayStatics::PlaySoundAtLocation(this, Weapon->FireSound, Muzzle, GetStats().bSuppressed ? SuppressedVolume : 1.f, 1.f, 0.f, ShotAttenuation);
	if (!GetStats().bSuppressed)
	{
		MuzzleFlash->SetWorldLocation(Muzzle);
		MuzzleFlash->SetVisibility(true);
		FlashEndTime = GetWorld()->GetTimeSeconds() + 0.04;
		if (!IsLocallyControlled() || !IsInScope())
		{
			UNiagaraFunctionLibrary::SpawnSystemAttached(MuzzleEffect, MuzzleFlash, NAME_None, Muzzle, GetBaseAimRotation(), EAttachLocation::KeepWorldPosition, true, true, ENCPoolMethod::AutoRelease);
		}
	}
	for (int32 Pellet = 0; Pellet < Ends.Num(); ++Pellet)
	{
		const FVector End = Ends[Pellet];
		const FVector Direction = (End - Muzzle).GetSafeNormal();
		const float Distance = FVector::Dist(Muzzle, End);
		if (Distance > TracerLength)
		{
			if (UNiagaraComponent* Tracer = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, TracerEffect, Muzzle, Direction.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease))
			{
				Tracer->SetVariableFloat(FName("Speed"), TracerSpeed);
				Tracer->SetVariableFloat(FName("Lifetime"), (Distance - TracerLength) / TracerSpeed);
			}
		}
		if (HitWorld & (1 << Pellet))
		{
			// The host sends only the point, so look up which way the surface faces
			FCollisionObjectQueryParams Level(ECC_WorldStatic);
			Level.AddObjectTypesToQuery(ECC_WorldDynamic);
			FHitResult Surface;
			const bool bFound = GetWorld()->LineTraceSingleByObjectType(Surface, End - Direction * 20.f, End + Direction * 20.f, Level);
			const FVector Normal = bFound ? FVector(Surface.ImpactNormal) : -Direction;
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactEffect, End, Normal.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
			if (UDecalComponent* Hole = UGameplayStatics::SpawnDecalAtLocation(this, BulletHole, FVector(5.f, 5.f, 5.f), End, (-Normal).Rotation(), BulletHoleSeconds))
			{
				Hole->SetFadeScreenSize(0.001f);
			}
		}
	}
}

void AUplinkCharacter::FellOutOfWorld(const UDamageType& DamageType)
{
	if (HasAuthority() && IsAlive())
	{
		Die();
	}
}

void AUplinkCharacter::Die(AUplinkCharacter* Killer, bool bHead)
{
	Health = 0.f;
	ShowDeath();
	ForceNetUpdate();
	AUplinkGameState* GS = GetWorld()->GetGameState<AUplinkGameState>();
	if (GS && GetPlayerState()) // practice targets have none
	{
		GS->MulticastKill(Killer ? Killer->GetPlayerState() : nullptr, GetPlayerState(), Killer ? Killer->GetWeapon() : nullptr, bHead);
	}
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

	// Show the body to everyone including the owner
	GetFirstPersonMesh()->SetVisibility(false);
	FirstPersonGun->SetVisibility(false, true);
	GetMesh()->SetOwnerNoSee(false);
	ThirdPersonGun->SetOwnerNoSee(false);
	for (UStaticMeshComponent* Part : GunParts)
	{
		Part->SetOwnerNoSee(false);
	}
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
		bReplicatedAiming = Movement()->bWantsToScope;
		bReplicatedProne = Movement()->IsProne();
		bReplicatedReloading = IsReloading();
		History.Add(MakeSnapshot(Now));
		const double Oldest = Now - UplinkRules::MaxRewindSeconds - 0.1;
		const int32 FirstKept = History.IndexOfByPredicate([Oldest](const FSnapshot& Entry) { return Entry.Time >= Oldest; });
		if (FirstKept > 0)
		{
			History.RemoveAt(0, FirstKept, EAllowShrinking::No);
		}
	}

	UpdateStance(DeltaTime);
	UpdateSteps(DeltaTime);
	UpdateReload();
	UpdateReloadView(DeltaTime);
	UpdateCycling();
	UpdateGunMotion(DeltaTime);
	GunKick = FMath::FInterpTo(GunKick, 0.f, DeltaTime, 14.f);
	const float AimSpeed = 1.f / FMath::Max(GetStats().AimSeconds, 0.01f);
	const bool bFocused = IsAiming() || (Movement()->bWantsToAim && !IsReloading());
	AimAlpha = FMath::FInterpConstantTo(AimAlpha, IsAiming() ? 1.f : 0.f, DeltaTime, AimSpeed);
	FocusAlpha = FMath::FInterpConstantTo(FocusAlpha, bFocused ? 1.f : 0.f, DeltaTime, AimSpeed);
	if (IsFiringPaused())
	{
		Bloom = FMath::Max(0.f, Bloom - GetStats().BloomRecovery * DeltaTime);
	}

	if (IsLocallyControlled())
	{
		UpdateFiring(DeltaTime);
		UpdateRecoil(DeltaTime);
	}
}

void AUplinkCharacter::UpdateGunMotion(float DeltaTime)
{
	if (DeltaTime <= 0.f)
	{
		return;
	}
	// The gun trails behind a turn, and its weight shows when walking, sprinting and landing
	const FRotator View = GetBaseAimRotation();
	const FRotator Turn = (View - LastView).GetNormalized();
	LastView = View;
	const FVector2D Trail(FMath::Clamp(-Turn.Yaw / DeltaTime * 0.012f, -3.f, 3.f), FMath::Clamp(-Turn.Pitch / DeltaTime * 0.012f, -2.5f, 2.5f));
	Sway = FMath::Vector2DInterpTo(Sway, Trail, DeltaTime, 12.f);

	const bool bFalling = Movement()->IsFalling();
	const float Speed = GetVelocity().Size2D() / Movement()->MaxWalkSpeed;
	Stride = FMath::FInterpTo(Stride, bFalling ? 0.f : FMath::Min(Speed, 1.5f), DeltaTime, 10.f);
	BobPhase = FMath::Fmod(BobPhase + DeltaTime * 8.f * FMath::Clamp(Speed, 0.6f, 1.4f), UE_TWO_PI);
	const bool bLowered = Speed > 1.1f && !bFalling && !IsReloadShown() && IsFiringPaused();
	SprintAlpha = FMath::FInterpTo(SprintAlpha, bLowered ? 1.f : 0.f, DeltaTime, bLowered ? 9.f : 18.f);
	LandDip = FMath::FInterpTo(LandDip, 0.f, DeltaTime, 9.f);
}

void AUplinkCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	LandDip = FMath::Clamp(-GetVelocity().Z / 600.f, 0.f, 1.f);
}

void AUplinkCharacter::UpdateSteps(float DeltaTime)
{
	// Worked out from the movement on every machine, so steps need no network traffic
	if (GetCharacterMovement()->IsFalling())
	{
		// A real fall ends with a step on landing
		StepDistance = GetVelocity().Z < -LandingSpeed ? StepLength : 0.f;
		return;
	}
	const float Speed = GetVelocity().Size2D();
	if (!IsCrouched() && Speed > QuietSpeed)
	{
		StepDistance += Speed * DeltaTime;
	}
	if (StepDistance < StepLength)
	{
		return;
	}
	StepDistance = 0.f;
	if (!IsCrouched() && !StepSounds.IsEmpty())
	{
		const float Volume = FMath::Clamp(Speed / Movement()->SprintSpeed, 0.6f, 1.f) * (IsLocallyControlled() ? OwnStepVolume : 1.f);
		const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		UGameplayStatics::PlaySoundAtLocation(this, StepSounds[FMath::RandHelper(StepSounds.Num())], Feet, Volume, FMath::FRandRange(0.92f, 1.08f), 0.f, StepAttenuation);
	}
}

void AUplinkCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);

	OutResult.FOV = GetAimedFOV();
	// Also for a teammate we are watching, so every view is first person
	if (IsAlive())
	{
		UpdateViewmodel(OutResult);
	}
}

float AUplinkCharacter::GetHipFOV()
{
	return FMath::Clamp(UUplinkSettings::Get().FieldOfView, UUplinkSettings::MinFOV, UUplinkSettings::MaxFOV);
}

float AUplinkCharacter::GetAimedFOV() const
{
	const float HipFOV = GetHipFOV();
	const float Focused = HipFOV * FMath::Lerp(1.f, FocusFOVScale, FocusAlpha);
	return GetWeapon() ? FMath::Lerp(Focused, GetStats().AimFOV, FMath::SmoothStep(0.f, 1.f, AimAlpha)) : HipFOV;
}

void AUplinkCharacter::UpdateViewmodel(const FMinimalViewInfo& View)
{
	const UUplinkWeaponData* Weapon = GetWeapon();
	if (!Weapon)
	{
		return;
	}
	if (GetFirstPersonMesh()->GetVisibleFlag() == IsInScope())
	{
		GetFirstPersonMesh()->SetVisibility(!IsInScope(), true);
	}
	// The gun points along its own Y axis, so turn that onto the view direction. Aiming puts the sights exactly on the view axis.
	const FQuat GunToView = FRotator(0.f, -90.f, 0.f).Quaternion();
	const float Aim = FMath::SmoothStep(0.f, 1.f, AimAlpha);
	const FVector Sight = HasOptic() ? FirstPersonGun->GetSocketTransform(OpticMount, RTS_Component).TransformPosition(OpticOffset) : Weapon->SightOffset;
	const FVector AimOffset = FVector(HasOptic() ? OpticRelief : Weapon->EyeRelief, 0.f, 0.f) - GunToView.RotateVector(Sight);
	FVector Offset = FMath::Lerp(Weapon->HipOffset, AimOffset, Aim);
	Offset.X -= GunKick * 2.5f;
	const float Loose = 1.f - Aim;
	const float Reload = Pulse(ReloadPhase, 0.f, 0.14f, 0.84f, 1.f);
	const float Seat = Weapon->bLoadsShells ? 0.f : Pulse(ReloadPhase, 0.57f, 0.6f, 0.6f, 0.7f); // the new magazine knocks the gun up
	const float Lowered = SprintAlpha * Loose;
	const float Drawing = 1.f - FMath::SmoothStep(0.0, 1.0, (GetWorld()->GetTimeSeconds() - DrawTime) / SwitchSeconds);
	Offset += ReloadOffset * Reload + FVector(0.f, 0.f, 1.5f * Seat);
	Offset += FVector(0.f, FMath::Sin(BobPhase) * 0.5f, FMath::Sin(BobPhase * 2.f) * 0.3f) * (Stride * Loose * (1.f + Lowered));
	Offset += FVector(0.f, -2.f, -3.f) * Lowered + FVector(0.f, 0.f, -2.5f * LandDip * Loose - 16.f * Drawing);
	const FQuat Tilt = (ReloadTilt * Reload + FRotator(3.f * Seat, 0.f, 0.f) + FRotator(-10.f, -28.f, -8.f) * Lowered
		+ FRotator(-30.f * Drawing - 3.f * LandDip * Loose + Sway.Y * Loose, Sway.X * Loose, Sway.X * Loose) + FRotator(GunKick * 2.f * Loose, 0.f, 0.f)).Quaternion();
	const FTransform Gun = FTransform(Tilt * GunToView, Offset) * FTransform(View.Rotation, View.Location);

	// Hang the arms on the gun
	USkeletalMeshComponent* Arms = GetFirstPersonMesh();
	const FTransform Grip = FirstPersonGun->GetRelativeTransform() * Arms->GetSocketTransform(GunSocket, RTS_Component);
	if (const FName LeftArm("upperarm_l"); Weapon->bHideLeftArm && (ReloadPhase <= 0.f || ReloadPhase > 0.84f))
	{
		Arms->HideBoneByName(LeftArm, PBO_None);
	}
	else
	{
		Arms->UnHideBoneByName(LeftArm);
	}
	FTransform ArmsTransform = Grip.Inverse() * Gun;
	ArmsTransform.SetScale3D(Arms->GetComponentScale());
	Arms->SetWorldTransform(ArmsTransform);

	const FVector Muzzle = FirstPersonGun->GetSocketLocation(FName("Muzzle"));
	MuzzleFlash->SetWorldLocation(View.Location + (Muzzle - View.Location) * View.FirstPersonScale);
}

// --- Crouching and lying down ---
// The body's poses are in UplinkAnimInstance, and the hit volumes follow them.
// Lying down keeps the crouched collision, so nobody can crawl under anything.

void AUplinkCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	// The capsule centre just dropped, so lift the eye by the same amount and let UpdateStance lower it smoothly
	GetFirstPersonCameraComponent()->AddRelativeLocation(FVector(0.f, 0.f, HalfHeightAdjust));
}

void AUplinkCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	GetFirstPersonCameraComponent()->AddRelativeLocation(FVector(0.f, 0.f, -HalfHeightAdjust));
}

float AUplinkCharacter::GetEyeHeight() const
{
	return IsProne() ? ProneEyeHeight : (IsCrouched() ? CrouchedEyeHeight : BaseEyeHeight);
}

FVector AUplinkCharacter::GetPawnViewLocation() const
{
	return GetActorLocation() + FVector(0.f, 0.f, GetEyeHeight());
}

void AUplinkCharacter::UpdateStance(float DeltaTime)
{
	FVector Location = GetFirstPersonCameraComponent()->GetRelativeLocation();
	Location.Z = FMath::FInterpConstantTo(Location.Z, GetEyeHeight(), DeltaTime, 400.f);
	GetFirstPersonCameraComponent()->SetRelativeLocation(Location);
}
