// A gun with its chosen parts in a small lit set, filmed from the side for the loadout page. Only exists on this PC.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UplinkGunPreview.generated.h"

class USceneCaptureComponent2D;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextureRenderTarget2D;
class UUplinkWeaponData;

UCLASS(NotPlaceable, Transient)
class AUplinkGunPreview : public AActor
{
	GENERATED_BODY()

public:
	static constexpr int32 Width = 1920;
	static constexpr int32 Height = 1000;

	AUplinkGunPreview();

	void Show(const UUplinkWeaponData* Gun, const TArray<FName>& Chosen);
	/** Turns the gun around its middle, in degrees */
	void Turn(float Degrees);
	/** Draws the next picture into the target */
	void Film(UTextureRenderTarget2D* Target);
	/** Draws one part alone into the target, turned the way it sits on the gun */
	void FilmPart(UStaticMesh* Mesh, FName Mount, UTextureRenderTarget2D* Target);
	/** Where the part on a mount is in the picture, 0 to 1. Only a point if there is no part. */
	FBox2D GetPartArea(FName Mount) const;

private:
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Backdrop;
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Camera;
	/** For the pictures of single parts */
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> PartCamera;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> SinglePart;
	UPROPERTY() TMap<FName, TObjectPtr<UStaticMeshComponent>> Parts;

	FTransform Home;
	FVector Middle = FVector::ZeroVector;
	float Turned = 0.f;

	FVector2D Project(const FVector& Location) const;
};
