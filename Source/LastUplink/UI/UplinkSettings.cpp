// The player's own settings that the engine's UGameUserSettings does not cover.

#include "UplinkSettings.h"
#include "AudioDevice.h"
#include "Engine/World.h"

void UUplinkSettings::ApplyVolume(const UWorld* World) const
{
	if (FAudioDevice* Audio = World ? World->GetAudioDeviceRaw() : nullptr)
	{
		Audio->SetTransientPrimaryVolume(FMath::Clamp(MasterVolume, 0.f, 1.f));
	}
}
