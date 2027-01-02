// The loadout page: click a part of the gun and pick another. The choice is saved on this PC.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class APlayerController;
class AUplinkGunPreview;
class SBox;
class UStaticMesh;
class UUplinkWeaponData;
struct FUplinkWeaponPart;
struct FUplinkWeaponStats;

class SUplinkLoadout : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SUplinkLoadout) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual ~SUplinkLoadout();
	/** Runs only while the page is open */
	virtual void Tick(const FGeometry& Geometry, const double Time, const float DeltaTime) override;

	/** Ids of the saved parts, for every gun together */
	static TArray<FName> Load();

private:
	TWeakObjectPtr<APlayerController> Owner;
	TArray<TStrongObjectPtr<UUplinkWeaponData>> Guns;
	TArray<FName> Chosen;

	TSharedPtr<SBox> GunBox;
	TSharedPtr<SBox> OptionBox;
	/** The options of the open mount */
	TArray<TPair<FName, TSharedRef<SWidget>>> Choices;
	/** Pictures of those options, drawn in turn */
	struct FPartPicture
	{
		UStaticMesh* Mesh;
		TStrongObjectPtr<UTextureRenderTarget2D> Target;
		FSlateBrush Brush;
	};
	TArray<TSharedRef<FPartPicture>> PartPictures;
	int32 PicturesDrawn = 0;
	/** The option under the mouse or with keyboard focus, None for the standard part. The stat bars show what it would change */
	TOptional<FName> Hovered;
	TWeakObjectPtr<AUplinkGunPreview> Preview;
	TStrongObjectPtr<UTextureRenderTarget2D> Picture;
	const UUplinkWeaponData* Gun = nullptr;
	FName Mount;

	void ShowGun(const UUplinkWeaponData* NewGun);
	void ShowMount(FName NewMount);
	/** The button for one mount, with the name of its part */
	TSharedRef<SWidget> MakeMount(FName ForMount);
	/** Null is the part the gun comes with */
	FText GetPartName(FName ForMount, const FUplinkWeaponPart* Option) const;
	/** The chosen part, or null for the one the gun comes with */
	const FUplinkWeaponPart* Find(FName ForMount) const;
	/** A picture of the part alone, empty without a mesh */
	TSharedRef<SWidget> MakePartPicture(UStaticMesh* Mesh);
	/** One choice for the open mount. Option is null for the part the gun comes with */
	TSharedRef<SWidget> MakeOption(const FUplinkWeaponPart* Option);
	/** A bar for one stat. */
	TSharedRef<SWidget> MakeStat(const TCHAR* Label, const TCHAR* Unit, TFunction<float(const FUplinkWeaponStats&)> Get, bool bMoreIsBetter);
	/** Everything chosen, but with another part on the open mount */
	TArray<FName> With(FName Id) const;
	void Choose(FName Id);
};
