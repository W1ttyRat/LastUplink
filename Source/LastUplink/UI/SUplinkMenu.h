// The menu: host or join from the main menu, resume or leave during a match.

#pragma once

#include "CoreMinimal.h"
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
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	TWeakObjectPtr<APlayerController> Owner;
	FSimpleDelegate OnResume;
	TSharedPtr<SEditableTextBox> AddressBox;
	TSharedPtr<STextBlock> MessageText;
	TSharedPtr<SWidgetSwitcher> Pages;

	TSharedRef<SWidget> MakeButton(const TCHAR* Label, FOnClicked OnClicked) const;
	UUplinkGameInstance* GetInstance() const;
	FReply OpenArena(FString Options);
	FReply HostOnSteam(int32 TeamSize);
	FReply InviteFriends();
	FReply Join();
	FReply ShowPage(int32 Page);
	FReply Leave();
};
