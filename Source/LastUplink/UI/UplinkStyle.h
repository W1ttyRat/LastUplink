// Colours, fonts and widget styles shared by the menu and the HUD.

#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

class STextBlock;
struct FButtonStyle;
struct FCheckBoxStyle;
struct FSlateBrush;

namespace UplinkStyle
{
	inline const FLinearColor Text(0.92f, 0.94f, 0.95f);
	inline const FLinearColor Dim(0.55f, 0.6f, 0.63f);
	/** Our team, and whatever is selected or under the mouse */
	inline const FLinearColor Good(0.35f, 0.75f, 1.f);
	/** A change for the better */
	inline const FLinearColor Better(0.3f, 0.85f, 0.4f);
	inline const FLinearColor Bad(1.f, 0.4f, 0.3f);

	FSlateFontInfo Bold(int32 Size);
	FSlateFontInfo Regular(int32 Size);

	const FButtonStyle& Button();
	/** For picking one of several options */
	const FCheckBoxStyle& Option();
	/** Behind a group of controls */
	const FSlateBrush* PanelBrush();

	/** A heading above a group of controls */
	TSharedRef<STextBlock> MakeHeading(const FString& Label);
}
