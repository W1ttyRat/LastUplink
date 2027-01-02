// The menu, written in Slate so it needs no widget assets.

#include "SUplinkMenu.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"
#include "SUplinkLoadout.h"
#include "SUplinkSettings.h"
#include "UplinkMenu.h"
#include "UplinkStyle.h"
#include "Widgets/Colors/SComplexGradient.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

// The order the pages are added in
enum EMenuPage { MainPage, LoadoutPage, SettingsPage, ControlsPage, PlayPage };

void SUplinkMenu::Construct(const FArguments& Args)
{
	Owner = Args._Owner;
	OnResume = Args._OnResume;

	if (GetInstance())
	{
		for (UTexture2D* Picture : GetInstance()->MapPictures)
		{
			FSlateBrush& Brush = MapPictures.AddDefaulted_GetRef();
			Brush.SetResourceObject(Picture);
			Brush.ImageSize = FVector2f(2048.f, 1024.f);
		}
	}

	const FLinearColor Shade(0.004f, 0.006f, 0.008f);
	ChildSlot
	[
		SNew(SOverlay)
		// The chosen map, or the match itself
		+ SOverlay::Slot()
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFill).Visibility(Args._InMatch ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
			[
				SNew(SImage).Image_Lambda([this]() { return GetInstance() && MapPictures.IsValidIndex(GetInstance()->Map) ? &MapPictures[GetInstance()->Map] : nullptr; })
			]
		]
		// Darker behind the buttons
		+ SOverlay::Slot()
		[
			SNew(SComplexGradient).GradientColors(TArray<FLinearColor>{ Shade.CopyWithNewOpacity(0.95f), Shade.CopyWithNewOpacity(0.7f), Shade.CopyWithNewOpacity(Args._InMatch ? 0.5f : 0.1f) })
		]
		// The other pages have more to read
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).Visibility(EVisibility::HitTestInvisible)
			.ColorAndOpacity_Lambda([this, Shade]()
			{
				const int32 Page = Pages->GetActiveWidgetIndex();
				return FSlateColor(Shade.CopyWithNewOpacity(Page == MainPage || Page == PlayPage ? 0.f : 0.8f));
			})
		]
		+ SOverlay::Slot().Padding(120.f, 70.f, 120.f, 50.f)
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
	AddPage(TEXT("Loadout"), 1680.f,
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SUplinkLoadout).Owner(Args._Owner)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("Click a part of the gun to change it, drag to turn the gun. Saved automatically. During a round, changes apply from your next spawn.")))
			.Font(UplinkStyle::Regular(13)).ColorAndOpacity(UplinkStyle::Dim)
		]);
	AddPage(TEXT("Settings"), 1160.f, MakePanel(SNew(SUplinkSettings).Owner(Args._Owner)));
	AddPage(TEXT("Controls"), 620.f, MakePanel(MakeControlsPage()));
	if (!Args._InMatch)
	{
		AddPage(TEXT("Play"), 780.f, MakePanel(MakePlayPage()));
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

	Items->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
	[
		SNew(STextBlock).Text(FText::FromString(TEXT("LAST UPLINK"))).Font(UplinkStyle::Bold(60)).ColorAndOpacity(UplinkStyle::Text)
	];
	Items->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 0.f, 0.f, 32.f)
	[
		SNew(SBox).WidthOverride(96.f).HeightOverride(4.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(UplinkStyle::Good)]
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
	return SNew(SBox).WidthOverride(560.f).HAlign(HAlign_Fill).VAlign(VAlign_Center)[Items];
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
		Items->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[MakeButton(TEXT("Ghillie hunt, 1v1 in an open field"), FOnClicked::CreateSP(this, &SUplinkMenu::HostHunt, bSteam))];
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
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
				[
					SNew(SBox).HeightOverride(110.f)
					[
						SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(MapPictures.IsValidIndex(Index) ? &MapPictures[Index] : nullptr)]
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(FText::FromString(UUplinkGameInstance::Maps[Index])).Font(UplinkStyle::Bold(18))
				]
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
		Rows->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(Action)).Font(UplinkStyle::Regular(16)).ColorAndOpacity(UplinkStyle::Dim)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBorder).BorderImage(&UplinkStyle::Button().Normal).Padding(FMargin(12.f, 4.f))
				[
					SNew(STextBlock).Text(FText::FromString(Key)).Font(UplinkStyle::Bold(14)).ColorAndOpacity(UplinkStyle::Text)
				]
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
	const TSharedRef<SButton> Button = SNew(SButton).ButtonStyle(&UplinkStyle::Button()).HAlign(HAlign_Fill).ContentPadding(0.f).OnClicked(OnClicked);
	Button->SetContent(
		SNew(SHorizontalBox)
		// Marks the button under the mouse or with keyboard focus
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(4.f)
			[
				SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity_Lambda([Weak = Button.ToWeakPtr()]()
				{
					const TSharedPtr<SButton> Pinned = Weak.Pin();
					return FSlateColor(Pinned && (Pinned->IsHovered() || Pinned->HasKeyboardFocus()) ? UplinkStyle::Good : FLinearColor::Transparent);
				})
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(16.f, 11.f)
		[
			SNew(STextBlock).Text(FText::FromString(Label)).Font(UplinkStyle::Bold(18))
		]);
	return Button;
}

TSharedRef<SWidget> SUplinkMenu::MakePanel(const TSharedRef<SWidget>& Content) const
{
	return SNew(SBorder).BorderImage(UplinkStyle::PanelBrush()).Padding(FMargin(24.f, 16.f, 24.f, 20.f))[Content];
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
