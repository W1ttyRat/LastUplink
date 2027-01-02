// Elimination rules, run by the host only.

#include "UplinkGameMode.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "LastUplink.h"
#include "TimerManager.h"
#include "UplinkCharacter.h"
#include "UplinkHUD.h"
#include "UplinkPlayerController.h"
#include "UplinkPlayerState.h"
#include "UplinkRules.h"

AUplinkGameMode::AUplinkGameMode()
{
	GameStateClass = AUplinkGameState::StaticClass();
	PlayerStateClass = AUplinkPlayerState::StaticClass();
	PlayerControllerClass = AUplinkPlayerController::StaticClass();
	HUDClass = AUplinkHUD::StaticClass();
}

void AUplinkGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	TeamSize = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("TeamSize"), 1), 1, 2);
	bHunt = UGameplayStatics::GetIntOption(Options, TEXT("Hunt"), 0) != 0;
	if (bHunt)
	{
		TeamSize = 1;
	}

	bPractice = UGameplayStatics::GetIntOption(Options, TEXT("Practice"), 0) != 0;

	// The engine's game session turns away anyone past these limits
	GameSession->MaxPlayers = TeamSize * 2;
	GameSession->MaxSpectators = 0;
}

void AUplinkGameMode::InitGameState()
{
	Super::InitGameState();
	State()->TeamSize = TeamSize;
	State()->bPractice = bPractice;
	State()->bHunt = bHunt;
}

void AUplinkGameMode::OnPostLogin(AController* NewPlayer)
{
	// Count before assigning, ignoring the new player's default team
	const int32 Team = CountPlayers(0, NewPlayer) <= CountPlayers(1, NewPlayer) ? 0 : 1;
	NewPlayer->GetPlayerState<AUplinkPlayerState>()->Team = Team;
	UE_LOG(LogLastUplink, Log, TEXT("Player joined team %d"), Team);

	Super::OnPostLogin(NewPlayer);
}

void AUplinkGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	if (State()->Phase == EUplinkPhase::Waiting)
	{
		RestartPlayer(NewPlayer);
		StartMatchIfFull();
		if (bPractice)
		{
			for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
			{
				if (It->PlayerStartTag == FName("Target"))
				{
					SpawnTarget(It->GetActorTransform());
				}
			}
		}
	}
	else
	{
		// Replaces someone who left: watch until the next round
		SpectateTeammate(NewPlayer, nullptr);
	}
}

void AUplinkGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);

	if (!State() || State()->Phase == EUplinkPhase::Waiting || GetWorld()->bIsTearingDown)
	{
		return;
	}
	if (CountPlayers(0, Exiting) == 0 || CountPlayers(1, Exiting) == 0)
	{
		UE_LOG(LogLastUplink, Log, TEXT("A team is empty, match reset"));
		ResetMatch();
	}
	else
	{
		CheckElimination(Exiting->GetPawn());
	}
}

bool AUplinkGameMode::IsFairHunt(const UWorld* World, const FVector& A, const FVector& B)
{
	const FVector Eye(0.f, 0.f, 78.f);
	return FVector::DistSquared(A, B) >= FMath::Square(UplinkRules::HuntMinDistance) && World->LineTraceTestByChannel(A + Eye, B + Eye, ECC_Visibility);
}

AActor* AUplinkGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	const AUplinkPlayerState* PlayerState = Player->GetPlayerState<AUplinkPlayerState>();
	const int32 Team = PlayerState ? PlayerState->Team : 0;
	const FName Tag = bHunt ? FName("Hunt") : Team == 0 ? FName("Team0") : FName("Team1");

	TArray<APlayerStart*> Starts;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (It->PlayerStartTag == Tag)
		{
			Starts.Add(*It);
		}
	}
	if (Starts.IsEmpty())
	{
		return Super::ChoosePlayerStart_Implementation(Player);
	}

	// A random one that no teammate is standing on, or in a hunt one that suits where the enemy is
	TArray<APlayerStart*> Free = Starts.FilterByPredicate([this](const APlayerStart* Start)
	{
		for (TActorIterator<AUplinkCharacter> It(GetWorld()); It; ++It)
		{
			if (bHunt ? !IsFairHunt(GetWorld(), It->GetActorLocation(), Start->GetActorLocation())
				: FVector::DistSquared(It->GetActorLocation(), Start->GetActorLocation()) < FMath::Square(150.f))
			{
				return false;
			}
		}
		return true;
	});
	const TArray<APlayerStart*>& Choices = Free.IsEmpty() ? Starts : Free;
	APlayerStart* Start = Choices[FMath::RandHelper(Choices.Num())];
	UE_LOG(LogLastUplink, Verbose, TEXT("Team %d starts at %s"), Team, *Start->GetActorLocation().ToCompactString());
	return Start;
}

void AUplinkGameMode::SetPlayerDefaults(APawn* PlayerPawn)
{
	Super::SetPlayerDefaults(PlayerPawn);

	AUplinkCharacter* Character = Cast<AUplinkCharacter>(PlayerPawn);
	AUplinkPlayerState* PlayerState = PlayerPawn->GetPlayerState<AUplinkPlayerState>();
	if (!Character || !PlayerState)
	{
		return;
	}
	const bool bDealt = State()->Gear[PlayerState->Team] >= 1 && !MainGuns.IsEmpty();
	PlayerState->Deal = bDealt ? EUplinkDeal::Dealt : EUplinkDeal::None;
	PlayerState->MainGun = bDealt ? FMath::RandHelper(MainGuns.Num()) : bHunt ? MainGuns.IndexOfByKey(HuntGun) : INDEX_NONE;
	Equip(Character);
}

void AUplinkGameMode::Equip(AUplinkCharacter* Character) const
{
	const AUplinkPlayerState* PlayerState = Character->GetPlayerState<AUplinkPlayerState>();
	TArray<UUplinkWeaponData*> Loadout = { Pistol };
	if (bPractice)
	{
		Loadout.Append(MainGuns); // everything, to try it
	}
	else if (MainGuns.IsValidIndex(PlayerState->MainGun))
	{
		Loadout.Add(MainGuns[PlayerState->MainGun]);
	}
	const float Armour = (State()->Gear[PlayerState->Team] >= 2 ? UplinkRules::GearArmour : 0.f)
		+ (PlayerState->Deal == EUplinkDeal::Won ? UplinkRules::GambleArmour : 0.f);
	Character->InitForRound(PlayerState->Team, Loadout, PlayerState->PartIds, Armour);
	UE_LOG(LogLastUplink, Log, TEXT("Team %d gets %s, deal %d, armour %.0f"), PlayerState->Team, *GetNameSafe(Character->GetMainWeapon()), int32(PlayerState->Deal), Armour);
}

void AUplinkGameMode::Gamble(AUplinkCharacter* Character)
{
	AUplinkPlayerState* PlayerState = Character ? Character->GetPlayerState<AUplinkPlayerState>() : nullptr;
	if (!PlayerState || !Character->IsAlive() || State()->Phase != EUplinkPhase::Freeze || PlayerState->Deal != EUplinkDeal::Dealt)
	{
		return;
	}
	PlayerState->MainGun = UplinkRules::Gamble(PlayerState->MainGun, MainGuns.Num(), FMath::FRand());
	PlayerState->Deal = PlayerState->MainGun == INDEX_NONE ? EUplinkDeal::Bust : EUplinkDeal::Won;
	Equip(Character);
}

void AUplinkGameMode::OnCharacterDied(AUplinkCharacter* Victim)
{
	APlayerController* Player = Victim->GetController<APlayerController>();
	CheckElimination();

	if (State()->Phase == EUplinkPhase::Waiting)
	{
		// Only possible by falling out of the map
		if (Player)
		{
			Player->UnPossess();
			Victim->Destroy();
			RestartPlayer(Player);
		}
		else if (bPractice)
		{
			FTimerHandle Timer;
			GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this, [this, Body = TWeakObjectPtr<AUplinkCharacter>(Victim), Spot = Victim->GetActorTransform()]()
			{
				if (Body.IsValid())
				{
					Body->Destroy();
				}
				SpawnTarget(Spot);
			}), 2.f, false);
		}
		return;
	}

	// Anyone watching the victim moves on to a living teammate
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Other = It->Get();
		if (Other && (Other == Player || Other->GetViewTarget() == Victim))
		{
			SpectateTeammate(Other, Victim);
		}
	}
}

void AUplinkGameMode::SpawnTarget(const FTransform& Spot)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AUplinkCharacter* Target = GetWorld()->SpawnActor<AUplinkCharacter>(DefaultPawnClass, Spot, Params))
	{
		Target->InitForRound(1, { Pistol }, {}, 0.f);
	}
}

int32 AUplinkGameMode::CountPlayers(int32 Team, const AController* Ignored) const
{
	int32 Count = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Player = It->Get();
		const AUplinkPlayerState* PlayerState = Player && Player != Ignored ? Player->GetPlayerState<AUplinkPlayerState>() : nullptr;
		Count += PlayerState && PlayerState->Team == Team ? 1 : 0;
	}
	return Count;
}

void AUplinkGameMode::GetTeamStatus(int32 Team, const APawn* Ignored, int32& OutAlive, float& OutHealth) const
{
	OutAlive = 0;
	OutHealth = 0.f;
	for (TActorIterator<AUplinkCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != Ignored && It->GetTeam() == Team && It->IsAlive())
		{
			++OutAlive;
			OutHealth += It->GetHealth() + It->GetArmour();
		}
	}
}

void AUplinkGameMode::SetPhase(EUplinkPhase Phase, float Seconds)
{
	AUplinkGameState* GS = State();
	GS->Phase = Phase;
	GS->PhaseEndTime = Seconds > 0.f ? GS->GetServerWorldTimeSeconds() + Seconds : 0.0;
	GS->ForceNetUpdate();

	GetWorldTimerManager().ClearTimer(PhaseTimer);
	if (Seconds > 0.f)
	{
		GetWorldTimerManager().SetTimer(PhaseTimer, this, &AUplinkGameMode::OnPhaseExpired, Seconds, false);
	}
}

void AUplinkGameMode::OnPhaseExpired()
{
	switch (State()->Phase)
	{
	case EUplinkPhase::Freeze:
		SetPhase(EUplinkPhase::Playing, bHunt ? UplinkRules::HuntRoundSeconds : UplinkRules::RoundSeconds);
		// Someone may have left during the freeze
		CheckElimination();
		break;

	case EUplinkPhase::Playing:
	{
		int32 AliveA, AliveB;
		float HealthA, HealthB;
		GetTeamStatus(0, nullptr, AliveA, HealthA);
		GetTeamStatus(1, nullptr, AliveB, HealthB);
		EndRound(UplinkRules::WinnerOnTimeout(AliveA, HealthA, AliveB, HealthB));
		break;
	}

	case EUplinkPhase::RoundEnd:
		StartRound();
		break;

	case EUplinkPhase::MatchEnd:
		ResetMatch();
		break;

	default:
		break;
	}
}

void AUplinkGameMode::ResetMatch()
{
	AUplinkGameState* GS = State();
	GS->Round = 0;
	GS->LastWinner = UplinkRules::Draw;
	for (int32 Team = 0; Team < 2; ++Team)
	{
		GS->Scores[Team] = 0;
		GS->Gear[Team] = 0;
	}
	SetPhase(EUplinkPhase::Waiting, 0.f);

	// Next tick, so a player who is leaving is fully gone first
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (State()->Phase == EUplinkPhase::Waiting)
		{
			RespawnEveryone();
			StartMatchIfFull();
		}
	}));
}

void AUplinkGameMode::StartMatchIfFull()
{
	if (State()->Phase == EUplinkPhase::Waiting && CountPlayers(0) == TeamSize && CountPlayers(1) == TeamSize)
	{
		StartRound();
	}
}

void AUplinkGameMode::StartRound()
{
	AUplinkGameState* GS = State();
	++GS->Round;
	UE_LOG(LogLastUplink, Log, TEXT("Round %d starts, gear %d-%d"), GS->Round, GS->Gear[0], GS->Gear[1]);
	SetPhase(EUplinkPhase::Freeze, UplinkRules::FreezeSeconds);
	RespawnEveryone();
}

void AUplinkGameMode::RespawnEveryone()
{
	// Clear every old body first, so nobody spawns inside one
	TArray<AUplinkCharacter*> Old;
	for (TActorIterator<AUplinkCharacter> It(GetWorld()); It; ++It)
	{
		Old.Add(*It);
	}
	for (AUplinkCharacter* Character : Old)
	{
		if (AController* Controller = Character->GetController())
		{
			Controller->UnPossess();
		}
		Character->Destroy();
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* Player = It->Get(); Player && Player->PlayerState)
		{
			RestartPlayer(Player);
		}
	}
}

void AUplinkGameMode::CheckElimination(const APawn* Ignored)
{
	if (State()->Phase != EUplinkPhase::Playing)
	{
		return;
	}
	int32 AliveA, AliveB, Winner;
	float HealthA, HealthB;
	GetTeamStatus(0, Ignored, AliveA, HealthA);
	GetTeamStatus(1, Ignored, AliveB, HealthB);
	if (UplinkRules::IsEliminated(AliveA, AliveB, Winner))
	{
		EndRound(Winner);
	}
}

void AUplinkGameMode::EndRound(int32 Winner)
{
	AUplinkGameState* GS = State();
	GS->LastWinner = Winner;
	for (int32 Team = 0; Team < 2; ++Team)
	{
		GS->Gear[Team] = bHunt ? 0 : UplinkRules::NextGear(GS->Gear[Team], Team, Winner);
		GS->Scores[Team] += Team == Winner ? 1 : 0;
	}
	UE_LOG(LogLastUplink, Log, TEXT("Round %d won by %d, score %d-%d"), GS->Round, Winner, GS->Scores[0], GS->Scores[1]);

	const bool bMatchOver = FMath::Max(GS->Scores[0], GS->Scores[1]) >= GS->GetRoundsToWin();
	if (bMatchOver)
	{
		UE_LOG(LogLastUplink, Log, TEXT("Match won by %d"), Winner);
	}
	SetPhase(bMatchOver ? EUplinkPhase::MatchEnd : EUplinkPhase::RoundEnd,
		bMatchOver ? UplinkRules::MatchEndSeconds : UplinkRules::RoundEndSeconds);
}

void AUplinkGameMode::SpectateTeammate(APlayerController* Player, const APawn* Ignored) const
{
	const AUplinkPlayerState* PlayerState = Player ? Player->GetPlayerState<AUplinkPlayerState>() : nullptr;
	if (!PlayerState)
	{
		return;
	}
	for (TActorIterator<AUplinkCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != Ignored && It->IsAlive() && It->GetTeam() == PlayerState->Team)
		{
			Player->SetViewTargetWithBlend(*It);
			return;
		}
	}
}
