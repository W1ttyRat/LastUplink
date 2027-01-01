// The loadout page: pick the parts on each gun.

#include "SUplinkLoadout.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "UplinkPlayerController.h"
#include "UplinkWeaponData.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const TCHAR* LoadoutSection = TEXT("UplinkLoadout");
	const TCHAR* LoadoutKey = TEXT("Parts");
}

TArray<FName> SUplinkLoadout::Load()
{
	TArray<FString> Names;
	GConfig->GetArray(LoadoutSection, LoadoutKey, Names, GGameUserSettingsIni);
	TArray<FName> Result;
	for (const FString& Name : Names)
	{
		Result.Add(FName(*Name.Left(NAME_SIZE - 1)));
	}
	return Result;
}

void SUplinkLoadout::Construct(const FArguments& Args)
{
	Owner = Args._Owner;
	Chosen = Load();

	const TSharedRef<SHorizontalBox> Columns = SNew(SHorizontalBox);
	for (const TCHAR* Path : { TEXT("/Game/Uplink/Weapons/DA_Rifle.DA_Rifle"), TEXT("/Game/Uplink/Weapons/DA_Pistol.DA_Pistol") })
	{
		UUplinkWeaponData* Gun = LoadObject<UUplinkWeaponData>(nullptr, Path);
		if (!ensure(Gun))
		{
			continue;
		}
		Guns.Emplace(Gun);
		const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		Rows->AddSlot().AutoHeight().Padding(0.f, 6.f)
		[
			SNew(STextBlock).Text(Gun->DisplayName).Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))
		];
		TArray<FName> Mounts;
		for (const FUplinkWeaponPart& Option : Gun->Options)
		{
			Mounts.AddUnique(Option.Mount);
		}
		for (const FName Mount : Mounts)
		{
			Rows->AddSlot().AutoHeight().Padding(0.f, 6.f)[MakeRow(Gun, Mount)];
		}
		Columns->AddSlot().FillWidth(1.f).Padding(12.f, 0.f)[Rows];
	}
	ChildSlot[Columns];
}

TSharedRef<SWidget> SUplinkLoadout::MakeRow(const UUplinkWeaponData* Gun, FName Mount)
{
	return SNew(SButton).ContentPadding(FMargin(12.f, 8.f)).OnClicked(FOnClicked::CreateSP(this, &SUplinkLoadout::ShowNext, Gun, Mount))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 16)).Text_Lambda([this, Gun, Mount]()
				{
					const FUplinkWeaponPart* Part = Find(Gun, Mount);
					const bool bHasStandard = Gun->Parts.ContainsByPredicate([Mount](const FUplinkWeaponPart& Other) { return Other.Mount == Mount; });
					return FText::FromString(FString::Printf(TEXT("%s: %s"), *Mount.ToString(),
						Part ? *Part->DisplayName.ToString() : bHasStandard ? TEXT("Standard") : TEXT("None")));
				})
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12)).Text_Lambda([this, Gun, Mount]()
				{
					const FUplinkWeaponPart* Part = Find(Gun, Mount);
					return FText::FromString(Part ? Part->Describe() : TEXT("No changes"));
				})
			]
		];
}

const FUplinkWeaponPart* SUplinkLoadout::Find(const UUplinkWeaponData* Gun, FName Mount) const
{
	return Gun->Options.FindByPredicate([this, Mount](const FUplinkWeaponPart& Option) { return Option.Mount == Mount && Chosen.Contains(Option.GetId()); });
}

FReply SUplinkLoadout::ShowNext(const UUplinkWeaponData* Gun, FName Mount)
{
	// The choices in order, starting with the part the gun comes with
	TArray<FName> Ids = { NAME_None };
	for (const FUplinkWeaponPart& Option : Gun->Options)
	{
		if (Option.Mount == Mount)
		{
			Ids.Add(Option.GetId());
		}
	}
	const FUplinkWeaponPart* Current = Find(Gun, Mount);
	const FName Next = Ids[(Ids.Find(Current ? Current->GetId() : NAME_None) + 1) % Ids.Num()];
	Chosen.RemoveAll([&Ids](FName Id) { return Ids.Contains(Id); });
	if (!Next.IsNone())
	{
		Chosen.Add(Next);
	}

	TArray<FString> Names;
	for (const FName Id : Chosen)
	{
		Names.Add(Id.ToString());
	}
	GConfig->SetArray(LoadoutSection, LoadoutKey, Names, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	if (AUplinkPlayerController* Player = Cast<AUplinkPlayerController>(Owner.Get()))
	{
		Player->ServerSetParts(Chosen);
	}
	return FReply::Handled();
}
