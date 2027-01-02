// Main menu level classes, and the game instance that hosts, joins and remembers why a connection failed.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "UplinkMenu.generated.h"

UCLASS()
class LASTUPLINK_API UUplinkGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	UUplinkGameInstance();

	/** Shown once by the main menu */
	FText LastError;

	/** Problems that happen while a menu is open */
	TDelegate<void(const FText&)> OnMessage;

	/** Map names as shown in the menu. The level is Lvl_ and the name */
	static constexpr const TCHAR* Maps[] = { TEXT("Forest"), TEXT("Yard"), TEXT("Arena") };
	/** A picture of each of them */
	UPROPERTY() TArray<TObjectPtr<UTexture2D>> MapPictures;
	/** The map to host or practise on */
	int32 Map = 0;
	/** Ghillie hunts have their own map, which is not in the menu's list */
	static constexpr const TCHAR* HuntMap = TEXT("Field");

	virtual void Init() override;

	void OpenArena(const FString& Options);
	void JoinAddress(const FString& Address);

	static bool IsSteamRunning();
	void HostOnSteam(int32 TeamSize, bool bHunt = false);
	bool IsInSteamLobby() const;
	void InviteFriends();
	void LeaveLobby();

private:
	int32 HostTeamSize = 1;
	bool bHostHunt = false;

	static IOnlineSessionPtr GetSteamSessions();
	static void SetNetDriver(const TCHAR* ClassName);
	void ShowMessage(const TCHAR* Message);
	void LoadArena(const FString& Options);
	/** Runs Next once any current lobby is left */
	void AfterLeavingLobby(TFunction<void()> Next);

	void OnLobbyCreated(FName SessionName, bool bSuccess);
	void OnInviteAccepted(bool bSuccess, int32 UserNum, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& Lobby);
	void OnLobbyJoined(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
};

UCLASS()
class LASTUPLINK_API AUplinkMenuController : public APlayerController
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	TSharedPtr<class SWidget> Menu;
};

UCLASS()
class LASTUPLINK_API AUplinkMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AUplinkMenuGameMode();
};
