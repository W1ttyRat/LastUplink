// The menu: host or join from the main menu, resume or leave during a match.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SCompoundWidget.h"

class APlayerController;
class SEditableTextBox;
class STextBlock;
class SWidgetSwitcher;
class UUplinkGameInstance;

class SUplinkMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SUplinkMenu) : _InMatch(false) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Owner)
		SLATE_ARGUMENT(bool, InMatch)
		SLATE_ARGUMENT(FText, Message)
		SLATE_EVENT(FSimpleDelegate, OnResume)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);

	/** Host names, IPv4 and IPv6 with an optional port. Keeps travel options out of the address. */
	static bool IsValidAddress(const FString& Address);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	/** Passes focus on to the page, so the arrow keys work */
	virtual FReply OnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event) override;
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	TWeakObjectPtr<APlayerController> Owner;
	FSimpleDelegate OnResume;
	TSharedPtr<SEditableTextBox> AddressBox;
	TSharedPtr<STextBlock> MessageText;
	TSharedPtr<SWidgetSwitcher> Pages;
	/** The widget that gets focus when a page opens, in page order */
	TArray<TSharedPtr<SWidget>> PageFocus;
	/** In the order of UUplinkGameInstance::Maps */
	TArray<FSlateBrush> MapPictures;
	bool bLeaving = false;

	TSharedRef<SWidget> MakeButton(const TCHAR* Label, FOnClicked OnClicked) const;
	TSharedRef<SWidget> MakePanel(const TSharedRef<SWidget>& Content) const;
	TSharedRef<SWidget> MakeMainPage(bool bInMatch);
	TSharedRef<SWidget> MakePlayPage();
	TSharedRef<SWidget> MakeControlsPage() const;
	/** Adds a page with a title and a Back button */
	void AddPage(const TCHAR* Title, float Width, const TSharedRef<SWidget>& Content);
	UUplinkGameInstance* GetInstance() const;
	FReply OpenArena(FString Options);
	FReply HostOnSteam(int32 TeamSize);
	/** A ghillie hunt, always on its own map */
	FReply HostHunt(bool bSteam);
	FReply InviteFriends();
	FReply Join();
	FReply ShowPage(int32 Page);
	FReply Leave();
};
