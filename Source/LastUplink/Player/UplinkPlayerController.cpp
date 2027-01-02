// The player's controller.

#include "UplinkPlayerController.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "SUplinkLoadout.h"
#include "SUplinkMenu.h"
#include "UplinkCharacter.h"
#include "UplinkGameMode.h"
#include "UplinkGameState.h"
#include "UplinkPlayerState.h"
#include "UplinkSettings.h"

void AUplinkPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AUplinkPlayerController::ToggleMenu);
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &AUplinkPlayerController::ToggleMenu); // Escape ends Play In Editor
	InputComponent->BindKey(EKeys::Z, IE_Pressed, this, &AUplinkPlayerController::ToggleProne);
	InputComponent->BindKey(EKeys::G, IE_Pressed, this, &AUplinkPlayerController::Gamble);
}

void AUplinkPlayerController::Gamble()
{
	ServerGamble();
}

void AUplinkPlayerController::ServerGamble_Implementation()
{
	if (AUplinkGameMode* GameMode = GetWorld()->GetAuthGameMode<AUplinkGameMode>())
	{
		GameMode->Gamble(GetPawn<AUplinkCharacter>());
	}
}

void AUplinkPlayerController::ToggleProne()
{
	if (AUplinkCharacter* Me = GetPawn<AUplinkCharacter>())
	{
		Me->ToggleProne();
	}
}

void AUplinkPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController())
	{
		// The main menu's UI-only mode outlives its level
		SetShowMouseCursor(false);
		SetInputMode(FInputModeGameOnly());
		ServerSetParts(SUplinkLoadout::Load());
		UUplinkSettings::Get().ApplyVolume(GetWorld());
	}
}

void AUplinkPlayerController::ServerSetParts_Implementation(const TArray<FName>& PartIds)
{
	AUplinkPlayerState* State = GetPlayerState<AUplinkPlayerState>();
	const AUplinkGameState* GS = GetWorld()->GetGameState<AUplinkGameState>();
	if (!State || !GS || PartIds.Num() > 64) // more than all guns have mounts together
	{
		return;
	}
	State->PartIds = PartIds;
	AUplinkCharacter* Me = GetPawn<AUplinkCharacter>();
	if (Me && Me->IsAlive() && (GS->Phase == EUplinkPhase::Waiting || GS->Phase == EUplinkPhase::Freeze))
	{
		Me->SetParts(PartIds);
	}
}

void AUplinkPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Menu)
	{
		ToggleMenu();
	}
	Super::EndPlay(Reason);
}

void AUplinkPlayerController::ToggleMenu()
{
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!Viewport || !IsLocalController())
	{
		return;
	}
	if (Menu)
	{
		Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
		Menu.Reset();
		SetShowMouseCursor(false);
		SetInputMode(FInputModeGameOnly());
		return;
	}
	Menu = SNew(SUplinkMenu).Owner(this).InMatch(true).OnResume(FSimpleDelegate::CreateUObject(this, &AUplinkPlayerController::ToggleMenu));
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 10);
	SetShowMouseCursor(true);
	SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Menu));
	FlushPressedKeys();
}

void AUplinkPlayerController::ClientHitConfirmed_Implementation(bool bHead, bool bKill)
{
	LastHitTime = GetWorld()->GetTimeSeconds();
	bLastHitHead = bHead;
	bLastHitKill = bKill;
	UGameplayStatics::PlaySound2D(this, bKill ? KillSound : bHead ? HeadshotSound : HitSound, 1.f, FMath::FRandRange(0.96f, 1.04f));
}

void AUplinkPlayerController::ClientDamaged_Implementation(FVector_NetQuantize From)
{
	const double Now = GetWorld()->GetTimeSeconds();
	DamageMarks.RemoveAll([Now](const FDamageMark& Mark) { return Now - Mark.Time > DamageSeconds; });
	DamageMarks.Add({ From, Now });
	UGameplayStatics::PlaySound2D(this, HurtSound, 1.f, FMath::FRandRange(0.94f, 1.06f));
}

#if !UE_BUILD_SHIPPING
void AUplinkPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	static const bool bAutoPlay = FParse::Param(FCommandLine::Get(), TEXT("UplinkAutoPlay"));
	if (bAutoPlay)
	{
		AutoPlay();
	}
}

// Walks at the nearest enemy and shoots it, through the same functions as real input
void AUplinkPlayerController::AutoPlay()
{
	AUplinkCharacter* Me = GetPawn<AUplinkCharacter>();
	const AUplinkGameState* GS = GetWorld()->GetGameState<AUplinkGameState>();
	if (!Me || !Me->IsAlive() || !GS)
	{
		return;
	}
	if (!GS->CanMove())
	{
		// Gamble in every other round
		const AUplinkPlayerState* State = GetPlayerState<AUplinkPlayerState>();
		if (State && State->Deal == EUplinkDeal::Dealt && GS->Round % 2 == 0 && GS->GetSecondsLeft() < 3.f)
		{
			Gamble();
		}
		return;
	}
	const AUplinkCharacter* Enemy = nullptr;
	for (TActorIterator<AUplinkCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsAlive() && It->GetTeam() != Me->GetTeam()
			&& (!Enemy || Me->GetDistanceTo(*It) < Me->GetDistanceTo(Enemy)))
		{
			Enemy = *It;
		}
	}
	if (!Enemy)
	{
		Me->StopFire();
		return;
	}
	const double Time = GetWorld()->GetTimeSeconds();
	const FVector Eye = Me->GetPawnViewLocation();
	const FVector Target = Enemy->GetActorLocation() + FVector(0.f, 0.f, 20.f);
	FRotator Aim = (Target - Eye).Rotation();
	Aim.Yaw += 1.5 * FMath::Sin(Time * 3.0 + GetUniqueID()); // not a perfect shot

	FCollisionQueryParams Query(SCENE_QUERY_STAT(UplinkAutoPlay), false, Me);
	Query.AddIgnoredActor(Enemy);
	if (!GetWorld()->LineTraceTestByChannel(Eye, Target, ECC_Visibility, Query))
	{
		SetControlRotation(Aim);
		Me->SetScope(FMath::Fmod(Time, 4.0) < 2.5);
		if (const bool bLie = FMath::Fmod(Time + GetUniqueID(), 9.0) < 2.5; bLie || Me->IsProne())
		{
			if (bLie != Me->IsProne())
			{
				Me->ToggleProne();
			}
		}
		else if (Me->IsCrouched() != (FMath::Fmod(Time + GetUniqueID(), 5.0) < 1.5))
		{
			Me->ToggleCrouch();
		}
		Me->StartFire();
		Me->AddMovementInput(Me->GetActorRightVector(), FMath::Sin(Time * 2.0 + GetUniqueID()));
		return;
	}
	Me->StopFire();
	Me->SetScope(false);
	Me->SetSprint(true);
	SetControlRotation(FRotator(0.f, Aim.Yaw, 0.f));
	const FVector Forward = Aim.Vector().GetSafeNormal2D();
	const FVector Feet = Me->GetActorLocation() - FVector(0.f, 0.f, 30.f);
	FCollisionShape Body = FCollisionShape::MakeSphere(36.f);
	if (GetWorld()->SweepTestByChannel(Feet, Feet + Forward * 120.f, FQuat::Identity, ECC_Visibility, Body, Query))
	{
		// Blocked: slide sideways, changing side every few seconds
		Me->AddMovementInput(Me->GetActorRightVector(), FMath::Fmod(Time + GetUniqueID(), 14.0) < 7.0 ? 1.f : -1.f);
	}
	else
	{
		Me->AddMovementInput(Forward);
	}
}
#endif
