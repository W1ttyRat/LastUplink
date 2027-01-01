// One gun as data: stats, meshes, animation and sound. Swap the meshes here when the Blender guns are ready.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UplinkWeaponData.generated.h"

class UAnimInstance;
class UAnimMontage;
class UAnimSequenceBase;
class USkeletalMesh;
class USoundBase;

USTRUCT(BlueprintType)
struct FUplinkWeaponStats
{
	GENERATED_BODY()

	/** Body damage at close range */
	UPROPERTY(EditAnywhere) float Damage = 28.f;
	UPROPERTY(EditAnywhere) float HeadMultiplier = 4.f;
	/** Shots per second */
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0.1")) float FireRate = 6.f;
	UPROPERTY(EditAnywhere) bool bAutomatic = false;
	UPROPERTY(EditAnywhere) int32 MagazineSize = 12;
	UPROPERTY(EditAnywhere) float ReloadSeconds = 1.6f;

	/** Distances in cm */
	UPROPERTY(EditAnywhere) float FalloffStart = 1500.f;
	UPROPERTY(EditAnywhere) float FalloffEnd = 4000.f;
	UPROPERTY(EditAnywhere) float MinDamageScale = 0.6f;

	/** Cone half angles in degrees */
	UPROPERTY(EditAnywhere) float HipSpread = 1.5f;
	UPROPERTY(EditAnywhere) float AimSpread = 0.1f;
	UPROPERTY(EditAnywhere) float MoveSpread = 1.5f;

	/** Degrees of view kick per shot */
	UPROPERTY(EditAnywhere) float RecoilPitch = 0.9f;
	UPROPERTY(EditAnywhere) float RecoilYaw = 0.25f;

	UPROPERTY(EditAnywhere) float AimFOV = 70.f;
	UPROPERTY(EditAnywhere) float AimSeconds = 0.18f;
};

UCLASS(BlueprintType)
class LASTUPLINK_API UUplinkWeaponData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) FText DisplayName;
	UPROPERTY(EditAnywhere) FUplinkWeaponStats Stats;

	UPROPERTY(EditAnywhere) TObjectPtr<USkeletalMesh> Mesh;
	UPROPERTY(EditAnywhere) TSubclassOf<UAnimInstance> FirstPersonAnim;
	UPROPERTY(EditAnywhere) TSubclassOf<UAnimInstance> ThirdPersonAnim;
	UPROPERTY(EditAnywhere) TObjectPtr<UAnimMontage> FireMontage;
	UPROPERTY(EditAnywhere) TObjectPtr<UAnimSequenceBase> ReloadAnim;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> FireSound;

	/** Point the eye lines up with when aiming, in the gun mesh's space */
	UPROPERTY(EditAnywhere) FVector SightOffset = FVector(0.f, 0.f, 12.f);
	/** Distance from the eye to that point */
	UPROPERTY(EditAnywhere) float EyeRelief = 25.f;
};
