// Predicted sprinting, aiming and lying down.

#include "UplinkMovementComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "UplinkGameState.h"

namespace
{
	class FUplinkSavedMove : public FSavedMove_Character
	{
		using Super = FSavedMove_Character;

	public:
		bool bSprint = false;
		bool bAim = false;
		bool bScope = false;
		bool bProne = false;

		virtual void Clear() override
		{
			Super::Clear();
			bSprint = bAim = bScope = bProne = false;
		}

		virtual uint8 GetCompressedFlags() const override
		{
			return Super::GetCompressedFlags() | (bSprint ? FLAG_Custom_0 : 0) | (bAim ? FLAG_Custom_1 : 0) | (bScope ? FLAG_Custom_2 : 0) | (bProne ? FLAG_Custom_3 : 0);
		}

		virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
		{
			const FUplinkSavedMove* Other = static_cast<const FUplinkSavedMove*>(NewMove.Get());
			return bSprint == Other->bSprint && bAim == Other->bAim && bScope == Other->bScope && bProne == Other->bProne && Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
		}

		virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
		{
			Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);
			const UUplinkMovementComponent* Movement = CastChecked<UUplinkMovementComponent>(C->GetCharacterMovement());
			bSprint = Movement->bWantsToSprint;
			bAim = Movement->bWantsToAim;
			bScope = Movement->bWantsToScope;
			bProne = Movement->bWantsToProne;
		}
	};

	class FUplinkPredictionData : public FNetworkPredictionData_Client_Character
	{
	public:
		using FNetworkPredictionData_Client_Character::FNetworkPredictionData_Client_Character;
		virtual FSavedMovePtr AllocateNewMove() override { return MakeShared<FUplinkSavedMove>(); }
	};
}

UUplinkMovementComponent::UUplinkMovementComponent()
{
	MaxWalkSpeed = 400.f;
	MaxWalkSpeedCrouched = 200.f;
	// Quick to start, stop and turn
	MaxAcceleration = 4500.f;
	BrakingDecelerationWalking = 3000.f;
	// As high as the engine's default jump, but not as floaty
	GravityScale = 1.35f;
	JumpZVelocity = 488.f;
	AirControl = 0.3f;
	BrakingDecelerationFalling = 1500.f;
	SetCrouchedHalfHeight(60.f);
	NavAgentProps.bCanCrouch = true;
}

bool UUplinkMovementComponent::IsFrozen() const
{
	const AUplinkGameState* GS = GetWorld() ? GetWorld()->GetGameState<AUplinkGameState>() : nullptr;
	return GS && !GS->CanMove();
}

bool UUplinkMovementComponent::IsSprinting() const
{
	// Forwards only
	return bWantsToSprint && !bWantsToAim && !bWantsToScope && !IsCrouching() && UpdatedComponent
		&& (Acceleration.GetSafeNormal() | UpdatedComponent->GetForwardVector()) > 0.5;
}

float UUplinkMovementComponent::GetMaxSpeed() const
{
	if (IsFrozen())
	{
		return 0.f;
	}
	if (IsSprinting())
	{
		return SprintSpeed;
	}
	if (IsProne())
	{
		return ProneSpeed;
	}
	return Super::GetMaxSpeed() * ((bWantsToAim || bWantsToScope) && !IsCrouching() ? AimSpeedScale : 1.f);
}

bool UUplinkMovementComponent::CanAttemptJump() const
{
	return !IsFrozen() && Super::CanAttemptJump();
}

void UUplinkMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	bWantsToAim = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
	bWantsToScope = (Flags & FSavedMove_Character::FLAG_Custom_2) != 0;
	bWantsToProne = (Flags & FSavedMove_Character::FLAG_Custom_3) != 0;
}

FNetworkPredictionData_Client* UUplinkMovementComponent::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		UUplinkMovementComponent* Mutable = const_cast<UUplinkMovementComponent*>(this);
		Mutable->ClientPredictionData = new FUplinkPredictionData(*this);
	}
	return ClientPredictionData;
}
