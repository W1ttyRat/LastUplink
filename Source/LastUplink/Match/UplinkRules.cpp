// Match, damage and hit rules.

#include "UplinkRules.h"
#include "UplinkWeaponData.h"

int32 UplinkRules::WinnerOnTimeout(int32 AliveA, float HealthA, int32 AliveB, float HealthB)
{
	if (AliveA != AliveB)
	{
		return AliveA > AliveB ? 0 : 1;
	}
	if (!FMath::IsNearlyEqual(HealthA, HealthB, 0.5f))
	{
		return HealthA > HealthB ? 0 : 1;
	}
	return Draw;
}

bool UplinkRules::IsEliminated(int32 AliveA, int32 AliveB, int32& OutWinner)
{
	OutWinner = AliveA > 0 ? 0 : (AliveB > 0 ? 1 : Draw);
	return AliveA == 0 || AliveB == 0;
}

uint8 UplinkRules::NextGear(uint8 Gear, int32 Team, int32 Winner)
{
	if (Winner == Draw)
	{
		return Gear;
	}
	return Team == Winner ? 0 : FMath::Min<uint8>(Gear + 1, MaxGear);
}

float UplinkRules::ShotDamage(const FUplinkWeaponStats& Stats, float Distance, bool bHead)
{
	const float Falloff = FMath::GetMappedRangeValueClamped(
		FVector2f(Stats.FalloffStart, Stats.FalloffEnd), FVector2f(1.f, Stats.MinDamageScale), Distance);
	return Stats.Damage * Falloff * (bHead ? Stats.HeadMultiplier : 1.f);
}

void UplinkRules::ApplyDamage(float Damage, float& Armour, float& Health)
{
	const float Soaked = FMath::Min(Armour, Damage);
	Armour -= Soaked;
	Health = FMath::Max(0.f, Health - (Damage - Soaked));
}

bool UplinkRules::TraceBody(const FVector& Start, const FVector& End, const FVector& Centre, float HalfHeight, bool& bOutHead, float& OutDistance, const FVector& Prone)
{
	// Sizes fitted to the template mannequin inside a 96 cm half-height capsule
	constexpr float HeadRadius = 14.f, HeadBelowTop = 22.f;
	constexpr float BodyRadius = 24.f, BodyAxisBelowTop = 61.f;

	const float Top = Centre.Z + HalfHeight;
	const float Bottom = Centre.Z - HalfHeight;

	const FVector Ground(Centre.X, Centre.Y, Bottom);
	const bool bProne = !Prone.IsZero();

	// Lying down, the legs stretch out behind the capsule
	const FVector Head = bProne ? Ground + Prone * 22.f + FVector(0.f, 0.f, 34.f) : FVector(Centre.X, Centre.Y, Top - HeadBelowTop);
	const FVector BodyA = bProne ? Ground - Prone * 10.f + FVector(0.f, 0.f, BodyRadius) : Ground + FVector(0.f, 0.f, BodyRadius);
	const FVector BodyB = bProne ? Ground - Prone * 120.f + FVector(0.f, 0.f, BodyRadius) : FVector(Centre.X, Centre.Y, Top - BodyAxisBelowTop);
	const FVector OnShotHead = FMath::ClosestPointOnSegment(Head, Start, End);
	if (FVector::DistSquared(OnShotHead, Head) <= FMath::Square(HeadRadius))
	{
		bOutHead = true;
		OutDistance = FVector::Dist(Start, OnShotHead);
		return true;
	}

	FVector OnShot, OnBody;
	FMath::SegmentDistToSegmentSafe(Start, End, BodyA, BodyB, OnShot, OnBody);
	bOutHead = false;
	OutDistance = FVector::Dist(Start, OnShot);
	return FVector::DistSquared(OnShot, OnBody) <= FMath::Square(BodyRadius);
}

int32 UplinkRules::ConsumeShots(double Now, double DeltaTime, double Interval, double& InOutNextShot, int32 MaxShots)
{
	if (InOutNextShot < Now - DeltaTime)
	{
		InOutNextShot = Now; // was already due last frame, so the trigger was up: do not bank shots
	}
	int32 Shots = 0;
	while (InOutNextShot <= Now && Shots < MaxShots)
	{
		++Shots;
		InOutNextShot += Interval;
	}
	return Shots;
}

FVector UplinkRules::Spread(const FVector& Direction, float HalfAngleDegrees, int32 Seed)
{
	return FRandomStream(Seed).VRandCone(Direction, FMath::DegreesToRadians(HalfAngleDegrees));
}

float UplinkRules::SpreadDegrees(const FUplinkWeaponStats& Stats, float MoveAlpha, float Bloom, float FocusAlpha, float AimAlpha)
{
	constexpr float FocusScale = 0.45f;
	constexpr float AimScale = 0.25f;
	const float Still = FMath::Lerp(Stats.HipSpread * FMath::Lerp(1.f, FocusScale, FocusAlpha), Stats.AimSpread, AimAlpha);
	const float Scale = FMath::Lerp(FMath::Lerp(1.f, FocusScale, FocusAlpha), AimScale, AimAlpha);
	return Still + (Stats.MoveSpread * MoveAlpha + Bloom) * Scale;
}
