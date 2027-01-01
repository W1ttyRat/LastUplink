// Character movement with predicted sprinting and aiming, and no movement during the freeze phase.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UplinkMovementComponent.generated.h"

UCLASS()
class LASTUPLINK_API UUplinkMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UUplinkMovementComponent();

	UPROPERTY(EditDefaultsOnly, Category = "Uplink") float SprintSpeed = 600.f;
	UPROPERTY(EditDefaultsOnly, Category = "Uplink") float AimSpeedScale = 0.6f;

	/** Player intent, sent to the host inside each move */
	bool bWantsToSprint = false;
	/** Right click held: tighter spread */
	bool bWantsToAim = false;
	/** Right click tapped: looking down the sights */
	bool bWantsToScope = false;

	bool IsSprinting() const;

	virtual float GetMaxSpeed() const override;
	virtual bool CanAttemptJump() const override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;

private:
	bool IsFrozen() const;
};
