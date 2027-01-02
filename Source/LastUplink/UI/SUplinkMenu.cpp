// The menu, written in Slate so it needs no widget assets.

#include "SUplinkMenu.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"
#include "SUplinkLoadout.h"
#include "SUplinkSettings.h"
#include "UplinkMenu.h"
#include "UplinkStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

// The order the pages are added in
enum EMenuPage { MainPage, LoadoutPage, SettingsPage, ControlsPage, PlayPage };

void SUplinkMenu::Construct(const FArguments& Args)
{
	Owner = Args._Owner;
	OnResume = Args._OnResume;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.01f, 0.012f, 0.015f, Args._InMatch ? 0.88f : 1.f))
		.Padding(FMargin(120.f, 70.f, 120.f, 50.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Left).VAlign(VAlign_Center)
			[
				SAssignNew(Pages, SWidgetSwitcher)
			]
			// Outside the pages, so a message is never hidden
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).MinDesiredHeight(28.f)
				[
					SAssignNew(MessageText, STextBlock).Text(Args._Message).AutoWrapText(true)
					.ColorAndOpacity(UplinkStyle::Bad).Font(UplinkStyle::Regular(15))
				]
			]
		]
	];

	Pages->AddSlot()[MakeMainPage(Args._InMatch)];
	AddPage(TEXT("Loadout"), 1640.f,
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SUplinkLoadout).Owner(Args._Owner)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("Click a part of the gun to change it, drag to turn the gun. Saved automatically. During a round, changes apply from your next spawn.")))
			.Font(UplinkStyle::Regular(13)).ColorAndOpacity(UplinkStyle::Dim)
		]);
	AddPage(TEXT("Settings"), 1100.f, SNew(SUplinkSettings).Owner(Args._Owner));
	AddPage(TEXT("Controls"), 560.f, MakeControlsPage());
	if (!Args._InMatch)
	{
		AddPage(TEXT("Play"), 560.f, MakePlayPage());
	}

	if (GetInstance())
	{
		GetInstance()->OnMessage.BindSPLambda(this, [this](const FText& Message) { MessageText->SetText(Message); });
	}
}

TSharedRef<SWidget> SUplinkMenu::MakeMainPage(bool bInMatch)
{
	const TSharedRef<SVerticalBox> Items = SNew(SVerticalBox);
	const auto Add = [&Items](const TSharedRef<SWidget>& Widget) { Items->AddSlot().AutoHeight().Padding(0.f, 4.f)[Widget]; };
	const auto AddPageButton = [this, &Add](const TCHAR* Label, int32 Page) { Add(MakeButton(Label, FOnClicked::CreateSP(this, &SUplinkMenu::ShowPage, Page))); };

	Items->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 28.f)
	[
		SNew(STextBlock).Text(FText::FromString(TEXT("LAST UPLINK"))).Font(UplinkStyle::Bold(48)).ColorAndOpacity(UplinkStyle::Text)
	];

	const TSharedRef<SWidget> First = bInMatch
		? MakeButton(TEXT("Resume"), FOnClicked::CreateLambda([this]() { OnResume.ExecuteIfBound(); return FReply::Handled(); }))
		: MakeButton(TEXT("Play"), FOnClicked::CreateSP(this, &SUplinkMenu::ShowPage, int32(PlayPage)));
	PageFocus.Add(First);
	Add(First);
	if (bInMatch && GetInstance() && GetInstance()->IsInSteamLobby())
	{
		Add(MakeButton(TEXT("Invite friends"), FOnClicked::CreateSP(this, &SUplinkMenu::InviteFriends)));
	}
	AddPageButton(TEXT("Loadout"), LoadoutPage);
	AddPageButton(TEXT("Settings"), SettingsPage);
	AddPageButton(TEXT("Controls"), ControlsPage);
	if (bInMatch)
	{
		Add(MakeButton(TEXT("Leave match"), FOnClicked::CreateSP(this, &SUplinkMenu::Leave)));
	}
	else
	{
		Add(MakeButton(TEXT("Quit"), FOnClicked::CreateLambda([this]()
		{
			UKismetSystemLibrary::QuitGame(Owner.Get(), Owner.Get(), EQuitPreference::Quit, false);
			return FReply::Handled();
		})));
	}
	return SNew(SBox).WidthOverride(400.f).HAlign(HAlign_Fill).VAlign(VAlign_Center)[Items];
}

TSharedRef<SWidget> SUplinkMenu::MakePlayPage()
{
	const TSharedRef<SVerticalBox> Items = SNew(SVerticalBox);
	const auto AddHeading = [&Items](const TCHAR* Label) { Items->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 6.f)[UplinkStyle::MakeHeading(Label)]; };
	const auto AddPair = [&Items](const TSharedRef<SWidget>& Left, const TSharedRef<SWidget>& Right)
	{
		Items->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)[Left]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)[Right]
		];
	};

	const auto AddHunt = [this, &Items](bool bSteam)
	{
		Items->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[MakeButton(TEXT("Ghillie hunt, 1v1 in the forest"), FOnClicked::CreateSP(this, &SUplinkMenu::HostHunt, bSteam))];
	};

	AddHeading(TEXT("Map"));
	const TSharedRef<SHorizontalBox> Maps = SNew(SHorizontalBox);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(UUplinkGameInstance::Maps); ++Index)
	{
		Maps->AddSlot().FillWidth(1.f).Padding(Index ? 8.f : 0.f, 0.f, 0.f, 0.f)
		[
			SNew(SCheckBox).Style(&UplinkStyle::Option())
			.IsChecked_Lambda([this, Index]() { return GetInstance() && GetInstance()->Map == Index ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this, Index](ECheckBoxState)
			{
				if (GetInstance())
				{
					GetInstance()->Map = Index;
				}
			})
			[
				SNew(STextBlock).Text(FText::FromString(UUplinkGameInstance::Maps[Index])).Font(UplinkStyle::Bold(18))
			]
		];
	}
	Items->AddSlot().AutoHeight()[Maps];

	AddHeading(TEXT("Play alone"));
	Items->AddSlot().AutoHeight()[MakeButton(TEXT("Practice"), FOnClicked::CreateSP(this, &SUplinkMenu::OpenArena, FString(TEXT("Practice=1"))))];

	AddHeading(TEXT("Host for Steam friends"));
	if (UUplinkGameInstance::IsSteamRunning())
	{
		AddPair(MakeButton(TEXT("1v1"), FOnClicked::CreateSP(this, &SUplinkMenu::HostOnSteam, 1)),
			MakeButton(TEXT("2v2"), FOnClicked::CreateSP(this, &SUplinkMenu::HostOnSteam, 2)));
		AddHunt(true);
	}
	else
	{
		Items->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("Start Steam, then restart the game to invite friends."))).AutoWrapText(true)
			.Font(UplinkStyle::Regular(14)).ColorAndOpacity(UplinkStyle::Dim)
		];
	}
	AddHeading(TEXT("Host on local network"));
	AddPair(MakeButton(TEXT("1v1"), FOnClicked::CreateSP(this, &SUplinkMenu::OpenArena, FString(TEXT("listen?TeamSize=1")))),
		MakeButton(TEXT("2v2"), FOnClicked::CreateSP(this, &SUplinkMenu::OpenArena, FString(TEXT("listen?TeamSize=2")))));
	AddHunt(false);

	AddHeading(TEXT("Join on local network"));
	AddPair(
		SAssignNew(AddressBox, SEditableTextBox).Font(UplinkStyle::Regular(18)).Padding(10.f)
			.HintText(FText::FromString(TEXT("Host's IP address")))
			.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type)
			{
				if (Type == ETextCommit::OnEnter)
				{
					Join();
				}
			}),
		MakeButton(TEXT("Join"), FOnClicked::CreateSP(this, &SUplinkMenu::Join)));
	return Items;
}

TSharedRef<SWidget> SUplinkMenu::MakeControlsPage() const
{
	// Same keys as IMC_Default, IMC_Uplink and AUplinkPlayerController
	const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	for (const auto& [Action, Key] : std::initializer_list<TPair<const TCHAR*, const TCHAR*>>{
		{ TEXT("Move"), TEXT("W A S D") },
		{ TEXT("Jump"), TEXT("Space") },
		{ TEXT("Sprint"), TEXT("Left Shift") },
		{ TEXT("Crouch"), TEXT("Left Ctrl or C") },
		{ TEXT("Lie down"), TEXT("Z") },
		{ TEXT("Shoot"), TEXT("Left mouse") },
		{ TEXT("Steady aim"), TEXT("Hold right mouse") },
		{ TEXT("Look down sights"), TEXT("Tap right mouse") },
		{ TEXT("Reload"), TEXT("R") },
		{ TEXT("Switch gun"), TEXT("Q") },
		{ TEXT("Gamble dealt gun"), TEXT("G") },
		{ TEXT("Menu"), TEXT("Esc or M") } })
	{
		Rows->AddSlot().AutoHeight().Padding(0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(STextBlock).Text(FText::FromString(Action)).Font(UplinkStyle::Regular(16)).ColorAndOpacity(UplinkStyle::Dim)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(STextBlock).Text(FText::FromString(Key)).Font(UplinkStyle::Bold(16)).ColorAndOpacity(UplinkStyle::Text)
			]
		];
	}
	return Rows;
}

void SUplinkMenu::AddPage(const TCHAR* Title, float Width, const TSharedRef<SWidget>& Content)
{
	const TSharedRef<SWidget> Back = MakeButton(TEXT("Back"), FOnClicked::CreateSP(this, &SUplinkMenu::ShowPage, int32(MainPage)));
	PageFocus.Add(Back);
	Pages->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center)
	[
		// Only for screens too small for the page
		SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)
		[
			SNew(SBox).WidthOverride(Width)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
				[
					SNew(STextBlock).Text(FText::FromString(FString(Title).ToUpper())).Font(UplinkStyle::Bold(32)).ColorAndOpacity(UplinkStyle::Text)
				]
				+ SVerticalBox::Slot().AutoHeight()[Content]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 24.f, 0.f, 0.f)
				[
					SNew(SBox).WidthOverride(200.f)[Back]
				]
			]
		]
	];
}

TSharedRef<SWidget> SUplinkMenu::MakeButton(const TCHAR* Label, FOnClicked OnClicked) const
{
	return SNew(SButton).ButtonStyle(&UplinkStyle::Button()).HAlign(HAlign_Left).ContentPadding(FMargin(18.f, 11.f)).OnClicked(OnClicked)
		[
			SNew(STextBlock).Text(FText::FromString(Label)).Font(UplinkStyle::Bold(18))
		];
}

FReply SUplinkMenu::OnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event)
{
	return FReply::Handled().SetUserFocus(PageFocus[Pages->GetActiveWidgetIndex()].ToSharedRef(), Event.GetCause());
}

FReply SUplinkMenu::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape && Pages->GetActiveWidgetIndex() != MainPage)
	{
		return ShowPage(MainPage);
	}
	if ((Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::M) && OnResume.IsBound())
	{
		OnResume.Execute();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SUplinkMenu::ShowPage(int32 Page)
{
	Pages->SetActiveWidgetIndex(Page);
	MessageText->SetText(FText::GetEmpty());
	bLeaving = false;
	return FReply::Handled().SetUserFocus(PageFocus[Page].ToSharedRef());
}

UUplinkGameInstance* SUplinkMenu::GetInstance() const
{
	return Owner.IsValid() ? Owner->GetGameInstance<UUplinkGameInstance>() : nullptr;
}

FReply SUplinkMenu::OpenArena(FString Options)
{
	if (UUplinkGameInstance* Instance = GetInstance())
	{
		Instance->OpenArena(Options);
	}
	return FReply::Handled();
}

FReply SUplinkMenu::HostOnSteam(int32 TeamSize)
{
	if (UUplinkGameInstance* Instance = GetInstance())
	{
		Instance->HostOnSteam(TeamSize);
	}
	return FReply::Handled();
}

FReply SUplinkMenu::HostHunt(bool bSteam)
{
	if (UUplinkGameInstance* Instance = GetInstance())
	{
		Instance->Map = 0; // the forest, the only map with hunt starts
		if (bSteam)
		{
			Instance->HostOnSteam(1, true);
		}
		else
		{
			Instance->OpenArena(TEXT("listen?TeamSize=1?Hunt=1"));
		}
	}
	return FReply::Handled();
}

FReply SUplinkMenu::InviteFriends()
{
	if (UUplinkGameInstance* Instance = GetInstance())
	{
		Instance->InviteFriends();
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
	else if (UUplinkGameInstance* Instance = GetInstance())
	{
		MessageText->SetText(FText::FromString(FString::Printf(TEXT("Connecting to %s..."), *Address)));
		Instance->JoinAddress(Address);
	}
	return FReply::Handled();
}

FReply SUplinkMenu::Leave()
{
	const UWorld* World = Owner.IsValid() ? Owner->GetWorld() : nullptr;
	if (World && World->GetNetMode() != NM_Standalone && !bLeaving)
	{
		bLeaving = true;
		MessageText->SetText(FText::FromString(World->GetNetMode() == NM_ListenServer
			? TEXT("You are the host, so leaving ends the match for everyone. Click Leave match again to confirm.")
			: TEXT("Click Leave match again to confirm.")));
		return FReply::Handled();
	}
	if (Owner.IsValid())
	{
		Owner->GetGameInstance()->ReturnToMainMenu();
	}
	return FReply::Handled();
}
