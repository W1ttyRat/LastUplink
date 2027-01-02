// Elimination rules, run by the host only: teams, rounds, gear and spawning.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "UplinkGameState.h"
#include "UplinkGameMode.generated.h"

class AUplinkCharacter;
class UUplinkWeaponData;

UCLASS()
class LASTUPLINK_API AUplinkGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AUplinkGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void OnPostLogin(AController* NewPlayer) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override { return false; }
	virtual void SetPlayerDefaults(APawn* PlayerPawn) override;

	/** Whether a ghillie hunt may start with the players in these two places: far apart and out of sight */
	static bool IsFairHunt(const UWorld* World, const FVector& A, const FVector& B);

	/** Called by a character when its health reaches zero */
	void OnCharacterDied(AUplinkCharacter* Victim);

	/** Once per round, before it starts: swaps the dealt gun for another one and some armour, or loses it */
	void Gamble(AUplinkCharacter* Character);

protected:
	/** Every player carries this */
	UPROPERTY(EditDefaultsOnly, Category = "Loadout") TObjectPtr<UUplinkWeaponData> Pistol;
	/** From gear level 1 each player is dealt a random one of these every round */
	UPROPERTY(EditDefaultsOnly, Category = "Loadout") TArray<TObjectPtr<UUplinkWeaponData>> MainGuns;
	/** The one of MainGuns both players carry in a ghillie hunt */
	UPROPERTY(EditDefaultsOnly, Category = "Loadout") TObjectPtr<UUplinkWeaponData> HuntGun;

private:
	int32 TeamSize = 1;
	bool bPractice = false;
	bool bHunt = false;
	FTimerHandle PhaseTimer;

	AUplinkGameState* State() const { return GetGameState<AUplinkGameState>(); }
	int32 CountPlayers(int32 Team, const AController* Ignored = nullptr) const;
	void GetTeamStatus(int32 Team, const APawn* Ignored, int32& OutAlive, float& OutHealth) const;

	void SetPhase(EUplinkPhase Phase, float Seconds);
	void OnPhaseExpired();
	void ResetMatch();
	void StartMatchIfFull();
	void StartRound();
	void RespawnEveryone();
	void CheckElimination(const APawn* Ignored = nullptr);
	void EndRound(int32 Winner);
	void Equip(AUplinkCharacter* Character) const;
	void SpawnTarget(const FTransform& Spot);
	void SpectateTeammate(APlayerController* Player, const APawn* Ignored) const;
};
