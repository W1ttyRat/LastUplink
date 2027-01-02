// Automated tests for the match, damage and hit rules. Run with: Automation RunTests LastUplink

#include "Misc/AutomationTest.h"
#include "Engine/SkeletalMesh.h"
#include "NiagaraSystem.h"
#include "SUplinkMenu.h"
#include "SUplinkSettings.h"
#include "UplinkRules.h"
#include "UplinkWeaponData.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace UplinkRules;

constexpr EAutomationTestFlags UplinkTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkRoundTest, "LastUplink.Rules.Round", UplinkTestFlags)
bool FUplinkRoundTest::RunTest(const FString&)
{
	TestEqual("More alive wins over more health", WinnerOnTimeout(1, 200.f, 2, 20.f), 1);
	TestEqual("Health breaks a tie", WinnerOnTimeout(1, 60.f, 1, 40.f), 0);
	TestEqual("Equal health is a draw", WinnerOnTimeout(2, 200.f, 2, 200.f), Draw);

	int32 Winner = 0;
	TestFalse("Both alive, round goes on", IsEliminated(1, 1, Winner));
	TestTrue("Team 0 wiped out", IsEliminated(0, 1, Winner));
	TestEqual("Team 1 wins", Winner, 1);
	TestTrue("Both wiped out", IsEliminated(0, 0, Winner));
	TestEqual("Nobody wins", Winner, Draw);

	TestFalse("No hunt scan early on", IsHuntScan(69.f));
	TestTrue("A scan when the last minute starts", IsHuntScan(59.9f));
	TestFalse("Hidden between scans", IsHuntScan(55.f));
	TestTrue("A last scan", IsHuntScan(9.f));
	TestFalse("No scan when time is up", IsHuntScan(0.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkSettingsStepTest, "LastUplink.Menu.SettingsStep", UplinkTestFlags)
bool FUplinkSettingsStepTest::RunTest(const FString&)
{
	TestEqual("Next", SUplinkSettings::Step(1, 1, 4), 2);
	TestEqual("Past the end", SUplinkSettings::Step(3, 1, 4), 0);
	TestEqual("Before the start", SUplinkSettings::Step(0, -1, 4), 3);
	TestEqual("Next from a custom value", SUplinkSettings::Step(INDEX_NONE, 1, 4), 0);
	TestEqual("Previous from a custom value", SUplinkSettings::Step(INDEX_NONE, -1, 4), 3);
	TestEqual("Next from above the list", SUplinkSettings::Step(4, 1, 4), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkGearTest, "LastUplink.Rules.Gear", UplinkTestFlags)
bool FUplinkGearTest::RunTest(const FString&)
{
	uint8 Gear = NextGear(0, 0, 1);
	TestEqual("First loss", Gear, uint8(1));
	Gear = NextGear(Gear, 0, 1);
	TestEqual("Second loss", Gear, uint8(2));
	TestEqual("Third loss stays at the top", NextGear(Gear, 0, 1), uint8(2));
	TestEqual("A draw changes nothing", NextGear(Gear, 0, Draw), uint8(2));
	TestEqual("A win resets", NextGear(Gear, 0, 0), uint8(0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkDamageTest, "LastUplink.Rules.Damage", UplinkTestFlags)
bool FUplinkDamageTest::RunTest(const FString&)
{
	float Armour = 50.f, Health = 100.f;
	ApplyDamage(30.f, Armour, Health);
	TestEqual("Armour soaks first", Armour, 20.f);
	TestEqual("Health untouched", Health, 100.f);
	ApplyDamage(500.f, Armour, Health);
	TestEqual("Health stops at zero", Health, 0.f);

	FUplinkWeaponStats Stats;
	TestEqual("Full damage up close", ShotDamage(Stats, 100.f, false), Stats.Damage);
	TestEqual("Headshot", ShotDamage(Stats, 100.f, true), Stats.Damage * Stats.HeadMultiplier);
	TestEqual("Damage floor", ShotDamage(Stats, 99999.f, false), Stats.Damage * Stats.MinDamageScale);
	return true;
}

// Checks the real gun assets against the intended time to kill
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkTimeToKillTest, "LastUplink.Weapons.TimeToKill", UplinkTestFlags)
bool FUplinkTimeToKillTest::RunTest(const FString&)
{
	for (const TCHAR* Path : { TEXT("/Game/Uplink/Weapons/DA_Pistol.DA_Pistol"), TEXT("/Game/Uplink/Weapons/DA_Rifle.DA_Rifle"),
		TEXT("/Game/Uplink/Weapons/DA_Smg.DA_Smg"), TEXT("/Game/Uplink/Weapons/DA_Marksman.DA_Marksman") })
	{
		const UUplinkWeaponData* Weapon = LoadObject<UUplinkWeaponData>(nullptr, Path);
		if (!TestNotNull(Path, Weapon))
		{
			continue;
		}
		const FUplinkWeaponStats& Stats = Weapon->Stats;
		int32 SmallestMagazine = Stats.MagazineSize;
		for (const FUplinkWeaponPart& Option : Weapon->Options)
		{
			SmallestMagazine = FMath::Min(SmallestMagazine, Weapon->GetStats({ Option.GetId() }).MagazineSize);
		}
		for (const float Target : { MaxHealth, MaxHealth + GearArmour })
		{
			const int32 Body = FMath::CeilToInt(Target / ShotDamage(Stats, 0.f, false));
			const int32 Head = FMath::CeilToInt(Target / ShotDamage(Stats, 0.f, true));
			const float Seconds = (Body - 1) / Stats.FireRate;
			AddInfo(FString::Printf(TEXT("%s vs %.0f HP: %d body shots in %.2f s, %d headshots"), *Weapon->GetName(), Target, Body, Seconds, Head));
			TestTrue("Body kill takes 0.25 to 0.9 s", Seconds >= 0.25f && Seconds <= 0.9f);
			TestTrue("One magazine is enough", Body <= SmallestMagazine);
		}
		TestTrue("Unarmoured headshot kills, except with the submachine gun", ShotDamage(Stats, 0.f, true) >= MaxHealth || Weapon->GetName() == TEXT("DA_Smg"));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkPartsTest, "LastUplink.Weapons.Parts", UplinkTestFlags)
bool FUplinkPartsTest::RunTest(const FString&)
{
	for (const TCHAR* Path : { TEXT("/Game/Uplink/Weapons/DA_Pistol.DA_Pistol"), TEXT("/Game/Uplink/Weapons/DA_Rifle.DA_Rifle"),
		TEXT("/Game/Uplink/Weapons/DA_Shotgun.DA_Shotgun"), TEXT("/Game/Uplink/Weapons/DA_Sniper.DA_Sniper"),
		TEXT("/Game/Uplink/Weapons/DA_Smg.DA_Smg"), TEXT("/Game/Uplink/Weapons/DA_Marksman.DA_Marksman") })
	{
		const UUplinkWeaponData* Weapon = LoadObject<UUplinkWeaponData>(nullptr, Path);
		if (!TestNotNull(Path, Weapon) || !TestNotNull("Gun mesh", Weapon->Mesh.Get()))
		{
			continue;
		}
		TestTrue("Has options", !Weapon->Options.IsEmpty());
		TestEqual("An unknown part changes nothing", Weapon->GetStats({ FName("NoSuchPart") }).MagazineSize, Weapon->Stats.MagazineSize);
		TArray<FName> Everything;
		for (const FUplinkWeaponPart& Option : Weapon->Options)
		{
			const FString Name = Option.GetId().ToString();
			TestFalse(Name + " has a mesh and its own id", Option.GetId().IsNone() || Everything.Contains(Option.GetId()));
			TestTrue(Name + " fits a mount", Weapon->Mesh->GetRefSkeleton().FindBoneIndex(Option.Mount) != INDEX_NONE);
			const TArray<float> Less = { Option.RecoilScale, Option.HipSpreadScale, Option.AimTimeScale, Option.ReloadTimeScale, 1.f / Option.MagazineScale, 1.f / Option.RangeScale, Option.PelletSpreadScale };
			TestTrue(Name + " has an upside", Option.bSuppressor || Option.bOptic || FMath::Min<float>(Less) < 1.f);
			TestTrue(Name + " has a downside", FMath::Max<float>(Less) > 1.f);
			Everything.Add(Option.GetId());
		}
		// Choosing everything still leaves one part on each mount
		TSet<FName> Mounts;
		const TArray<FUplinkWeaponPart> Parts = Weapon->GetParts(Everything);
		for (const FUplinkWeaponPart& Part : Parts)
		{
			Mounts.Add(Part.Mount);
		}
		TestEqual("One part per mount", Mounts.Num(), Parts.Num());
	}
	return true;
}

// The soldier standing with a rifle raised, facing the shooter. Rough places for the bones, sizes as in AUplinkCharacter::GetHitVolumes
static TArray<FUplinkHitVolume> StandingBody(float X)
{
	const auto Part = [X](float Y0, float Z0, float Y1, float Z1, float Radius) { return FUplinkHitVolume{ FVector(X, Y0, Z0), FVector(X, Y1, Z1), Radius }; };
	return { Part(0, 163, 0, 170, 10), Part(0, 96, 0, 141, 17), Part(-19, 143, -25, 118, 7), Part(19, 143, 25, 118, 7), Part(-25, 118, -5, 135, 6), Part(25, 118, 5, 135, 6),
		Part(-10, 93, -12, 50, 10), Part(10, 93, 12, 50, 10), Part(-12, 50, -14, 8, 7.5f), Part(12, 50, 14, 8, 7.5f) };
}

// How many of a shotgun's pellets land on a standing player, on average over many shots
static float CountPellets(const FUplinkWeaponStats& Stats, float Distance)
{
	constexpr int32 Shots = 200;
	const FVector Eye(0.f, 0.f, 120.f);
	const TArray<FUplinkHitVolume> Body = StandingBody(Distance);
	int32 Hits = 0;
	for (int32 Seed = 0; Seed < Shots; ++Seed)
	{
		for (const FVector& Pellet : PelletDirections(Stats, FVector::XAxisVector, Stats.AimSpread, Seed))
		{
			bool bHead;
			float HitDistance;
			Hits += TraceBody(Eye, Eye + Pellet * 20000.f, Body, bHead, HitDistance);
		}
	}
	return float(Hits) / Shots;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkPelletTest, "LastUplink.Rules.Pellets", UplinkTestFlags)
bool FUplinkPelletTest::RunTest(const FString&)
{
	const FVector Forward = FVector::XAxisVector;
	FUplinkWeaponStats Stats;
	TestEqual("A bullet is one pellet", PelletDirections(Stats, Forward, 2.f, 7).Num(), 1);
	TestTrue("A bullet goes where it always did", PelletDirections(Stats, Forward, 2.f, 7)[0].Equals(Spread(Forward, 2.f, 7)));

	Stats.Pellets = 9;
	Stats.PelletSpread = 3.f;
	bool bInside = true, bSame = true, bApart = true;
	for (int32 Seed = 0; Seed < 200; ++Seed)
	{
		const TArray<FVector> Pellets = PelletDirections(Stats, Forward, 1.f, Seed);
		const TArray<FVector> Again = PelletDirections(Stats, Forward, 1.f, Seed);
		TestEqual("Pellets per shot", Pellets.Num(), 9);
		for (int32 Index = 0; Index < Pellets.Num(); ++Index)
		{
			bSame &= Pellets[Index].Equals(Again[Index]);
			bInside &= (Pellets[Index] | Pellets[0]) >= FMath::Cos(FMath::DegreesToRadians(3.01f));
			bApart &= Index == 0 || !Pellets[Index].Equals(Pellets[Index - 1], 1.e-5);
		}
	}
	TestTrue("Client and host get the same pellets", bSame);
	TestTrue("Pellets stay in their cone", bInside);
	TestTrue("Pellets do not fly on top of each other", bApart);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkShotgunTest, "LastUplink.Weapons.Shotgun", UplinkTestFlags)
bool FUplinkShotgunTest::RunTest(const FString&)
{
	const UUplinkWeaponData* Weapon = LoadObject<UUplinkWeaponData>(nullptr, TEXT("/Game/Uplink/Weapons/DA_Shotgun.DA_Shotgun"));
	if (!TestNotNull("Shotgun", Weapon))
	{
		return false;
	}
	const FUplinkWeaponStats& Stats = Weapon->Stats;
	const auto AverageDamage = [&Stats](float Distance) { return CountPellets(Stats, Distance) * ShotDamage(Stats, Distance, false); };
	AddInfo(FString::Printf(TEXT("Average body damage at 3, 8, 15 and 30 m: %.0f, %.0f, %.0f, %.0f"), AverageDamage(300.f), AverageDamage(800.f), AverageDamage(1500.f), AverageDamage(3000.f)));
	TestTrue("One shot kills up close", AverageDamage(300.f) >= MaxHealth);
	TestTrue("But not through armour", Stats.Pellets * Stats.Damage < MaxHealth + GearArmour);
	TestTrue("Takes more than one shot at 8 m", AverageDamage(800.f) < MaxHealth);
	TestTrue("Weak at 30 m", AverageDamage(3000.f) < 15.f);
	TestTrue("Time for the pump", Stats.FireRate <= 1.5f && !Stats.bAutomatic);
	TestTrue("The pump moves", Weapon->Parts.ContainsByPredicate([](const FUplinkWeaponPart& Part) { return !Part.CycleOffset.IsZero(); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkSniperTest, "LastUplink.Weapons.Sniper", UplinkTestFlags)
bool FUplinkSniperTest::RunTest(const FString&)
{
	const UUplinkWeaponData* Weapon = LoadObject<UUplinkWeaponData>(nullptr, TEXT("/Game/Uplink/Weapons/DA_Sniper.DA_Sniper"));
	if (!TestNotNull("Sniper rifle", Weapon))
	{
		return false;
	}
	const FUplinkWeaponStats Stats = Weapon->GetStats({});
	TestTrue("A headshot kills through all armour at any range", ShotDamage(Stats, 20000.f, true) >= MaxHealth + GearArmour + GambleArmour);
	TestTrue("One body shot does not kill", ShotDamage(Stats, 0.f, false) < MaxHealth);
	TestTrue("Two do, at any range", 2.f * ShotDamage(Stats, 20000.f, false) >= MaxHealth);
	TestTrue("Slow bolt", Stats.FireRate <= 1.f && !Stats.bAutomatic);
	TestTrue("The scope magnifies", Stats.AimFOV < 30.f);
	TestTrue("Exact when still and scoped", SpreadDegrees(Stats, 0.f, 0.f, 1.f, 1.f) < 0.05f);
	TestTrue("Poor from the hip", SpreadDegrees(Stats, 0.f, 0.f, 0.f, 0.f) >= 3.f);
	TestTrue("The bolt moves", Weapon->Parts.ContainsByPredicate([](const FUplinkWeaponPart& Part) { return !Part.CycleOffset.IsZero() && !Part.CycleTurn.IsZero(); }));
	return true;
}

// Each new gun must have a distance where it beats the rifle and one where it does not
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkRangeRolesTest, "LastUplink.Weapons.RangeRoles", UplinkTestFlags)
bool FUplinkRangeRolesTest::RunTest(const FString&)
{
	const UUplinkWeaponData* Rifle = LoadObject<UUplinkWeaponData>(nullptr, TEXT("/Game/Uplink/Weapons/DA_Rifle.DA_Rifle"));
	const UUplinkWeaponData* Smg = LoadObject<UUplinkWeaponData>(nullptr, TEXT("/Game/Uplink/Weapons/DA_Smg.DA_Smg"));
	const UUplinkWeaponData* Marksman = LoadObject<UUplinkWeaponData>(nullptr, TEXT("/Game/Uplink/Weapons/DA_Marksman.DA_Marksman"));
	if (!TestNotNull("Rifle", Rifle) || !TestNotNull("Submachine gun", Smg) || !TestNotNull("Marksman rifle", Marksman))
	{
		return false;
	}
	const auto Seconds = [](const UUplinkWeaponData* Weapon, float Distance)
	{
		const FUplinkWeaponStats Stats = Weapon->GetStats({});
		return (FMath::CeilToInt(MaxHealth / ShotDamage(Stats, Distance, false)) - 1) / Stats.FireRate;
	};
	for (const float Distance : { 300.f, 3000.f, 8000.f })
	{
		AddInfo(FString::Printf(TEXT("Body kill at %.0f m: rifle %.2f s, submachine gun %.2f s, marksman rifle %.2f s"), Distance / 100.f, Seconds(Rifle, Distance), Seconds(Smg, Distance), Seconds(Marksman, Distance)));
	}
	TestTrue("The submachine gun is automatic and the marksman rifle is not", Smg->Stats.bAutomatic && !Marksman->Stats.bAutomatic);
	TestTrue("The submachine gun wins up close", Seconds(Smg, 300.f) < Seconds(Rifle, 300.f));
	TestTrue("And loses at 30 m", Seconds(Smg, 3000.f) > Seconds(Rifle, 3000.f));
	TestTrue("The marksman rifle loses up close", Seconds(Marksman, 300.f) > Seconds(Rifle, 300.f));
	TestTrue("And needs fewer hits far away", ShotDamage(Marksman->Stats, 8000.f, false) > ShotDamage(Rifle->Stats, 8000.f, false));
	TestTrue("One headshot kills at any range without armour", ShotDamage(Marksman->Stats, 20000.f, true) >= MaxHealth);
	TestTrue("Its scope magnifies less than the sniper's", Marksman->GetStats({}).AimFOV > 16.f && Marksman->GetStats({}).AimFOV < 40.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkGambleTest, "LastUplink.Rules.Gamble", UplinkTestFlags)
bool FUplinkGambleTest::RunTest(const FString&)
{
	constexpr int32 Guns = 3, Rolls = 1200;
	for (int32 Current = 0; Current < Guns; ++Current)
	{
		int32 Count[Guns] = {}, Busts = 0;
		for (int32 Roll = 0; Roll < Rolls; ++Roll)
		{
			const int32 Gun = Gamble(Current, Guns, (Roll + 0.5f) / Rolls);
			if (Gun == INDEX_NONE)
			{
				++Busts;
			}
			else if (TestTrue("A gun from the list", Gun >= 0 && Gun < Guns))
			{
				++Count[Gun];
			}
		}
		TestEqual("Never the same gun", Count[Current], 0);
		TestEqual("The shown chance of a bust", Busts, FMath::RoundToInt(BustChance * Rolls));
		TestTrue("The others are equally likely", FMath::Abs(Count[(Current + 1) % Guns] - Count[(Current + 2) % Guns]) <= 1);
		TestTrue("The highest roll is still a gun", Gamble(Current, Guns, 1.f) != INDEX_NONE && Gamble(Current, Guns, 1.f) < Guns);
	}
	TestEqual("With a single gun there is nothing to win", Gamble(0, 1, 0.9f), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkHitTest, "LastUplink.Rules.Hit", UplinkTestFlags)
bool FUplinkHitTest::RunTest(const FString&)
{
	// A head, a body and one arm held out to the side, 10 m away
	const FUplinkHitVolume Body[] = {
		{ FVector(1000.f, 0.f, 163.f), FVector(1000.f, 0.f, 170.f), 10.f },
		{ FVector(1000.f, 0.f, 96.f), FVector(1000.f, 0.f, 141.f), 17.f },
		{ FVector(1000.f, 19.f, 143.f), FVector(1000.f, 60.f, 143.f), 7.f } };
	bool bHead = false;
	float Distance = 0.f;
	const auto Shoot = [&](float Y, float Z, float Length = 5000.f) { return TraceBody(FVector(0.f, Y, Z), FVector(Length, Y, Z), Body, bHead, Distance); };

	TestTrue("Chest", Shoot(0.f, 120.f));
	TestFalse("Chest is not the head", bHead);
	TestTrue("Distance is about 10 m", FMath::IsNearlyEqual(Distance, 1000.f, 30.f));
	TestTrue("Head", Shoot(0.f, 170.f));
	TestTrue("Head is the head", bHead);
	TestTrue("Arm", Shoot(50.f, 143.f) && !bHead);
	TestFalse("Under the arm, beside the body", Shoot(25.f, 120.f));
	TestFalse("Beside the head", Shoot(13.f, 168.f));
	TestFalse("Over the head", Shoot(0.f, 185.f));
	TestFalse("A wall in front stops the shot", Shoot(0.f, 120.f, 900.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkFireClockTest, "LastUplink.Weapons.FireClock", UplinkTestFlags)
bool FUplinkFireClockTest::RunTest(const FString&)
{
	for (const int32 FPS : { 7, 30, 60, 144 })
	{
		double Next = 0.0;
		int32 Shots = 0;
		for (int32 Frame = 0; Frame < FPS * 10; ++Frame)
		{
			Shots += ConsumeShots(100.0 + double(Frame) / FPS, 1.0 / FPS, 0.1, Next, 100);
		}
		TestTrue(FString::Printf(TEXT("10 shots/s for 10 s at %d FPS gave %d"), FPS, Shots), FMath::Abs(Shots - 100) <= 2);
	}
	double Next = 0.0;
	TestEqual("Idle time banks no shots", ConsumeShots(50.0, 0.016, 0.1, Next, 100), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkMiscTest, "LastUplink.Rules.SpreadAndAddress", UplinkTestFlags)
bool FUplinkMiscTest::RunTest(const FString&)
{
	const FVector Forward(1.f, 0.f, 0.f);
	TestTrue("Same seed, same direction", Spread(Forward, 2.f, 7).Equals(Spread(Forward, 2.f, 7)));
	bool bInside = true;
	for (int32 Seed = 0; Seed < 500; ++Seed)
	{
		bInside &= (Spread(Forward, 2.f, Seed) | Forward) >= FMath::Cos(FMath::DegreesToRadians(2.01f));
	}
	TestTrue("Spread stays in its cone", bInside);
	const FUplinkWeaponStats Stats;
	const float Hip = SpreadDegrees(Stats, 0.5f, 1.f, 0.f, 0.f);
	const float Focused = SpreadDegrees(Stats, 0.5f, 1.f, 1.f, 0.f);
	TestTrue("Holding right click tightens the spread, aiming tightens it more", Hip > Focused && Focused > SpreadDegrees(Stats, 0.5f, 1.f, 1.f, 1.f));
	TestEqual("Hip spread adds up", Hip, Stats.HipSpread + Stats.MoveSpread * 0.5f + 1.f);

	TestTrue("IPv4 with port", SUplinkMenu::IsValidAddress(TEXT("192.168.1.20:7777")));
	TestFalse("Travel options are refused", SUplinkMenu::IsValidAddress(TEXT("1.2.3.4?game=x")));
	TestFalse("Empty", SUplinkMenu::IsValidAddress(TEXT("")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkEffectsTest, "LastUplink.Weapons.Effects", UplinkTestFlags)
bool FUplinkEffectsTest::RunTest(const FString&)
{
	for (const TCHAR* Name : { TEXT("Muzzle"), TEXT("Tracer"), TEXT("Impact"), TEXT("Blood") })
	{
		UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, *FString::Printf(TEXT("/Game/Uplink/Effects/NS_%s.NS_%s"), Name, Name));
		if (TestNotNull(Name, System))
		{
#if WITH_EDITOR
			System->WaitForCompilationComplete();
#endif
			TestTrue(FString(Name) + TEXT(" compiles"), System->IsValid());
			TestFalse(FString(Name) + TEXT(" ends by itself"), System->IsLooping());
		}
	}
	return true;
}

#endif
