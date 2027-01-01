// Main menu level classes.

#include "UplinkMenu.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "SUplinkMenu.h"

void UUplinkGameInstance::Init()
{
	Super::Init();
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
	}
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 10);
	SetShowMouseCursor(true);
	SetInputMode(FInputModeUIOnly());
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
