// Replicated match state.

#include "UplinkGameState.h"
#include "Net/UnrealNetwork.h"

float AUplinkGameState::GetSecondsLeft() const
{
	return PhaseEndTime > 0.0 ? FMath::Max(0.0, PhaseEndTime - GetServerWorldTimeSeconds()) : 0.f;
}

void AUplinkGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AUplinkGameState, Phase);
	DOREPLIFETIME(AUplinkGameState, PhaseEndTime);
	DOREPLIFETIME(AUplinkGameState, TeamSize);
	DOREPLIFETIME(AUplinkGameState, Round);
	DOREPLIFETIME(AUplinkGameState, Scores);
	DOREPLIFETIME(AUplinkGameState, Gear);
	DOREPLIFETIME(AUplinkGameState, LastWinner);
}
