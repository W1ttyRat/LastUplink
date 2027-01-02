// Match state every player can see: phase, clock, scores and gear levels.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "UplinkGameState.generated.h"

class UUplinkWeaponData;

UENUM()
enum class EUplinkPhase : uint8
{
	Waiting,	// warm-up until the match is full, no damage
	Freeze,		// spawned but cannot move or shoot
	Playing,
	RoundEnd,
	MatchEnd
};

UCLASS()
class LASTUPLINK_API AUplinkGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	UPROPERTY(Replicated) EUplinkPhase Phase = EUplinkPhase::Waiting;
	/** Server time when the phase ends, 0 if it has no limit */
	UPROPERTY(Replicated) double PhaseEndTime = 0.0;
	UPROPERTY(Replicated) int32 TeamSize = 1;
	/** Ghillie hunt: 1v1 with sniper rifles, random starts and no gear */
	UPROPERTY(Replicated) bool bHunt = false;
	UPROPERTY(Replicated) int32 Round = 0;
	UPROPERTY(Replicated) int32 Scores[2] = { 0, 0 };
	UPROPERTY(Replicated) uint8 Gear[2] = { 0, 0 };
	/** Team that won the last round, or UplinkRules::Draw */
	UPROPERTY(Replicated) int32 LastWinner = -1;

	/** Offline practice: no rounds, targets can be damaged. Never networked. */
	bool bPractice = false;

	/** Sent by the host for every death. Killer and Weapon are null after a fall. */
	UFUNCTION(NetMulticast, Reliable) void MulticastKill(const APlayerState* Killer, const APlayerState* Victim, const UUplinkWeaponData* Weapon, bool bHead);

	/** For the HUD, newest last */
	struct FKillLine
	{
		FString Text;
		int32 VictimTeam;
		double Time;
	};
	TArray<FKillLine> KillFeed;

	bool CanMove() const { return Phase != EUplinkPhase::Freeze; }
	bool CanShoot() const { return Phase == EUplinkPhase::Playing || Phase == EUplinkPhase::Waiting; }
	bool CanDamage() const { return Phase == EUplinkPhase::Playing || bPractice; }
	float GetSecondsLeft() const;
	int32 GetRoundsToWin() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};
