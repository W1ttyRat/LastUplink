// Per-player data every player can see.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "UplinkPlayerState.generated.h"

UENUM()
enum class EUplinkDeal : uint8
{
	None,	// no main gun at this gear level
	Dealt,	// may still gamble
	Won,
	Bust
};

UCLASS()
class LASTUPLINK_API AUplinkPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	/** 0 or 1 */
	UPROPERTY(Replicated) uint8 Team = 0;

	/** How this round's main gun was come by */
	UPROPERTY(Replicated) EUplinkDeal Deal = EUplinkDeal::None;
	/** Host only: which of the game mode's main guns, or INDEX_NONE */
	int32 MainGun = INDEX_NONE;

	/** Host only: ids of the gun parts this player chose */
	TArray<FName> PartIds;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};
