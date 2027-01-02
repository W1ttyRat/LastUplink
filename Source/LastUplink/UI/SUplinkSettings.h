// The settings page: display, graphics, mouse, field of view and volume. Changes apply at once and are saved on this PC.

#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericWindow.h"
#include "Widgets/SCompoundWidget.h"

class APlayerController;

class SUplinkSettings : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SUplinkSettings) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);

	/** The choice before or after Current, going round at the ends. Current is INDEX_NONE for a value not in the list */
	static int32 Step(int32 Current, int32 Direction, int32 Num);

private:
	TWeakObjectPtr<APlayerController> Owner;
	// Display mode and resolution wait for the Apply button
	EWindowMode::Type Mode = EWindowMode::WindowedFullscreen;
	FIntPoint Resolution = FIntPoint::ZeroValue;

	TSharedRef<SWidget> MakeTitle(const TCHAR* Label) const;
	TSharedRef<SWidget> MakeRow(const TCHAR* Label, const TSharedRef<SWidget>& Control) const;
	/** Other is shown for a value not in the list */
	TSharedRef<SWidget> MakeChoice(const TCHAR* Label, const TArray<FString>& Names, TFunction<int32()> Get, TFunction<void(int32)> Set, const FString& Other = TEXT("Custom"));
	TSharedRef<SWidget> MakeSlider(const TCHAR* Label, float& Value, float Min, float Max, float StepSize, TFunction<FString(float)> Format);
	FReply ApplyDisplay();
};
