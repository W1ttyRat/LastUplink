// The networked player: health, guns and shooting. The owner predicts its own shots, the host decides every hit.

#pragma once

#include "CoreMinimal.h"
#include "LastUplinkCharacter.h"
#include "Engine/NetSerialization.h"
#include "UplinkRules.h"
#include "UplinkWeaponData.h"
#include "UplinkCharacter.generated.h"

class UMaterialInterface;
class UNiagaraSystem;
class UPointLightComponent;
class USoundAttenuation;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;
class UUplinkAnimInstance;
class UUplinkMovementComponent;

UCLASS(abstract)
class LASTUPLINK_API AUplinkCharacter : public ALastUplinkCharacter
{
	GENERATED_BODY()

public:
	AUplinkCharacter(const FObjectInitializer& ObjectInitializer);

	/** Host only, right after spawning */
	void InitForRound(uint8 InTeam, const TArray<UUplinkWeaponData*>& Loadout, const TArray<FName>& InParts, float InArmour);
	/** Host only. Rebuilds and reloads the guns, so not for use while a round is being played */
	void SetParts(const TArray<FName>& InParts);

	bool IsAlive() const { return Health > 0.f; }
	float GetHealth() const { return Health; }
	float GetArmour() const { return Armour; }
	uint8 GetTeam() const { return Team; }
	const UUplinkWeaponData* GetWeapon() const;
	/** The best gun carried, whichever is in hand */
	const UUplinkWeaponData* GetMainWeapon() const { return Weapons.IsEmpty() ? nullptr : Weapons.Last(); }
	/** The current gun's stats with its parts */
	const FUplinkWeaponStats& GetStats() const;
	bool HasOptic() const { return !OpticMount.IsNone(); }
	/** Looking through a magnified scope, which covers the screen and hides the gun */
	bool IsInScope() const { return bScope && AimAlpha > 0.9f; }
	int32 GetAmmo() const { return Ammo.IsValidIndex(Slot) ? Ammo[Slot] : 0; }
	bool IsReloading() const { return ReloadEndTime > 0.0; }
	/** Also right for other players, whose machines do not know when a reload ends */
	bool IsReloadShown() const { return GetLocalRole() == ROLE_SimulatedProxy ? bReplicatedReloading : IsReloading(); }
	float GetGunKick() const { return GunKick; }
	bool IsAiming() const;
	float GetAimAlpha() const { return AimAlpha; }
	float GetSpreadDegrees() const;

	void StartFire();
	void StopFire();
	void StartReload();
	void SwitchWeapon();
	void SetSprint(bool bOn);
	/** Right click: hold to tighten the spread, tap to look down the sights and tap again to stop */
	void PressAim();
	void ReleaseAim();
	void SetScope(bool bOn);
	void ToggleCrouch();
	void ToggleProne();
	bool IsProne() const;
	/** Capsules around the parts of the body as it is posed now. The head is first. */
	TArray<FUplinkHitVolume> GetHitVolumes() const;

	virtual void PostInitializeComponents() override;
	virtual void Tick(float DeltaTime) override;
	virtual FVector GetPawnViewLocation() const override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void FellOutOfWorld(const UDamageType& DamageType) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Input") TObjectPtr<UInputAction> FireAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input") TObjectPtr<UInputAction> AimAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input") TObjectPtr<UInputAction> ReloadAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input") TObjectPtr<UInputAction> SwitchAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input") TObjectPtr<UInputAction> SprintAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input") TObjectPtr<UInputAction> CrouchAction;

	/** Replace the normal body and arms on the forest map */
	UPROPERTY(EditDefaultsOnly, Category = "Outfit") TObjectPtr<USkeletalMesh> GhillieBody;
	UPROPERTY(EditDefaultsOnly, Category = "Outfit") TObjectPtr<USkeletalMesh> GhillieArms;
	/** The armbands of each team */
	UPROPERTY(EditDefaultsOnly, Category = "Outfit") TArray<TObjectPtr<UMaterialInterface>> TeamMaterials;

	/** Made by Art/Effects/build_effects.py. They point along X: out of the barrel, or away from what was hit. */
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<UNiagaraSystem> MuzzleEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<UNiagaraSystem> TracerEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<UNiagaraSystem> ImpactEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<UNiagaraSystem> BloodEffect;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<UMaterialInterface> BulletHole;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<USoundAttenuation> ShotAttenuation;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TArray<TObjectPtr<USoundBase>> StepSounds;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<USoundAttenuation> StepAttenuation;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<USoundBase> MagazineOutSound;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<USoundBase> MagazineInSound;
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<USoundBase> ShellSound;
	/** The pump or bolt after a reload */
	UPROPERTY(EditDefaultsOnly, Category = "Effects") TObjectPtr<USoundBase> RackSound;

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void MouseLookInput(const FInputActionValue& Value) override;
	virtual void DoAim(float Yaw, float Pitch) override;
	virtual void DoMove(float Right, float Forward) override;
	virtual void DoJumpStart() override;
	virtual void Landed(const FHitResult& Hit) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USkeletalMeshComponent> FirstPersonGun;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USkeletalMeshComponent> ThirdPersonGun;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPointLightComponent> MuzzleFlash;

	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> GunParts;
	/** A pump or bolt, in both views */
	struct FCyclingPart
	{
		TWeakObjectPtr<UStaticMeshComponent> Component;
		FVector Offset;
		FRotator Turn;
	};
	TArray<FCyclingPart> CyclingParts;
	double CycleStartTime = -100.0;
	/** The magazine on each gun, which a reload takes out */
	TWeakObjectPtr<UStaticMeshComponent> FirstPersonMagazine, ThirdPersonMagazine;
	/** How far into the reload, from 0 to 1. Kept on every machine. */
	float ReloadPhase = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_Health) float Health = 100.f;
	UPROPERTY(Replicated) float Armour = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Team) uint8 Team = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Weapons) TArray<TObjectPtr<UUplinkWeaponData>> Weapons;
	/** Ids of the chosen parts, for every gun together */
	UPROPERTY(ReplicatedUsing = OnRep_Weapons) TArray<FName> PartIds;
	UPROPERTY(ReplicatedUsing = OnRep_Slot) uint8 ReplicatedSlot = 0;
	UPROPERTY(Replicated) bool bReplicatedAiming = false;
	UPROPERTY(Replicated) bool bReplicatedProne = false;
	UPROPERTY(Replicated) bool bReplicatedReloading = false;

	UFUNCTION() void OnRep_Health();
	UFUNCTION() void OnRep_Team();
	UFUNCTION() void OnRep_Weapons();
	UFUNCTION() void OnRep_Slot();

	// Kept separately by the owner and the host. Reliable RPCs run in order, so the two stay equal,
	// and the host corrects the owner whenever it refuses a shot.
	TArray<int32> Ammo;
	TArray<FUplinkWeaponStats> WeaponStats; // one per gun, worked out from PartIds
	uint8 Slot = 0;
	double ReloadEndTime = 0.0;

	// Owner only
	bool bTriggerHeld = false;
	double NextShotTime = 0.0;
	int32 ShotSeed = 0;
	double AimPressTime = -1.0;
	FVector2D RecoilToApply = FVector2D::ZeroVector; // yaw, pitch
	float RecoilToRecover = 0.f;
	float LastPitch = 0.f;
	bool bSprintHeld = false;

	// Kept by the owner and the host, like the ammo
	float Bloom = 0.f;
	double LastShotTime = -1.0;

	// Host only
	struct FSnapshot
	{
		double Time;
		TArray<FUplinkHitVolume> Body;
	};
	TArray<FSnapshot> History;
	double NextAllowedShot = 0.0;

	float AimAlpha = 0.f;
	float FocusAlpha = 0.f;
	float GunKick = 0.f;

	// How the gun moves in the hands
	FRotator LastView = FRotator::ZeroRotator;
	FVector2D Sway = FVector2D::ZeroVector; // yaw, pitch
	float Stride = 0.f, BobPhase = 0.f, SprintAlpha = 0.f, LandDip = 0.f;
	double DrawTime = -100.0;
	double FlashEndTime = 0.0;
	bool bDeathShown = false;
	float StepDistance = 0.f;
	FName OpticMount;
	FVector OpticOffset = FVector::ZeroVector;
	float OpticRelief = 0.f;
	bool bScope = false;

	UUplinkMovementComponent* Movement() const;
	bool CanShootNow() const;
	void SetSlot(uint8 NewSlot);
	void ApplyWeaponVisuals();
	UUplinkAnimInstance* GetArms() const;
	void AttachParts(USkeletalMeshComponent* Gun, const TArray<FUplinkWeaponPart>& Parts);
	void StandUp();
	void UpdateReload();
	void UpdateReloadView(float DeltaTime);
	void UpdateGunMotion(float DeltaTime);
	void UpdateCycling();
	void UpdateFiring(float DeltaTime);
	void UpdateRecoil(float DeltaTime);
	float GetEyeHeight() const;
	void UpdateStance(float DeltaTime);
	FSnapshot MakeSnapshot(double Time) const;
	void UpdateSteps(float DeltaTime);
	void FireOnce();
	void AddBloom();
	bool IsFiringPaused() const;
	static float GetHipFOV();
	float GetAimedFOV() const;
	void UpdateViewmodel(const FMinimalViewInfo& View);

	FSnapshot GetSnapshotAt(double Time) const;
	void ResolveShot(const FVector& Origin, const TArray<FVector>& Directions);
	void TakeShot(float Damage, AUplinkCharacter* Shooter, bool bHead);
	void Die(AUplinkCharacter* Killer = nullptr, bool bHead = false);
	void ShowDeath();
	/** One end per pellet. Bit N of HitWorld is set if pellet N hit the level */
	void PlayShotEffects(const TArray<FVector_NetQuantize>& Ends, uint16 HitWorld);

	UFUNCTION(Server, Reliable) void ServerFire(FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction, int32 Seed);
	UFUNCTION(Server, Reliable) void ServerReload();
	UFUNCTION(Server, Reliable) void ServerSetSlot(uint8 NewSlot);
	UFUNCTION(Client, Reliable) void ClientCorrectAmmo(uint8 InSlot, int32 InAmmo);
	UFUNCTION(NetMulticast, Unreliable) void MulticastShot(const TArray<FVector_NetQuantize>& Ends, uint16 HitWorld);
};
