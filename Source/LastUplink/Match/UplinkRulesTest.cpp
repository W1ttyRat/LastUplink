// Automated tests for the match, damage and hit rules. Run with: Automation RunTests LastUplink

#include "Misc/AutomationTest.h"
#include "Engine/SkeletalMesh.h"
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
	for (const TCHAR* Path : { TEXT("/Game/Uplink/Weapons/DA_Pistol.DA_Pistol"), TEXT("/Game/Uplink/Weapons/DA_Rifle.DA_Rifle") })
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
		TestTrue("Unarmoured headshot kills", ShotDamage(Stats, 0.f, true) >= MaxHealth);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkPartsTest, "LastUplink.Weapons.Parts", UplinkTestFlags)
bool FUplinkPartsTest::RunTest(const FString&)
{
	for (const TCHAR* Path : { TEXT("/Game/Uplink/Weapons/DA_Pistol.DA_Pistol"), TEXT("/Game/Uplink/Weapons/DA_Rifle.DA_Rifle") })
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
			const TArray<float> Less = { Option.RecoilScale, Option.HipSpreadScale, Option.AimTimeScale, Option.ReloadTimeScale, 1.f / Option.MagazineScale, 1.f / Option.RangeScale };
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUplinkHitTest, "LastUplink.Rules.Hit", UplinkTestFlags)
bool FUplinkHitTest::RunTest(const FString&)
{
	// A standing player 10 m away with feet at Z = 0
	const FVector Centre(1000.f, 0.f, 96.f);
	bool bHead = false;
	float Distance = 0.f;
	const auto Shoot = [&](float Y, float Z, float HalfHeight = 96.f)
	{
		return TraceBody(FVector(0.f, Y, Z), FVector(5000.f, Y, Z), FVector(1000.f, 0.f, HalfHeight), HalfHeight, bHead, Distance);
	};

	TestTrue("Chest", Shoot(0.f, 120.f));
	TestFalse("Chest is not the head", bHead);
	TestTrue("Distance is about 10 m", FMath::IsNearlyEqual(Distance, 1000.f, 30.f));
	TestTrue("Head", Shoot(0.f, 170.f));
	TestTrue("Head is the head", bHead);
	TestFalse("Beside the body", Shoot(40.f, 120.f));
	TestFalse("Beside the head", Shoot(20.f, 172.f));
	TestFalse("Over the head", Shoot(0.f, 195.f));
	TestFalse("Over a crouched player", Shoot(0.f, 170.f, 60.f));
	TestTrue("Crouched head", Shoot(0.f, 98.f, 60.f) && bHead);

	// Lying down, facing the shooter and then side on
	const FVector Low(1000.f, 0.f, 60.f);
	const auto ShootLow = [&](const FVector& Prone, float Y, float Z) { return TraceBody(FVector(0.f, Y, Z), FVector(5000.f, Y, Z), Low, 60.f, bHead, Distance, Prone); };
	TestFalse("Over a lying player", ShootLow(-FVector::XAxisVector, 0.f, 60.f));
	TestTrue("Lying head", ShootLow(-FVector::XAxisVector, 0.f, 36.f) && bHead);
	TestTrue("Lying legs", ShootLow(FVector::YAxisVector, -120.f, 25.f) && !bHead);
	TestFalse("Nothing in front of a lying head", ShootLow(FVector::YAxisVector, 60.f, 25.f));
	TestFalse("A wall in front stops the shot", TraceBody(FVector(0.f, 0.f, 120.f), FVector(900.f, 0.f, 120.f), Centre, 96.f, bHead, Distance));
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

#endif
