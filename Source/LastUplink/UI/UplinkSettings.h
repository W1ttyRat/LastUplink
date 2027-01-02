// The player's own settings that the engine's UGameUserSettings does not cover. Saved on this PC.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "UplinkSettings.generated.h"

// Not a UGameUserSettings subclass: the engine would see a new section without a version and delete the file, saved loadout included
UCLASS(Config = GameUserSettings)
class LASTUPLINK_API UUplinkSettings : public UObject
{
	GENERATED_BODY()

public:
	static constexpr float MinFOV = 80.f;
	static constexpr float MaxFOV = 110.f;

	UPROPERTY(Config) float FieldOfView = 90.f;
	UPROPERTY(Config) float MouseSensitivity = 1.f;
	/** On top of MouseSensitivity, while looking down the sights */
	UPROPERTY(Config) float AimSensitivity = 1.f;
	UPROPERTY(Config) bool bInvertMouseY = false;
	UPROPERTY(Config) float MasterVolume = 1.f;
	/** The first launch has picked a graphics quality */
	UPROPERTY(Config) bool bQualitySet = false;

	static UUplinkSettings& Get() { return *GetMutableDefault<UUplinkSettings>(); }

	/** The engine goes back to full volume on every map change, so each level's controller calls this */
	void ApplyVolume(const UWorld* World) const;
};
