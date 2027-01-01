// The player's controller: hit markers, the in-match menu and an optional auto-player for network tests.

#pragma once

#include "CoreMinimal.h"
#include "LastUplinkPlayerController.h"
#include "UplinkPlayerController.generated.h"

UCLASS()
class LASTUPLINK_API AUplinkPlayerController : public ALastUplinkPlayerController
{
	GENERATED_BODY()

public:
	UFUNCTION(Client, Unreliable) void ClientHitConfirmed(bool bHead, bool bKill);

	/** Sends the chosen gun parts to the host. Used right away before a round, otherwise from the next spawn. */
	UFUNCTION(Server, Reliable) void ServerSetParts(const TArray<FName>& PartIds);

	/** For the HUD */
	double LastHitTime = -1.0;
	bool bLastHitHead = false;
	bool bLastHitKill = false;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

protected:
	virtual void SetupInputComponent() override;
#if !UE_BUILD_SHIPPING
	virtual void PlayerTick(float DeltaTime) override;
#endif

private:
	TSharedPtr<class SWidget> Menu;
	void ToggleMenu();
#if !UE_BUILD_SHIPPING
	void AutoPlay();
#endif
};
