// The loadout page: pick the parts on each gun. The choice is saved on this PC.

#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class APlayerController;
class UUplinkWeaponData;
struct FUplinkWeaponPart;

class SUplinkLoadout : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SUplinkLoadout) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);

	/** Ids of the saved parts, for every gun together */
	static TArray<FName> Load();

private:
	TWeakObjectPtr<APlayerController> Owner;
	TArray<TStrongObjectPtr<UUplinkWeaponData>> Guns;
	TArray<FName> Chosen;

	TSharedRef<SWidget> MakeRow(const UUplinkWeaponData* Gun, FName Mount);
	/** The chosen part, or null for the one the gun comes with */
	const FUplinkWeaponPart* Find(const UUplinkWeaponData* Gun, FName Mount) const;
	FReply ShowNext(const UUplinkWeaponData* Gun, FName Mount);
};
