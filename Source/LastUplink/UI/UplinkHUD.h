// Match HUD drawn on the canvas: score, clock, health, ammo, crosshair and round result.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "UplinkHUD.generated.h"

UCLASS()
class LASTUPLINK_API AUplinkHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	float Unit = 1.f;	// one pixel at 1080p
	FString HostAddress;

	/** Draws text centred on X, with Y as its top, both in 1080p pixels from the screen centre line and top. Align 1 ends the text at X instead. */
	void Centred(const FString& Text, float X, float Y, float Size, const FLinearColor& Colour, float Align = 0.5f);
	/** A bar filled from the left. X and Y are its top left corner in 1080p pixels from the screen's top left. */
	void Bar(float X, float Y, float Width, float Height, float Fraction, const FLinearColor& Colour);
	void DrawMatch(const class AUplinkGameState& GS, int32 MyTeam);
	void DrawPlayer(const class AUplinkCharacter& Character);
	void DrawTeammates(int32 MyTeam);
	void DrawHuntScan(const AUplinkGameState& GS, int32 MyTeam);
	void DrawKillFeed(const class AUplinkGameState& GS, int32 MyTeam);
	void DrawDamage(const class AUplinkPlayerController& Player);
	void DrawDeal(const class AUplinkPlayerState& Player);
	void DrawScope();
	void DrawCrosshair(const class AUplinkCharacter& Character);
};
