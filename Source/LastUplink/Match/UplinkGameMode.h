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

	/** Called by a character when its health reaches zero */
	void OnCharacterDied(AUplinkCharacter* Victim);

protected:
	/** Every player carries this */
	UPROPERTY(EditDefaultsOnly, Category = "Loadout") TObjectPtr<UUplinkWeaponData> Pistol;
	/** Added from gear level 1 */
	UPROPERTY(EditDefaultsOnly, Category = "Loadout") TObjectPtr<UUplinkWeaponData> Rifle;

private:
	int32 TeamSize = 1;
	bool bPractice = false;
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
	void SpawnTarget(const FTransform& Spot);
	void SpectateTeammate(APlayerController* Player, const APawn* Ignored) const;
};
