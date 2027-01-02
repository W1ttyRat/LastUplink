// Replicated match state.

#include "UplinkGameState.h"
#include "Net/UnrealNetwork.h"
#include "UplinkPlayerState.h"
#include "UplinkRules.h"
#include "UplinkWeaponData.h"

float AUplinkGameState::GetSecondsLeft() const
{
	return PhaseEndTime > 0.0 ? FMath::Max(0.0, PhaseEndTime - GetServerWorldTimeSeconds()) : 0.f;
}

int32 AUplinkGameState::GetRoundsToWin() const
{
	return bHunt ? UplinkRules::HuntRoundsToWin : UplinkRules::RoundsToWin;
}

void AUplinkGameState::MulticastKill_Implementation(const APlayerState* Killer, const APlayerState* Victim, const UUplinkWeaponData* Weapon, bool bHead)
{
	const AUplinkPlayerState* Dead = Cast<AUplinkPlayerState>(Victim);
	if (!Dead)
	{
		return; // already left
	}
	const FString Line = Killer && Weapon
		? FString::Printf(TEXT("%s  [%s%s]  %s"), *Killer->GetPlayerName(), *Weapon->DisplayName.ToString().ToUpper(), bHead ? TEXT(", HEADSHOT") : TEXT(""), *Dead->GetPlayerName())
		: FString::Printf(TEXT("%s  [FELL]"), *Dead->GetPlayerName());
	if (KillFeed.Num() >= 4)
	{
		KillFeed.RemoveAt(0);
	}
	KillFeed.Add({ Line, Dead->Team, GetWorld()->GetTimeSeconds() });
}

void AUplinkGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AUplinkGameState, Phase);
	DOREPLIFETIME(AUplinkGameState, PhaseEndTime);
	DOREPLIFETIME(AUplinkGameState, TeamSize);
	DOREPLIFETIME(AUplinkGameState, bHunt);
	DOREPLIFETIME(AUplinkGameState, Round);
	DOREPLIFETIME(AUplinkGameState, Scores);
	DOREPLIFETIME(AUplinkGameState, Gear);
	DOREPLIFETIME(AUplinkGameState, LastWinner);
}
