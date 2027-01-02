// One gun as data: stats, meshes, animation and sound. Swap the meshes here when the Blender guns are ready.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UplinkWeaponData.generated.h"

class UAnimInstance;
class UAnimSequenceBase;
class USkeletalMesh;
class USoundBase;
class UStaticMesh;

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
	/** More than one for a shotgun. Damage is per pellet, and they fly inside a cone with this half angle in degrees */
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1", ClampMax = "16")) int32 Pellets = 1;
	UPROPERTY(EditAnywhere) float PelletSpread = 0.f;
	UPROPERTY(EditAnywhere) float ReloadSeconds = 1.6f;

	/** Distances in cm */
	UPROPERTY(EditAnywhere) float FalloffStart = 1500.f;
	UPROPERTY(EditAnywhere) float FalloffEnd = 4000.f;
	UPROPERTY(EditAnywhere) float MinDamageScale = 0.6f;

	/** Cone half angles in degrees */
	UPROPERTY(EditAnywhere) float HipSpread = 1.5f;
	UPROPERTY(EditAnywhere) float AimSpread = 0.1f;
	UPROPERTY(EditAnywhere) float MoveSpread = 1.5f;

	/** Degrees of spread each shot adds, the most it can add, and how fast it goes away per second */
	UPROPERTY(EditAnywhere) float BloomPerShot = 0.5f;
	UPROPERTY(EditAnywhere) float BloomMax = 2.f;
	UPROPERTY(EditAnywhere) float BloomRecovery = 6.f;

	/** Degrees of view kick per shot */
	UPROPERTY(EditAnywhere) float RecoilPitch = 0.9f;
	UPROPERTY(EditAnywhere) float RecoilYaw = 0.25f;

	UPROPERTY(EditAnywhere) float AimFOV = 70.f;
	UPROPERTY(EditAnywhere) float AimSeconds = 0.18f;

	/** Quieter shots without a muzzle flash */
	UPROPERTY(EditAnywhere) bool bSuppressed = false;
};

/** A swappable part. Its mesh has its origin on the mount point, so any part made for that mount fits. */
USTRUCT(BlueprintType)
struct FUplinkWeaponPart
{
	GENERATED_BODY()

	/** Bone on the gun: Stock, Grip, Magazine, Handguard, Muzzle, Optic or Underbarrel */
	UPROPERTY(EditAnywhere) FName Mount;
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Mesh;
	UPROPERTY(EditAnywhere) FText DisplayName;

	/** What the part does to the gun's stats, 1 changes nothing */
	UPROPERTY(EditAnywhere) float RecoilScale = 1.f;
	UPROPERTY(EditAnywhere) float HipSpreadScale = 1.f;
	UPROPERTY(EditAnywhere) float AimTimeScale = 1.f;
	UPROPERTY(EditAnywhere) float ReloadTimeScale = 1.f;
	UPROPERTY(EditAnywhere) float MagazineScale = 1.f;
	UPROPERTY(EditAnywhere) float RangeScale = 1.f;
	UPROPERTY(EditAnywhere) float PelletSpreadScale = 1.f;
	UPROPERTY(EditAnywhere) bool bSuppressor = false;

	/** An optic replaces the gun's own aiming point with this one, measured from the mount */
	UPROPERTY(EditAnywhere) bool bOptic = false;
	UPROPERTY(EditAnywhere) FVector SightOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere) float EyeRelief = 20.f;
	/** Field of view through a magnified scope, 0 for an optic without magnification */
	UPROPERTY(EditAnywhere) float ScopeFOV = 0.f;

	/** How a pump or bolt moves between shots, in cm and degrees from where it rests */
	UPROPERTY(EditAnywhere) FVector CycleOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere) FRotator CycleTurn = FRotator::ZeroRotator;

	/** The mesh name, used to save a choice and send it to the host */
	FName GetId() const;
	/** The effects in words, for the loadout menu */
	FString Describe() const;
};

UCLASS(BlueprintType)
class LASTUPLINK_API UUplinkWeaponData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) FText DisplayName;
	UPROPERTY(EditAnywhere) FUplinkWeaponStats Stats;

	/** The gun body, and the parts it comes with */
	UPROPERTY(EditAnywhere) TObjectPtr<USkeletalMesh> Mesh;
	UPROPERTY(EditAnywhere) TArray<FUplinkWeaponPart> Parts;
	/** Other parts a player can choose. One replaces the part on the same mount. */
	UPROPERTY(EditAnywhere) TArray<FUplinkWeaponPart> Options;
	/** Arms pose while holding the gun */
	UPROPERTY(EditAnywhere) TObjectPtr<UAnimSequenceBase> IdleAnim;
	/** Eight directions each, ahead first and then clockwise */
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<UAnimSequenceBase>> WalkAnims;
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<UAnimSequenceBase>> JogAnims;
	UPROPERTY(EditAnywhere) TObjectPtr<UAnimSequenceBase> FallAnim;
	UPROPERTY(EditAnywhere) TObjectPtr<UAnimSequenceBase> ReloadAnim;
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> FireSound;

	/** Turns the gun in the right hand so its handguard meets the left hand */
	UPROPERTY(EditAnywhere) FRotator GripRotation = FRotator::ZeroRotator;

	/** Where the left hand takes the magazine or the loading port, from where it holds the gun, in the gun mesh's space */
	UPROPERTY(EditAnywhere) FVector ReloadHandOffset = FVector(0.f, -16.f, -15.f);
	/** Loaded with single shells, so the magazine stays on the gun */
	UPROPERTY(EditAnywhere) bool bLoadsShells = false;

	/** Shows the left arm only while reloading, so it does not cover the view */
	UPROPERTY(EditAnywhere) bool bHideLeftArm = false;

	/** Where the gun sits on screen when not aiming: forward, right and up from the eye */
	UPROPERTY(EditAnywhere) FVector HipOffset = FVector(38.f, 13.f, -19.f);

	/** Point the eye lines up with when aiming, in the gun mesh's space */
	UPROPERTY(EditAnywhere) FVector SightOffset = FVector(0.f, 0.f, 12.f);
	/** Distance from the eye to that point */
	UPROPERTY(EditAnywhere) float EyeRelief = 25.f;

	/** The gun's parts and stats with the chosen part ids. Ids that are not options of this gun are ignored. */
	TArray<FUplinkWeaponPart> GetParts(const TArray<FName>& Chosen) const;
	FUplinkWeaponStats GetStats(const TArray<FName>& Chosen) const;
};
