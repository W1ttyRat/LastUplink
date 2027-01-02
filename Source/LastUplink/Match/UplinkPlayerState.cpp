// Replicated per-player data.

#include "UplinkPlayerState.h"
#include "Net/UnrealNetwork.h"

void AUplinkPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AUplinkPlayerState, Team);
	DOREPLIFETIME(AUplinkPlayerState, Deal);
}
