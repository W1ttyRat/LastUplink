// Match HUD drawn on the canvas.

#include "UplinkHUD.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "CanvasItem.h"
#include "Camera/PlayerCameraManager.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "EngineUtils.h"
#include "SocketSubsystem.h"
#include "IPAddress.h"
#include "UplinkCharacter.h"
#include "UplinkGameState.h"
#include "UplinkMenu.h"
#include "UplinkPlayerController.h"
#include "UplinkPlayerState.h"
#include "UplinkRules.h"
#include "UplinkStyle.h"
#include "UplinkWeaponData.h"

namespace
{
	using namespace UplinkStyle;
	const FLinearColor Panel(0.f, 0.f, 0.f, 0.45f);
	const TCHAR* GearNames[] = { TEXT("PISTOL"), TEXT("RANDOM GUN"), TEXT("RANDOM GUN + ARMOUR") };

	FString ShortName(const APlayerState* Player)
	{
		const FString Name = Player ? Player->GetPlayerName() : FString();
		return Name.Len() > 16 ? Name.Left(15) + TEXT(".") : Name;
	}
}

void AUplinkHUD::Centred(const FString& String, float X, float Y, float Size, const FLinearColor& Colour, float Align)
{
	// Drawn at its final size and on whole pixels. Scaling a fixed-size font makes it blurry.
	const FSlateFontInfo Font = Bold(FMath::RoundToInt(Size * Unit * 0.62f));
	const float Width = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(String, Font).X;
	const FVector2D Position(FMath::RoundToFloat(Canvas->SizeX * 0.5f + X * Unit - Width * Align), FMath::RoundToFloat(Y * Unit));
	FCanvasTextItem Item(Position, FText::FromString(String), Font, Colour);
	Item.Font = GEngine->GetLargeFont(); // not drawn with, but without one the item counts as empty
	Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.8f));
	Canvas->DrawItem(Item);
}

void AUplinkHUD::Bar(float X, float Y, float Width, float Height, float Fraction, const FLinearColor& Colour)
{
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.15f), X * Unit, Y * Unit, Width * Unit, Height * Unit);
	DrawRect(Colour, X * Unit, Y * Unit, Width * FMath::Clamp(Fraction, 0.f, 1.f) * Unit, Height * Unit);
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
	// Our own character, or the teammate we are watching
	const AUplinkCharacter* Viewed = Cast<AUplinkCharacter>(PlayerOwner->GetViewTarget());
	if (Viewed && Viewed->IsAlive() && Viewed->IsInScope())
	{
		DrawScope(); // under everything else
	}
	DrawMatch(*GS, PS->Team);
	DrawTeammates(PS->Team);
	DrawHuntScan(*GS, PS->Team);
	DrawKillFeed(*GS, PS->Team);

	if (GS->Phase == EUplinkPhase::Freeze)
	{
		DrawDeal(*PS);
	}

	if (Viewed && Viewed->IsAlive())
	{
		DrawPlayer(*Viewed);
		DrawCrosshair(*Viewed);
		if (Viewed != PlayerOwner->GetPawn())
		{
			Centred(FString::Printf(TEXT("WATCHING %s"), *ShortName(Viewed->GetPlayerState())), 0.f, 900.f, 24.f, Text);
		}
		else if (const AUplinkPlayerController* Player = Cast<AUplinkPlayerController>(PlayerOwner))
		{
			DrawDamage(*Player);
		}
	}
	else if (Viewed && GS->Phase == EUplinkPhase::Playing && !GS->bPractice)
	{
		Centred(TEXT("ELIMINATED"), 0.f, 250.f, 64.f, Bad);
	}
}

void AUplinkHUD::DrawMatch(const AUplinkGameState& GS, int32 MyTeam)
{
	const int32 Enemy = 1 - MyTeam;
	const bool bWon = GS.LastWinner == MyTeam;

	if (GS.bPractice || GS.Phase == EUplinkPhase::Waiting)
	{
		DrawRect(Panel, Canvas->SizeX * 0.5f - 300.f * Unit, 28.f * Unit, 600.f * Unit, 92.f * Unit);
	}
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

	DrawRect(Panel, Canvas->SizeX * 0.5f - 170.f * Unit, 20.f * Unit, 340.f * Unit, 78.f * Unit);
	Centred(FString::FromInt(GS.Scores[MyTeam]), -125.f, 30.f, 44.f, Good);
	Centred(FString::FromInt(GS.Scores[Enemy]), 125.f, 30.f, 44.f, Bad);
	const int32 Seconds = FMath::CeilToInt(GS.GetSecondsLeft());
	Centred(FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60), 0.f, 34.f, 36.f,
		GS.Phase == EUplinkPhase::Playing && Seconds <= 10 ? Bad : Text);
	// One pip per round needed to win
	const float Middle = Canvas->SizeX * 0.5f / Unit;
	for (int32 Pip = 0; Pip < GS.GetRoundsToWin(); ++Pip)
	{
		Bar(Middle - 158.f + Pip * 14.f, 84.f, 10.f, 5.f, Pip < GS.Scores[MyTeam], Good);
		Bar(Middle + 148.f - Pip * 14.f, 84.f, 10.f, 5.f, Pip < GS.Scores[Enemy], Bad);
	}

	// Keeps the announcements readable against bright walls
	if (GS.Phase != EUplinkPhase::Playing)
	{
		DrawRect(Panel, Canvas->SizeX * 0.5f - 360.f * Unit, 236.f * Unit, 720.f * Unit, 226.f * Unit);
	}

	switch (GS.Phase)
	{
	case EUplinkPhase::Freeze:
		Centred(FString::Printf(TEXT("ROUND %d"), GS.Round), 0.f, 250.f, 64.f, Text);
		if (GS.bHunt)
		{
			Centred(TEXT("GHILLIE HUNT"), 0.f, 330.f, 28.f, Good);
			Centred(TEXT("Find the other sniper before they find you"), 0.f, 368.f, 28.f, Text);
			Centred(FString::Printf(TEXT("First to %d. In the last minute, scans show you both."), GS.GetRoundsToWin()), 0.f, 420.f, 24.f, Dim);
			break;
		}
		Centred(FString::Printf(TEXT("YOUR GEAR: %s"), GearNames[GS.Gear[MyTeam]]), 0.f, 330.f, 28.f, Good);
		Centred(FString::Printf(TEXT("ENEMY GEAR: %s"), GearNames[GS.Gear[Enemy]]), 0.f, 368.f, 28.f, Bad);
		if (GS.Round <= 1)
		{
			Centred(FString::Printf(TEXT("First to %d rounds wins. Losing a round gives better gear."), UplinkRules::RoundsToWin), 0.f, 420.f, 24.f, Dim);
		}
		break;

	case EUplinkPhase::RoundEnd:
		if (GS.LastWinner == UplinkRules::Draw)
		{
			Centred(TEXT("DRAW"), 0.f, 250.f, 64.f, Text);
		}
		else
		{
			Centred(bWon ? TEXT("ROUND WON") : TEXT("ROUND LOST"), 0.f, 250.f, 64.f, bWon ? Good : Bad);
			if (!GS.bHunt)
			{
				Centred(FString::Printf(TEXT("NEXT GEAR: %s"), GearNames[GS.Gear[MyTeam]]), 0.f, 330.f, 28.f, Text);
			}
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

void AUplinkHUD::DrawDeal(const AUplinkPlayerState& Player)
{
	const AUplinkCharacter* Me = Cast<AUplinkCharacter>(PlayerOwner->GetPawn());
	const UUplinkWeaponData* Gun = Me ? Me->GetMainWeapon() : nullptr;
	if (!Gun || Player.Deal == EUplinkDeal::None)
	{
		return;
	}
	// Below the crosshair
	const FString Name = Gun->DisplayName.ToString().ToUpper();
	DrawRect(Panel, Canvas->SizeX * 0.5f - 360.f * Unit, 650.f * Unit, 720.f * Unit, 104.f * Unit);
	if (Player.Deal == EUplinkDeal::Dealt)
	{
		const int32 Bust = FMath::RoundToInt(UplinkRules::BustChance * 100.f);
		Centred(FString::Printf(TEXT("DEALT: %s      G  GAMBLE"), *Name), 0.f, 660.f, 36.f, Text);
		Centred(FString::Printf(TEXT("%d%%: another gun and +%.0f armour.  %d%%: only the pistol."), 100 - Bust, UplinkRules::GambleArmour, Bust), 0.f, 714.f, 24.f, Dim);
	}
	else
	{
		const bool bWon = Player.Deal == EUplinkDeal::Won;
		Centred(bWon ? TEXT("THE GAMBLE PAID OFF") : TEXT("BUST"), 0.f, 660.f, 36.f, bWon ? Good : Bad);
		Centred(bWon ? FString::Printf(TEXT("%s and +%.0f armour"), *Name, UplinkRules::GambleArmour) : TEXT("Only the pistol this round"), 0.f, 714.f, 24.f, Text);
	}
}

void AUplinkHUD::DrawScope()
{
	const FVector2D Centre(Canvas->SizeX * 0.5, Canvas->SizeY * 0.5);
	const double Radius = Canvas->SizeY * 0.46;
	// A soft inner edge, then black past the corners of the screen
	TArray<FCanvasUVTri> Triangles;
	const auto AddRing = [&](double Inner, double Outer, const FLinearColor& InnerColour)
	{
		constexpr int32 Sides = 96;
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			const double A = UE_DOUBLE_TWO_PI * Side / Sides, B = UE_DOUBLE_TWO_PI * (Side + 1) / Sides;
			const FVector2D DirA(FMath::Cos(A), FMath::Sin(A)), DirB(FMath::Cos(B), FMath::Sin(B));
			FCanvasUVTri Triangle;
			Triangle.V0_Pos = Centre + DirA * Inner;
			Triangle.V1_Pos = Centre + DirB * Inner;
			Triangle.V2_Pos = Centre + DirA * Outer;
			Triangle.V0_Color = Triangle.V1_Color = InnerColour;
			Triangle.V2_Color = FLinearColor::Black;
			Triangles.Add(Triangle);
			Triangle.V0_Pos = Centre + DirB * Outer;
			Triangle.V0_Color = FLinearColor::Black;
			Triangles.Add(Triangle);
		}
	};
	AddRing(Radius * 0.9, Radius, FLinearColor(0.f, 0.f, 0.f, 0.f));
	AddRing(Radius, Canvas->SizeX + Canvas->SizeY, FLinearColor::Black);
	FCanvasTriangleItem Item(Triangles, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);

	// Thick posts that end in thin lines, with a mark every step and a dot in the middle
	const float Thin = FMath::Max(1.f, 1.5f * Unit), Thick = 5.f * Unit;
	for (const FVector2D Direction : { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1) })
	{
		const auto Line = [&](double From, double To, float Width)
		{
			const FVector2D A = Centre + Direction * From, B = Centre + Direction * To;
			DrawLine(A.X, A.Y, B.X, B.Y, FLinearColor::Black, Width);
		};
		Line(14.f * Unit, Radius * 0.55, Thin);
		Line(Radius * 0.55, Radius, Thick);
		const FVector2D Side(-Direction.Y, Direction.X);
		for (int32 Mark = 1; Mark <= 4; ++Mark)
		{
			const FVector2D At = Centre + Direction * Radius * 0.11 * Mark;
			DrawLine(At.X - Side.X * 6.f * Unit, At.Y - Side.Y * 6.f * Unit, At.X + Side.X * 6.f * Unit, At.Y + Side.Y * 6.f * Unit, FLinearColor::Black, Thin);
		}
	}
	const float Dot = FMath::Max(2.f, 4.f * Unit);
	DrawRect(FLinearColor(1.f, 0.05f, 0.03f), Centre.X - Dot * 0.5f, Centre.Y - Dot * 0.5f, Dot, Dot);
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
			Centred(ShortName(It->GetPlayerState()), (Screen.X - Canvas->SizeX * 0.5f) / Unit, Screen.Y / Unit - 22.f, 20.f, Good);
		}
	}
}

void AUplinkHUD::DrawHuntScan(const AUplinkGameState& GS, int32 MyTeam)
{
	const APawn* Me = PlayerOwner->GetPawn();
	if (!GS.bHunt || !Me || GS.Phase != EUplinkPhase::Playing || !UplinkRules::IsHuntScan(GS.GetSecondsLeft()))
	{
		return;
	}
	for (TActorIterator<AUplinkCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsAlive() || It->GetTeam() == MyTeam)
		{
			continue;
		}
		// The text at the top tells players to look around when the mark is behind them
		Centred(FString::Printf(TEXT("SCAN: ENEMY %d M AWAY"), FMath::RoundToInt32(FVector::Dist(Me->GetActorLocation(), It->GetActorLocation()) / 100.f)), 0.f, 130.f, 30.f, Bad);
		const FVector Screen = Project(It->GetActorLocation());
		if (Screen.Z > 0.f)
		{
			Centred(TEXT("[   ]"), (Screen.X - Canvas->SizeX * 0.5f) / Unit, Screen.Y / Unit - 20.f, 36.f, Bad);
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
	const float Top = 956.f;
	DrawRect(Panel, 40.f * Unit, Top * Unit, 320.f * Unit, 90.f * Unit);

	const float Health = Character.GetHealth(), Armour = Character.GetArmour();
	const FLinearColor HealthColour = Health > 30.f ? Text : Bad;
	Centred(FString::FromInt(FMath::CeilToInt(Health)), 100.f - HalfWidth, Top + 16.f, 56.f, HealthColour);
	Bar(160.f, Top + 40.f, 180.f, 12.f, Health / UplinkRules::MaxHealth, HealthColour);
	if (Armour > 0.f)
	{
		Bar(160.f, Top + 26.f, 180.f, 6.f, Armour / UplinkRules::GearArmour, Good);
		Centred(FString::Printf(TEXT("ARMOUR %d"), FMath::CeilToInt(Armour)), 160.f - HalfWidth, Top + 58.f, 20.f, Good, 0.f);
	}
	else
	{
		Centred(TEXT("HEALTH"), 160.f - HalfWidth, Top + 58.f, 20.f, Dim, 0.f);
	}

	// Only the player and the host know the ammo count
	if (const UUplinkWeaponData* Weapon = Character.GetWeapon(); Weapon && Character.GetLocalRole() != ROLE_SimulatedProxy)
	{
		const int32 Ammo = Character.GetAmmo(), Size = Character.GetStats().MagazineSize;
		const bool bLow = Ammo * 4 <= Size;
		const float Right = HalfWidth - 60.f;
		DrawRect(Panel, Canvas->SizeX - 300.f * Unit, Top * Unit, 260.f * Unit, 90.f * Unit);
		if (Character.IsReloading())
		{
			Centred(TEXT("RELOADING"), Right, Top + 18.f, 34.f, Text, 1.f);
		}
		else
		{
			Centred(FString::FromInt(Ammo), Right - 75.f, Top + 6.f, 56.f, bLow ? Bad : Text, 1.f);
			Centred(FString::Printf(TEXT("/ %d"), Size), Right, Top + 24.f, 32.f, Dim, 1.f);
			if (bLow && &Character == PlayerOwner->GetPawn())
			{
				Centred(TEXT("R  RELOAD"), 0.f, 640.f, 24.f, Ammo ? Text : Bad);
			}
		}
		Centred(Weapon->DisplayName.ToString().ToUpper(), Right, Top + 60.f, 20.f, Dim, 1.f);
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
		const float Cone = FMath::Tan(FMath::DegreesToRadians(Character.GetSpreadDegrees() + Character.GetStats().PelletSpread)) / FMath::Tan(HalfFOV) * X;
		const float Gap = FMath::Max(3.f * Unit, Cone), Length = 9.f * Unit, Width = 2.f * Unit;
		// The dark edge keeps it visible against bright walls
		const auto Line = [this, Edge = FMath::Max(1.f, Unit)](float Left, float Top, float W, float H)
		{
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), Left - Edge, Top - Edge, W + Edge * 2.f, H + Edge * 2.f);
			DrawRect(Text, Left, Top, W, H);
		};
		Line(X - Gap - Length, Y - Width * 0.5f, Length, Width);
		Line(X + Gap, Y - Width * 0.5f, Length, Width);
		Line(X - Width * 0.5f, Y - Gap - Length, Width, Length);
		Line(X - Width * 0.5f, Y + Gap, Width, Length);
	}
	else if (Character.HasOptic() && !Character.IsInScope() && Character.GetAimAlpha() > 0.95f)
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
