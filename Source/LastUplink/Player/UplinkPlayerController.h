// The player's controller: hit and damage feedback, the in-match menu and an optional auto-player for network tests.

#pragma once

#include "CoreMinimal.h"
#include "LastUplinkPlayerController.h"
#include "Engine/NetSerialization.h"
#include "UplinkPlayerController.generated.h"

UCLASS()
class LASTUPLINK_API AUplinkPlayerController : public ALastUplinkPlayerController
{
	GENERATED_BODY()

public:
	UFUNCTION(Client, Unreliable) void ClientHitConfirmed(bool bHead, bool bKill);
	UFUNCTION(Client, Unreliable) void ClientDamaged(FVector_NetQuantize From);

	/** Sends the chosen gun parts to the host. Used right away before a round, otherwise from the next spawn. */
	UFUNCTION(Server, Reliable) void ServerSetParts(const TArray<FName>& PartIds);

	/** Asks the host to gamble the dealt gun, see AUplinkGameMode::Gamble */
	UFUNCTION(Server, Reliable) void ServerGamble();

	/** For the HUD */
	double LastHitTime = -1.0;
	bool bLastHitHead = false;
	bool bLastHitKill = false;
	static constexpr double DamageSeconds = 1.2;
	struct FDamageMark
	{
		FVector From;
		double Time;
	};
	TArray<FDamageMark> DamageMarks;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<USoundBase> HitSound;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<USoundBase> HeadshotSound;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<USoundBase> KillSound;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<USoundBase> HurtSound;

	virtual void SetupInputComponent() override;
#if !UE_BUILD_SHIPPING
	virtual void PlayerTick(float DeltaTime) override;
#endif

private:
	TSharedPtr<class SWidget> Menu;
	void ToggleMenu();
	void ToggleProne();
	void Gamble();
#if !UE_BUILD_SHIPPING
	void AutoPlay();
#endif
};
