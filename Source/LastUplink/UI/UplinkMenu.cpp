// Main menu level classes, hosting, joining and Steam invites.

#include "UplinkMenu.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Interfaces/OnlineExternalUIInterface.h"
#include "Kismet/GameplayStatics.h"
#include "LastUplink.h"
#include "Misc/ConfigCacheIni.h"
#include "Online/OnlineSessionNames.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "SUplinkMenu.h"
#include "Scalability.h"
#include "UObject/ConstructorHelpers.h"
#include "UplinkSettings.h"

static const TCHAR* const IpDriver = TEXT("/Script/OnlineSubsystemUtils.IpNetDriver");
static const TCHAR* const SteamDriver = TEXT("/Script/SteamSockets.SteamSocketsNetDriver");

UUplinkGameInstance::UUplinkGameInstance()
{
	for (const TCHAR* Name : Maps)
	{
		const ConstructorHelpers::FObjectFinder<UTexture2D> Picture(*FString::Printf(TEXT("/Game/Uplink/UI/T_Menu%s.T_Menu%s"), Name, Name));
		MapPictures.Add(Picture.Object);
	}
}

void UUplinkGameInstance::Init()
{
	Super::Init();

	// The engine deletes a settings file without its version number at startup, and the loadout and mouse settings are in the same file
	int32 Version;
	if (!GConfig->GetInt(TEXT("/Script/Engine.GameUserSettings"), TEXT("Version"), Version, GGameUserSettingsIni))
	{
		GEngine->GetGameUserSettings()->ValidateSettings();
		GEngine->GetGameUserSettings()->SaveSettings();
	}

	// The engine starts everyone on Epic, which runs at 12 frames a second in the forest on integrated graphics, and its benchmark does not notice.
	// So start once on Medium with simple lighting. Players can raise it in the settings.
	UUplinkSettings& Settings = UUplinkSettings::Get();
	if (!Settings.bQualitySet)
	{
		Settings.bQualitySet = true;
		Settings.SaveConfig();
		// Set directly, because UGameUserSettings does not apply quality this early
		Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
		if (Levels.ShadowQuality == 3 && Levels.GlobalIlluminationQuality == 3)
		{
			Levels.SetFromSingleQualityLevel(1);
			Levels.SetGlobalIlluminationQuality(0);
			Scalability::SetQualityLevels(Levels);
			GEngine->GetGameUserSettings()->LoadSettings();
			GEngine->GetGameUserSettings()->SaveSettings();
		}
	}

	GEngine->OnNetworkFailure().AddWeakLambda(this, [this](UWorld* World, UNetDriver*, ENetworkFailure::Type, const FString& Error)
	{
		// A refused join has no world yet
		if (!World || (World == GetWorld() && World->GetNetMode() != NM_ListenServer))
		{
			LastError = FText::FromString(Error.IsEmpty() ? TEXT("The connection was lost") : Error);
		}
	});
	GEngine->OnTravelFailure().AddWeakLambda(this, [this](UWorld* World, ETravelFailure::Type, const FString& Error)
	{
		if (World == GetWorld())
		{
			LastError = FText::FromString(Error);
		}
	});

	if (const IOnlineSessionPtr Sessions = GetSteamSessions())
	{
		Sessions->AddOnCreateSessionCompleteDelegate_Handle(FOnCreateSessionCompleteDelegate::CreateUObject(this, &UUplinkGameInstance::OnLobbyCreated));
		Sessions->AddOnSessionUserInviteAcceptedDelegate_Handle(FOnSessionUserInviteAcceptedDelegate::CreateUObject(this, &UUplinkGameInstance::OnInviteAccepted));
		Sessions->AddOnJoinSessionCompleteDelegate_Handle(FOnJoinSessionCompleteDelegate::CreateUObject(this, &UUplinkGameInstance::OnLobbyJoined));
	}
}

IOnlineSessionPtr UUplinkGameInstance::GetSteamSessions()
{
	// Created at startup, and only when Steam is running. Get() alone would retry a failed start on every call
	return IOnlineSubsystem::DoesInstanceExist(STEAM_SUBSYSTEM) ? IOnlineSubsystem::Get(STEAM_SUBSYSTEM)->GetSessionInterface() : nullptr;
}

void UUplinkGameInstance::SetNetDriver(const TCHAR* ClassName)
{
	// Joining always uses this definition, so it has to match the kind of address
	for (FNetDriverDefinition& Definition : GEngine->NetDriverDefinitions)
	{
		if (Definition.DefName == NAME_GameNetDriver)
		{
			Definition.DriverClassName = ClassName;
		}
	}
}

void UUplinkGameInstance::ShowMessage(const TCHAR* Message)
{
	UE_LOG(LogLastUplink, Log, TEXT("%s"), Message);
	OnMessage.ExecuteIfBound(FText::FromString(Message));
}

void UUplinkGameInstance::LoadArena(const FString& Options)
{
	// A join still waiting for an answer makes the engine load the map as a client, which is a fatal error
	GEngine->CancelPending(GetWorld());
	const TCHAR* Name = UGameplayStatics::GetIntOption(TEXT("?") + Options, TEXT("Hunt"), 0) ? HuntMap : Maps[Map];
	UGameplayStatics::OpenLevel(this, FName(FString(TEXT("/Game/Uplink/Maps/Lvl_")) + Name), true, Options);
}

void UUplinkGameInstance::OpenArena(const FString& Options)
{
	LeaveLobby();
	SetNetDriver(IpDriver);
	LoadArena(Options);
}

void UUplinkGameInstance::JoinAddress(const FString& Address)
{
	LeaveLobby();
	SetNetDriver(IpDriver);
	if (APlayerController* Player = GetFirstLocalPlayerController())
	{
		Player->ClientTravel(Address, TRAVEL_Absolute);
	}
}

bool UUplinkGameInstance::IsSteamRunning()
{
	return GetSteamSessions().IsValid();
}

bool UUplinkGameInstance::IsInSteamLobby() const
{
	const IOnlineSessionPtr Sessions = GetSteamSessions();
	return Sessions && Sessions->GetNamedSession(NAME_GameSession);
}

void UUplinkGameInstance::AfterLeavingLobby(TFunction<void()> Next)
{
	if (!IsInSteamLobby())
	{
		Next();
	}
	else if (!GetSteamSessions()->DestroySession(NAME_GameSession, FOnDestroySessionCompleteDelegate::CreateWeakLambda(this, [Next](FName, bool) { Next(); })))
	{
		ShowMessage(TEXT("Still leaving the last match, try again"));
	}
}

void UUplinkGameInstance::LeaveLobby()
{
	if (IsInSteamLobby())
	{
		GetSteamSessions()->DestroySession(NAME_GameSession);
	}
}

void UUplinkGameInstance::HostOnSteam(int32 TeamSize, bool bHunt)
{
	AfterLeavingLobby([this, TeamSize, bHunt]()
	{
		HostTeamSize = TeamSize;
		bHostHunt = bHunt;
		FOnlineSessionSettings Settings;
		Settings.NumPublicConnections = TeamSize * 2;
		Settings.bShouldAdvertise = true;
		Settings.bAllowInvites = true;
		Settings.bAllowJoinInProgress = true;
		// Friends only, or strangers could find the lobby
		Settings.bAllowJoinViaPresence = true;
		Settings.bAllowJoinViaPresenceFriendsOnly = true;
		// Steam needs these two to match
		Settings.bUsesPresence = true;
		Settings.bUseLobbiesIfAvailable = true;
		GetSteamSessions()->CreateSession(0, NAME_GameSession, Settings);
	});
}

void UUplinkGameInstance::OnLobbyCreated(FName, bool bSuccess)
{
	if (!bSuccess)
	{
		ShowMessage(TEXT("Steam could not create the match"));
	}
	// The player may have started something else meanwhile
	else if (IsInSteamLobby())
	{
		SetNetDriver(SteamDriver);
		LoadArena(FString::Printf(TEXT("listen?TeamSize=%d?Hunt=%d"), HostTeamSize, bHostHunt ? 1 : 0));
	}
}

void UUplinkGameInstance::InviteFriends()
{
	const IOnlineExternalUIPtr SteamUI = IsInSteamLobby() ? IOnlineSubsystem::Get(STEAM_SUBSYSTEM)->GetExternalUIInterface() : nullptr;
	if (!SteamUI || !SteamUI->ShowInviteUI(0, NAME_GameSession))
	{
		ShowMessage(TEXT("Steam could not open the invite window"));
	}
}

void UUplinkGameInstance::OnInviteAccepted(bool bSuccess, int32, FUniqueNetIdPtr, const FOnlineSessionSearchResult& Lobby)
{
	if (!bSuccess || !Lobby.IsValid())
	{
		ShowMessage(TEXT("That match is no longer available"));
		return;
	}
	const FNamedOnlineSession* Current = GetSteamSessions()->GetNamedSession(NAME_GameSession);
	if (Current && Current->GetSessionIdStr() == Lobby.GetSessionIdStr())
	{
		return;
	}
	AfterLeavingLobby([Lobby]() { GetSteamSessions()->JoinSession(0, NAME_GameSession, Lobby); });
}

void UUplinkGameInstance::OnLobbyJoined(FName, EOnJoinSessionCompleteResult::Type Result)
{
	FString Address;
	APlayerController* Player = GetFirstLocalPlayerController();
	if (Result != EOnJoinSessionCompleteResult::Success || !Player || !GetSteamSessions()->GetResolvedConnectString(NAME_GameSession, Address))
	{
		LeaveLobby();
		ShowMessage(TEXT("Could not join the match"));
		return;
	}
	ShowMessage(TEXT("Joining your friend..."));
	SetNetDriver(SteamDriver);
	Player->ClientTravel(Address, TRAVEL_Absolute);
}

void AUplinkMenuController::BeginPlay()
{
	Super::BeginPlay();
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	UUplinkGameInstance* Instance = GetGameInstance<UUplinkGameInstance>();
	if (!Viewport || !IsLocalController())
	{
		return;
	}
	Menu = SNew(SUplinkMenu).Owner(this).Message(Instance ? Instance->LastError : FText::GetEmpty());
	if (Instance)
	{
		Instance->LastError = FText::GetEmpty();
		// Every way out of a match ends up here
		Instance->LeaveLobby();
	}
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 10);
	SetShowMouseCursor(true);
	SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Menu));
	UUplinkSettings::Get().ApplyVolume(GetWorld());
}

void AUplinkMenuController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport(); Viewport && Menu)
	{
		Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
	}
	Menu.Reset();
	Super::EndPlay(Reason);
}

AUplinkMenuGameMode::AUplinkMenuGameMode()
{
	PlayerControllerClass = AUplinkMenuController::StaticClass();
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;
}
