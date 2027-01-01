// Per-player data every player can see.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "UplinkPlayerState.generated.h"

UCLASS()
class LASTUPLINK_API AUplinkPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	/** 0 or 1 */
	UPROPERTY(Replicated) uint8 Team = 0;

	/** Host only: ids of the gun parts this player chose */
	TArray<FName> PartIds;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};
