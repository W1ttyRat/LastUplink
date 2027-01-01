// The menu, written in Slate so it needs no widget assets.

#include "SUplinkMenu.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"
#include "SUplinkLoadout.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void SUplinkMenu::Construct(const FArguments& Args)
{
	Owner = Args._Owner;
	OnResume = Args._OnResume;

	const TSharedRef<SVerticalBox> Items = SNew(SVerticalBox);
	const auto Add = [&Items](const TSharedRef<SWidget>& Widget) { Items->AddSlot().AutoHeight().Padding(0.f, 6.f)[Widget]; };

	Add(SNew(STextBlock).Text(FText::FromString(TEXT("LAST UPLINK"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 36)));
	if (Args._InMatch)
	{
		Add(MakeButton(TEXT("Resume"), FOnClicked::CreateLambda([this]() { OnResume.ExecuteIfBound(); return FReply::Handled(); })));
		Add(MakeButton(TEXT("Loadout"), FOnClicked::CreateSP(this, &SUplinkMenu::ShowPage, 1)));
		Add(MakeButton(TEXT("Leave match"), FOnClicked::CreateSP(this, &SUplinkMenu::Leave)));
	}
	else
	{
		Add(MakeButton(TEXT("Practice"), FOnClicked::CreateSP(this, &SUplinkMenu::OpenArena, FString(TEXT("Practice=1")))));
		Add(MakeButton(TEXT("Loadout"), FOnClicked::CreateSP(this, &SUplinkMenu::ShowPage, 1)));
		Add(MakeButton(TEXT("Host 1v1"), FOnClicked::CreateSP(this, &SUplinkMenu::OpenArena, FString(TEXT("listen?TeamSize=1")))));
		Add(MakeButton(TEXT("Host 2v2"), FOnClicked::CreateSP(this, &SUplinkMenu::OpenArena, FString(TEXT("listen?TeamSize=2")))));
		Add(SNew(STextBlock).Text(FText::FromString(TEXT("Host's IP address"))).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12)));
		Add(SAssignNew(AddressBox, SEditableTextBox).Font(FCoreStyle::GetDefaultFontStyle("Regular", 18)).Padding(10.f)
			.HintText(FText::FromString(TEXT("192.168.1.20"))));
		Add(MakeButton(TEXT("Join"), FOnClicked::CreateSP(this, &SUplinkMenu::Join)));
		Add(MakeButton(TEXT("Quit"), FOnClicked::CreateLambda([this]()
		{
			UKismetSystemLibrary::QuitGame(Owner.Get(), Owner.Get(), EQuitPreference::Quit, false);
			return FReply::Handled();
		})));
	}
	Add(SAssignNew(MessageText, STextBlock).Text(Args._Message).AutoWrapText(true)
		.ColorAndOpacity(FLinearColor(1.f, 0.4f, 0.3f)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 13)));

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.01f, 0.012f, 0.015f, Args._InMatch ? 0.6f : 1.f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SAssignNew(Pages, SWidgetSwitcher)
			+ SWidgetSwitcher::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(360.f)[Items]
			]
			+ SWidgetSwitcher::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(840.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(SUplinkLoadout).Owner(Args._Owner)]
					+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 12.f)
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("Click a part to change it. During a round, changes apply from your next spawn.")))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 6.f)
					[
						MakeButton(TEXT("Back"), FOnClicked::CreateSP(this, &SUplinkMenu::ShowPage, 0))
					]
				]
			]
		]
	];
}

TSharedRef<SWidget> SUplinkMenu::MakeButton(const TCHAR* Label, FOnClicked OnClicked) const
{
	return SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(0.f, 12.f)).OnClicked(OnClicked)
		[
			SNew(STextBlock).Text(FText::FromString(Label)).Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
		];
}

FReply SUplinkMenu::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape && OnResume.IsBound())
	{
		OnResume.Execute();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SUplinkMenu::ShowPage(int32 Page)
{
	Pages->SetActiveWidgetIndex(Page);
	return FReply::Handled();
}

FReply SUplinkMenu::OpenArena(FString Options)
{
	if (Owner.IsValid())
	{
		// A join still waiting for an answer makes the engine load the map as a client, which is a fatal error
		GEngine->CancelPending(Owner->GetWorld());
		UGameplayStatics::OpenLevel(Owner.Get(), FName("/Game/Uplink/Maps/Lvl_Arena"), true, Options);
	}
	return FReply::Handled();
}

bool SUplinkMenu::IsValidAddress(const FString& Address)
{
	for (const TCHAR Char : Address)
	{
		if (!FChar::IsAlnum(Char) && Char != '.' && Char != '-' && Char != ':' && Char != '[' && Char != ']')
		{
			return false;
		}
	}
	return !Address.IsEmpty();
}

FReply SUplinkMenu::Join()
{
	const FString Address = AddressBox->GetText().ToString().TrimStartAndEnd();
	if (!IsValidAddress(Address))
	{
		MessageText->SetText(FText::FromString(TEXT("Enter an IP address such as 192.168.1.20")));
	}
	else if (Owner.IsValid())
	{
		MessageText->SetText(FText::FromString(FString::Printf(TEXT("Connecting to %s..."), *Address)));
		Owner->ClientTravel(Address, TRAVEL_Absolute);
	}
	return FReply::Handled();
}

FReply SUplinkMenu::Leave()
{
	if (Owner.IsValid())
	{
		Owner->GetGameInstance()->ReturnToMainMenu();
	}
	return FReply::Handled();
}
