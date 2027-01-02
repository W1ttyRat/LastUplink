// A gun with its chosen parts in a small lit set, filmed from the side for the loadout page.

#include "UplinkGunPreview.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "UplinkWeaponData.h"

namespace
{
	constexpr float CameraFOV = 20.f;

	// Seen only by the camera here, and lit only by the lights here
	void Isolate(UPrimitiveComponent* Component)
	{
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetLightingChannels(false, false, true);
		Component->bVisibleInSceneCaptureOnly = true;
		Component->bForceMipStreaming = true;
	}
}

AUplinkGunPreview::AUplinkGunPreview()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>("Root");

	Body = CreateDefaultSubobject<USkeletalMeshComponent>("Body");
	Body->SetupAttachment(RootComponent);
	Isolate(Body);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Plain(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	Backdrop = CreateDefaultSubobject<UStaticMeshComponent>("Backdrop");
	Backdrop->SetupAttachment(RootComponent);
	Backdrop->SetStaticMesh(Plane.Object);
	Backdrop->SetMaterial(0, Plain.Object);
	Backdrop->SetRelativeLocationAndRotation(FVector(120.f, 0.f, 0.f), FRotator(90.f, 0.f, 0.f));
	Backdrop->SetRelativeScale3D(FVector(10.f));
	Isolate(Backdrop);

	SinglePart = CreateDefaultSubobject<UStaticMeshComponent>("SinglePart");
	SinglePart->SetupAttachment(RootComponent);
	Isolate(SinglePart);
	SinglePart->SetVisibility(false);

	const auto AddCamera = [this](const TCHAR* Name)
	{
		USceneCaptureComponent2D* Made = CreateDefaultSubobject<USceneCaptureComponent2D>(Name);
		Made->SetupAttachment(RootComponent);
		Made->FOVAngle = CameraFOV;
		Made->CaptureSource = SCS_FinalColorLDR;
		Made->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		Made->bCaptureEveryFrame = false;
		Made->bCaptureOnMovement = false;
		Made->bAlwaysPersistRenderingState = true; // for smooth edges, and the exposure is wrong without it
		// The same picture in every level
		Made->ShowFlags.SetAtmosphere(false);
		Made->ShowFlags.SetFog(false);
		Made->ShowFlags.SetSkyLighting(false);
		Made->ShowFlags.SetLumenGlobalIllumination(false);
		Made->ShowFlags.SetLumenReflections(false);
		Made->PostProcessSettings.bOverride_AutoExposureMethod = true;
		Made->PostProcessSettings.AutoExposureMethod = AEM_Manual;
		Made->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		Made->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
		return Made;
	};
	Camera = AddCamera(TEXT("Camera"));
	PartCamera = AddCamera(TEXT("PartCamera"));
	PartCamera->ShowOnlyComponent(SinglePart);
	PartCamera->ShowOnlyComponent(Backdrop);

	const auto AddLight = [this](const TCHAR* Name, const FVector& Location, float Candelas, float Size)
	{
		UPointLightComponent* Light = CreateDefaultSubobject<UPointLightComponent>(Name);
		Light->SetupAttachment(RootComponent);
		Light->SetRelativeLocation(Location);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(Candelas);
		Light->SetSourceRadius(Size);
		Light->SetAttenuationRadius(800.f);
		Light->SetLightingChannels(false, false, true);
		Light->SetCastShadows(false);
	};
	AddLight(TEXT("Key"), FVector(-150.f, 60.f, 160.f), 32.f, 40.f);
	AddLight(TEXT("Fill"), FVector(-200.f, -120.f, 10.f), 14.f, 60.f);
	AddLight(TEXT("Rim"), FVector(70.f, -40.f, 110.f), 20.f, 20.f);
}

void AUplinkGunPreview::Show(const UUplinkWeaponData* Gun, const TArray<FName>& Chosen)
{
	if (UMaterialInstanceDynamic* Material = Backdrop->CreateDynamicMaterialInstance(0))
	{
		Material->SetVectorParameterValue("Color", FLinearColor(0.004f, 0.006f, 0.008f));
	}
	for (const TPair<FName, TObjectPtr<UStaticMeshComponent>>& Part : Parts)
	{
		Part.Value->DestroyComponent();
	}
	Parts.Reset();
	// Turned a little, so it does not look flat
	Body->SetRelativeTransform(FTransform(FRotator(0.f, -12.f, 0.f)));
	Home = Body->GetComponentTransform();
	Body->SetSkeletalMeshAsset(Gun->Mesh);
	for (const FUplinkWeaponPart& Part : Gun->GetParts(Chosen))
	{
		UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
		Component->SetStaticMesh(Part.Mesh);
		Isolate(Component);
		Component->SetupAttachment(Body, Part.Mount);
		Component->RegisterComponent();
		Parts.Add(Part.Mount, Component);
	}

	// Leave room for the largest options, so the view does not move when a part changes
	FBox Box = Gun->Mesh->GetImportedBounds().GetBox().TransformBy(Home);
	for (const TArray<FUplinkWeaponPart>* List : { &Gun->Parts, &Gun->Options })
	{
		for (const FUplinkWeaponPart& Part : *List)
		{
			if (Part.Mesh)
			{
				Box += Part.Mesh->GetBoundingBox().TransformBy(Body->GetSocketTransform(Part.Mount));
			}
		}
	}
	const FVector Size = Box.GetSize();
	// The labels cover the top and bottom of the picture
	const float HalfWidth = 0.5f * FMath::Max(Size.Y * 1.12f, Size.Z * 1.6f * Width / Height);
	const float Distance = HalfWidth / FMath::Tan(FMath::DegreesToRadians(CameraFOV * 0.5f));
	Camera->SetWorldLocation(Box.GetCenter() - FVector(Distance, 0.f, 0.f));
	Camera->ShowOnlyActors = { this };
	Middle = Box.GetCenter();
	Turn(0.f);
}

void AUplinkGunPreview::Turn(float Degrees)
{
	Turned = FRotator::NormalizeAxis(Turned + Degrees);
	const FQuat Spin = FRotator(0.f, Turned, 0.f).Quaternion();
	Body->SetWorldLocationAndRotation(Middle + Spin.RotateVector(Home.GetLocation() - Middle), Spin * Home.GetRotation());
}

void AUplinkGunPreview::Film(UTextureRenderTarget2D* Target)
{
	Camera->TextureTarget = Target;
	Camera->CaptureSceneDeferred();
}

void AUplinkGunPreview::FilmPart(UStaticMesh* Mesh, FName Mount, UTextureRenderTarget2D* Target)
{
	// Turned more than the gun, to show its shape
	const FTransform Pose = Body->GetSocketTransform(Mount, RTS_Component) * FTransform(FRotator(0.f, -35.f, 0.f));
	SinglePart->SetStaticMesh(Mesh);
	SinglePart->SetRelativeTransform(Pose);
	const FBox Box = Mesh->GetBoundingBox().TransformBy(Pose);
	SinglePart->SetRelativeLocation(Pose.GetLocation() - Box.GetCenter());

	const FVector Size = Box.GetSize();
	const float HalfWidth = 0.55f * FMath::Max(Size.Y, Size.Z * Target->SizeX / Target->SizeY);
	PartCamera->SetRelativeLocation(FVector(-0.5f * Size.X - HalfWidth / FMath::Tan(FMath::DegreesToRadians(CameraFOV * 0.5f)), 0.f, 0.f));
	PartCamera->TextureTarget = Target;
	PartCamera->bCameraCutThisFrame = true; // or the last part shows through
	// Only visible now, so it is not in the picture of the gun
	SinglePart->SetVisibility(true);
	PartCamera->CaptureScene();
	SinglePart->SetVisibility(false);
}

FVector2D AUplinkGunPreview::Project(const FVector& Location) const
{
	// The camera always looks along X
	const FVector Offset = Location - Camera->GetComponentLocation();
	const double Half = Offset.X * FMath::Tan(FMath::DegreesToRadians(CameraFOV * 0.5f));
	return FVector2D(0.5 + 0.5 * Offset.Y / Half, 0.5 - 0.5 * Offset.Z / Half * Width / Height);
}

FBox2D AUplinkGunPreview::GetPartArea(FName Mount) const
{
	FBox2D Area(ForceInit);
	if (const TObjectPtr<UStaticMeshComponent>* Part = Parts.Find(Mount))
	{
		FVector Corners[8];
		(*Part)->GetStaticMesh()->GetBoundingBox().GetVertices(Corners);
		for (const FVector& Corner : Corners)
		{
			Area += Project((*Part)->GetComponentTransform().TransformPosition(Corner));
		}
	}
	else
	{
		Area += Project(Body->GetSocketLocation(Mount));
	}
	return Area;
}
