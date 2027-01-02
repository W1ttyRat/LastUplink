// Works out which parts a gun carries and what they do to its stats.

#include "UplinkWeaponData.h"
#include "Engine/StaticMesh.h"

FName FUplinkWeaponPart::GetId() const
{
	return Mesh ? Mesh->GetFName() : NAME_None;
}

FString FUplinkWeaponPart::Describe() const
{
	TArray<FString> Effects;
	if (bSuppressor)
	{
		Effects.Add(TEXT("Quiet, no flash"));
	}
	if (bOptic)
	{
		Effects.Add(ScopeFOV > 0.f ? TEXT("Magnified") : TEXT("Clear sight"));
	}
	const auto Add = [&Effects](const TCHAR* Name, float Scale)
	{
		if (const int32 Percent = FMath::RoundToInt((Scale - 1.f) * 100.f))
		{
			Effects.Add(FString::Printf(TEXT("%s %+d%%"), Name, Percent));
		}
	};
	Add(TEXT("Recoil"), RecoilScale);
	Add(TEXT("Hip spread"), HipSpreadScale);
	Add(TEXT("Aim time"), AimTimeScale);
	Add(TEXT("Reload time"), ReloadTimeScale);
	Add(TEXT("Magazine"), MagazineScale);
	Add(TEXT("Range"), RangeScale);
	Add(TEXT("Pellet spread"), PelletSpreadScale);
	return FString::Join(Effects, TEXT(", "));
}

TArray<FUplinkWeaponPart> UUplinkWeaponData::GetParts(const TArray<FName>& Chosen) const
{
	TArray<FUplinkWeaponPart> Result = Parts;
	for (const FUplinkWeaponPart& Option : Options)
	{
		if (!Chosen.Contains(Option.GetId()))
		{
			continue;
		}
		if (FUplinkWeaponPart* Current = Result.FindByPredicate([&Option](const FUplinkWeaponPart& Part) { return Part.Mount == Option.Mount; }))
		{
			*Current = Option;
		}
		else
		{
			Result.Add(Option);
		}
	}
	return Result;
}

FUplinkWeaponStats UUplinkWeaponData::GetStats(const TArray<FName>& Chosen) const
{
	FUplinkWeaponStats Result = Stats;
	float Magazine = Stats.MagazineSize;
	for (const FUplinkWeaponPart& Part : GetParts(Chosen))
	{
		Result.RecoilPitch *= Part.RecoilScale;
		Result.RecoilYaw *= Part.RecoilScale;
		Result.HipSpread *= Part.HipSpreadScale;
		Result.AimSeconds *= Part.AimTimeScale;
		Result.ReloadSeconds *= Part.ReloadTimeScale;
		Result.FalloffStart *= Part.RangeScale;
		Result.FalloffEnd *= Part.RangeScale;
		Result.PelletSpread *= Part.PelletSpreadScale;
		Result.bSuppressed |= Part.bSuppressor;
		if (Part.ScopeFOV > 0.f)
		{
			Result.AimFOV = Part.ScopeFOV;
		}
		Magazine *= Part.MagazineScale;
	}
	Result.MagazineSize = FMath::Max(1, FMath::RoundToInt(Magazine));
	return Result;
}
