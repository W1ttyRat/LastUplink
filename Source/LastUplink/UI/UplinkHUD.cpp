// Match HUD drawn on the canvas.

#include "UplinkHUD.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "CanvasItem.h"
#include "Camera/PlayerCameraManager.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "EngineUtils.h"
#include "SocketSubsystem.h"
#include "IPAddress.h"
#include "UplinkCharacter.h"
#include "UplinkGameState.h"
#include "UplinkMenu.h"
#include "UplinkPlayerController.h"
#include "UplinkPlayerState.h"
#include "UplinkRules.h"
#include "UplinkWeaponData.h"

namespace
{
	const FLinearColor Text(0.92f, 0.94f, 0.95f);
	const FLinearColor Dim(0.55f, 0.6f, 0.63f);
	const FLinearColor Good(0.35f, 0.75f, 1.f);
	const FLinearColor Bad(1.f, 0.4f, 0.3f);
	const FLinearColor Panel(0.f, 0.f, 0.f, 0.45f);
	const TCHAR* GearNames[] = { TEXT("PISTOL"), TEXT("RIFLE"), TEXT("RIFLE + ARMOUR") };
}

void AUplinkHUD::Centred(const FString& String, float X, float Y, float Size, const FLinearColor& Colour, float Align)
{
	// Drawn at its final size and on whole pixels. Scaling a fixed-size font makes it blurry.
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(Size * Unit * 0.62f));
	const float Width = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(String, Font).X;
	const FVector2D Position(FMath::RoundToFloat(Canvas->SizeX * 0.5f + X * Unit - Width * Align), FMath::RoundToFloat(Y * Unit));
	FCanvasTextItem Item(Position, FText::FromString(String), Font, Colour);
	Item.Font = GEngine->GetLargeFont(); // not drawn with, but without one the item counts as empty
	Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.8f));
	Canvas->DrawItem(Item);
}

void AUplinkHUD::DrawHUD()
{
	Super::DrawHUD();

	const AUplinkGameState* GS = GetWorld()->GetGameState<AUplinkGameState>();
	const AUplinkPlayerState* PS = PlayerOwner ? PlayerOwner->GetPlayerState<AUplinkPlayerState>() : nullptr;
	if (!Canvas || !GS || !PS)
	{
		return;
	}
	Unit = Canvas->SizeY / 1080.f;
	DrawMatch(*GS, PS->Team);
	DrawTeammates(PS->Team);
	DrawKillFeed(*GS, PS->Team);

	// Our own character, or the teammate we are watching
	if (const AUplinkCharacter* Viewed = Cast<AUplinkCharacter>(PlayerOwner->GetViewTarget()); Viewed && Viewed->IsAlive())
	{
		DrawPlayer(*Viewed);
		DrawCrosshair(*Viewed);
		if (Viewed != PlayerOwner->GetPawn())
		{
			Centred(TEXT("WATCHING TEAMMATE"), 0.f, 900.f, 24.f, Dim);
		}
		else if (const AUplinkPlayerController* Player = Cast<AUplinkPlayerController>(PlayerOwner))
		{
			DrawDamage(*Player);
		}
	}
}

void AUplinkHUD::DrawMatch(const AUplinkGameState& GS, int32 MyTeam)
{
	const int32 Enemy = 1 - MyTeam;
	const bool bWon = GS.LastWinner == MyTeam;

	if (GS.bPractice)
	{
		Centred(TEXT("PRACTICE"), 0.f, 40.f, 34.f, Text);
		Centred(TEXT("Q switches gun, Esc opens the menu"), 0.f, 84.f, 24.f, Dim);
		return;
	}
	if (GS.Phase == EUplinkPhase::Waiting)
	{
		Centred(FString::Printf(TEXT("WARM-UP  %d / %d PLAYERS"), GS.PlayerArray.Num(), GS.TeamSize * 2), 0.f, 40.f, 34.f, Text);
		const UUplinkGameInstance* Instance = GetGameInstance<UUplinkGameInstance>();
		if (Instance && Instance->IsInSteamLobby())
		{
			Centred(TEXT("Press Esc and choose Invite friends"), 0.f, 84.f, 24.f, Dim);
		}
		else if (GetWorld()->GetNetMode() == NM_ListenServer)
		{
			if (HostAddress.IsEmpty())
			{
				bool bCanBindAll;
				HostAddress = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->GetLocalHostAddr(*GLog, bCanBindAll)->ToString(false);
			}
			Centred(FString::Printf(TEXT("Others on your network join with %s"), *HostAddress), 0.f, 84.f, 24.f, Dim);
		}
		return;
	}

	DrawRect(Panel, Canvas->SizeX * 0.5f - 170.f * Unit, 20.f * Unit, 340.f * Unit, 64.f * Unit);
	Centred(FString::FromInt(GS.Scores[MyTeam]), -125.f, 30.f, 44.f, Good);
	Centred(FString::FromInt(GS.Scores[Enemy]), 125.f, 30.f, 44.f, Bad);
	const int32 Seconds = FMath::CeilToInt(GS.GetSecondsLeft());
	Centred(FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60), 0.f, 34.f, 36.f, Text);

	switch (GS.Phase)
	{
	case EUplinkPhase::Freeze:
		Centred(FString::Printf(TEXT("ROUND %d"), GS.Round), 0.f, 250.f, 64.f, Text);
		Centred(FString::Printf(TEXT("YOUR GEAR: %s"), GearNames[GS.Gear[MyTeam]]), 0.f, 330.f, 28.f, Good);
		Centred(FString::Printf(TEXT("ENEMY GEAR: %s"), GearNames[GS.Gear[Enemy]]), 0.f, 368.f, 28.f, Bad);
		break;

	case EUplinkPhase::RoundEnd:
		if (GS.LastWinner == UplinkRules::Draw)
		{
			Centred(TEXT("DRAW"), 0.f, 250.f, 64.f, Text);
		}
		else
		{
			Centred(bWon ? TEXT("ROUND WON") : TEXT("ROUND LOST"), 0.f, 250.f, 64.f, bWon ? Good : Bad);
			Centred(FString::Printf(TEXT("NEXT GEAR: %s"), GearNames[GS.Gear[MyTeam]]), 0.f, 330.f, 28.f, Text);
		}
		break;

	case EUplinkPhase::MatchEnd:
		Centred(bWon ? TEXT("VICTORY") : TEXT("DEFEAT"), 0.f, 250.f, 84.f, bWon ? Good : Bad);
		Centred(TEXT("A new match starts soon"), 0.f, 350.f, 26.f, Dim);
		break;

	default:
		break;
	}
}

void AUplinkHUD::DrawTeammates(int32 MyTeam)
{
	// Both teams share one placeholder body, so mark friends
	for (TActorIterator<AUplinkCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsAlive() || It->GetTeam() != MyTeam || *It == PlayerOwner->GetViewTarget() || *It == PlayerOwner->GetPawn())
		{
			continue;
		}
		const FVector Screen = Project(It->GetActorLocation() + FVector(0.f, 0.f, It->GetSimpleCollisionHalfHeight() + 15.f));
		if (Screen.Z > 0.f)
		{
			Centred(TEXT("ALLY"), (Screen.X - Canvas->SizeX * 0.5f) / Unit, Screen.Y / Unit - 22.f, 20.f, Good);
		}
	}
}

void AUplinkHUD::DrawKillFeed(const AUplinkGameState& GS, int32 MyTeam)
{
	float Y = 30.f;
	for (const AUplinkGameState::FKillLine& Line : GS.KillFeed)
	{
		if (GetWorld()->GetTimeSeconds() - Line.Time < 5.0)
		{
			Centred(Line.Text, Canvas->SizeX * 0.5f / Unit - 30.f, Y, 24.f, Line.VictimTeam == MyTeam ? Bad : Good, 1.f);
			Y += 34.f;
		}
	}
}

void AUplinkHUD::DrawDamage(const AUplinkPlayerController& Player)
{
	FVector Eye;
	FRotator View;
	Player.GetPlayerViewPoint(Eye, View);
	const FVector2D Centre(Canvas->SizeX * 0.5f, Canvas->SizeY * 0.5f);
	for (const AUplinkPlayerController::FDamageMark& Mark : Player.DamageMarks)
	{
		const float Fade = 1.f - (GetWorld()->GetTimeSeconds() - Mark.Time) / AUplinkPlayerController::DamageSeconds;
		if (Fade <= 0.f)
		{
			continue;
		}
		// An arc around the crosshair: up is ahead, right is to the right. It gets thinner as it fades.
		const float Middle = (Mark.From - Eye).Rotation().Yaw - View.Yaw;
		FVector2D Last = Centre;
		for (int32 Step = 0; Step <= 8; ++Step)
		{
			const float Angle = FMath::DegreesToRadians(Middle + (Step - 4) * 5.f);
			const FVector2D Point = Centre + FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle)) * 170.f * Unit;
			if (Step > 0)
			{
				DrawLine(Last.X, Last.Y, Point.X, Point.Y, Bad, 8.f * Fade * Unit);
			}
			Last = Point;
		}
	}
}

void AUplinkHUD::DrawPlayer(const AUplinkCharacter& Character)
{
	const float HalfWidth = Canvas->SizeX * 0.5f / Unit;
	const float Left = -HalfWidth + 130.f;
	const float Right = HalfWidth - 130.f;

	Centred(FString::FromInt(FMath::CeilToInt(Character.GetHealth())), Left, 970.f, 56.f, Character.GetHealth() > 30.f ? Text : Bad);
	Centred(Character.GetArmour() > 0.f ? FString::Printf(TEXT("ARMOUR %d"), FMath::CeilToInt(Character.GetArmour())) : TEXT("HEALTH"), Left, 1028.f, 22.f, Dim);

	// Only the player and the host know the ammo count
	if (const UUplinkWeaponData* Weapon = Character.GetWeapon(); Weapon && Character.GetLocalRole() != ROLE_SimulatedProxy)
	{
		Centred(Character.IsReloading() ? TEXT("RELOADING") : FString::Printf(TEXT("%d / %d"), Character.GetAmmo(), Character.GetStats().MagazineSize),
			Right, 970.f, Character.IsReloading() ? 36.f : 56.f, Text);
		Centred(Weapon->DisplayName.ToString().ToUpper(), Right, 1028.f, 22.f, Dim);
	}
}

void AUplinkHUD::DrawCrosshair(const AUplinkCharacter& Character)
{
	const float X = Canvas->SizeX * 0.5f;
	const float Y = Canvas->SizeY * 0.5f;
	if (Character.GetAimAlpha() < 0.5f)
	{
		// The gap is the real spread cone, so what you see is where shots can land
		const float HalfFOV = FMath::DegreesToRadians(PlayerOwner->PlayerCameraManager->GetFOVAngle() * 0.5f);
		const float Cone = FMath::Tan(FMath::DegreesToRadians(Character.GetSpreadDegrees())) / FMath::Tan(HalfFOV) * X;
		const float Gap = FMath::Max(3.f * Unit, Cone), Length = 9.f * Unit, Width = 2.f * Unit;
		DrawRect(Text, X - Gap - Length, Y - Width * 0.5f, Length, Width);
		DrawRect(Text, X + Gap, Y - Width * 0.5f, Length, Width);
		DrawRect(Text, X - Width * 0.5f, Y - Gap - Length, Width, Length);
		DrawRect(Text, X - Width * 0.5f, Y + Gap, Width, Length);
	}
	else if (Character.HasOptic() && Character.GetAimAlpha() > 0.95f)
	{
		// The optic's dot. Aiming puts the optic exactly on the view axis, so the screen centre is inside its window
		const float Size = 6.f * Unit;
		DrawRect(FLinearColor(1.f, 0.05f, 0.03f), X - Size * 0.5f, Y - Size * 0.5f, Size, Size);
	}

	const AUplinkPlayerController* Player = Cast<AUplinkPlayerController>(PlayerOwner);
	if (Player && Player->LastHitTime >= 0.0 && GetWorld()->GetTimeSeconds() - Player->LastHitTime < 0.2)
	{
		const FLinearColor Colour = Player->bLastHitKill || Player->bLastHitHead ? Bad : Text;
		const float In = 10.f * Unit, Out = (Player->bLastHitKill ? 24.f : 18.f) * Unit;
		for (const FVector2D Corner : { FVector2D(1, 1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(-1, -1) })
		{
			DrawLine(X + Corner.X * In, Y + Corner.Y * In, X + Corner.X * Out, Y + Corner.Y * Out, Colour, 2.f * Unit);
		}
	}
}
