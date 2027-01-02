// Colours, fonts and widget styles shared by the menu and the HUD.

#include "UplinkStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor Rest(0.022f, 0.027f, 0.033f, 0.9f);
	const FLinearColor Hover(0.04f, 0.07f, 0.095f);
	const FLinearColor Press(0.015f, 0.03f, 0.04f);
	const FLinearColor Selected(0.012f, 0.07f, 0.13f);

	FSlateRoundedBoxBrush Box(const FLinearColor& Fill, const FLinearColor& Edge = FLinearColor(1.f, 1.f, 1.f, 0.07f))
	{
		return FSlateRoundedBoxBrush(Fill, 4.f, Edge, 1.f);
	}
}

FSlateFontInfo UplinkStyle::Bold(int32 Size)
{
	return FCoreStyle::GetDefaultFontStyle("Bold", Size);
}

FSlateFontInfo UplinkStyle::Regular(int32 Size)
{
	return FCoreStyle::GetDefaultFontStyle("Regular", Size);
}

const FButtonStyle& UplinkStyle::Button()
{
	static const FButtonStyle Style = FButtonStyle(FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button"))
		.SetNormal(Box(Rest))
		.SetHovered(Box(Hover))
		.SetPressed(Box(Press))
		.SetDisabled(Box(Rest))
		.SetNormalForeground(Text)
		.SetHoveredForeground(Good)
		.SetPressedForeground(Good)
		.SetDisabledForeground(Dim)
		.SetNormalPadding(FMargin(0.f))
		.SetPressedPadding(FMargin(0.f));
	return Style;
}

const FCheckBoxStyle& UplinkStyle::Option()
{
	static const FCheckBoxStyle Style = FCheckBoxStyle()
		.SetCheckBoxType(ESlateCheckBoxType::ToggleButton)
		.SetUncheckedImage(Box(Rest))
		.SetUncheckedHoveredImage(Box(Hover))
		.SetUncheckedPressedImage(Box(Press))
		.SetCheckedImage(Box(Selected, Good))
		.SetCheckedHoveredImage(Box(Selected, Good))
		.SetCheckedPressedImage(Box(Selected, Good))
		.SetForegroundColor(Text)
		.SetHoveredForegroundColor(Good)
		.SetPressedForegroundColor(Good)
		.SetCheckedForegroundColor(Text)
		.SetCheckedHoveredForegroundColor(Text)
		.SetCheckedPressedForegroundColor(Text)
		.SetPadding(FMargin(10.f, 8.f));
	return Style;
}

const FSlateBrush* UplinkStyle::PanelBrush()
{
	static const FSlateRoundedBoxBrush Brush = Box(FLinearColor(0.008f, 0.01f, 0.013f, 0.82f));
	return &Brush;
}

TSharedRef<STextBlock> UplinkStyle::MakeHeading(const FString& Label)
{
	return SNew(STextBlock).Text(FText::FromString(Label.ToUpper())).Font(Bold(14)).ColorAndOpacity(Good);
}
