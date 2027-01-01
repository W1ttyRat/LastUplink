// Main menu level classes, and the game instance that remembers why a connection failed.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "UplinkMenu.generated.h"

UCLASS()
class LASTUPLINK_API UUplinkGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	/** Shown once by the main menu */
	FText LastError;

	virtual void Init() override;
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
