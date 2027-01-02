// Match, damage and hit rules as plain functions, so they can be tested without a running game.

#pragma once

#include "CoreMinimal.h"

struct FUplinkWeaponStats;

namespace UplinkRules
{
	inline constexpr int32 RoundsToWin = 5;
	inline constexpr uint8 MaxGear = 2;
	inline constexpr int32 Draw = -1;
	inline constexpr float MaxHealth = 100.f;
	inline constexpr float GearArmour = 50.f;
	inline constexpr float MaxRewindSeconds = 0.25f;

	/** The gamble: lose the dealt gun for the round, or get another one and this much extra armour */
	inline constexpr float BustChance = 0.25f;
	inline constexpr float GambleArmour = 25.f;

	inline constexpr float FreezeSeconds = 5.f;
	inline constexpr float RoundSeconds = 90.f;
	/** Ghillie hunt: fewer but longer rounds. In the last part both players are shown to each other now and then, so nobody can just wait */
	inline constexpr int32 HuntRoundsToWin = 3;
	inline constexpr float HuntRoundSeconds = 240.f;
	inline constexpr float HuntScanSeconds = 60.f;
	inline constexpr float HuntMinDistance = 4000.f;
	bool IsHuntScan(float SecondsLeft);

	inline constexpr float RoundEndSeconds = 4.f;
	inline constexpr float MatchEndSeconds = 10.f;

	/** Winner when a round times out: more players alive, then more total health, otherwise Draw. */
	int32 WinnerOnTimeout(int32 AliveA, float HealthA, int32 AliveB, float HealthB);

	/** True when a team is wiped out. OutWinner is Draw if both are. */
	bool IsEliminated(int32 AliveA, int32 AliveB, int32& OutWinner);

	/** Losers go up one gear level, winners drop to zero, a draw changes nothing. */
	uint8 NextGear(uint8 Gear, int32 Team, int32 Winner);

	/** The gun a gamble gives instead of Current, or INDEX_NONE for a bust. Roll is 0 to 1. */
	int32 Gamble(int32 Current, int32 NumGuns, float Roll);

	float ShotDamage(const FUplinkWeaponStats& Stats, float Distance, bool bHead);

	/** Armour soaks damage before health. */
	void ApplyDamage(float Damage, float& Armour, float& Health);

	/**
	 * Tests a shot against a player's hit volume (head sphere and body capsule).
	 * Centre and HalfHeight describe the collision capsule at the time the shooter saw it.
	 * Prone is the level direction a lying player faces, or zero for anyone upright.
	 */
	bool TraceBody(const FVector& Start, const FVector& End, const FVector& Centre, float HalfHeight, bool& bOutHead, float& OutDistance, const FVector& Prone = FVector::ZeroVector);

	/** Shots due this frame on a fixed clock, so fire rate does not depend on frame rate. */
	int32 ConsumeShots(double Now, double DeltaTime, double Interval, double& InOutNextShot, int32 MaxShots);

	/** Direction inside a cone. The same seed gives the same result on client and host. */
	/** Cone half angle. Focus is holding right click, Aim is looking down the sights, both 0 to 1. */
	float SpreadDegrees(const FUplinkWeaponStats& Stats, float MoveAlpha, float Bloom, float FocusAlpha, float AimAlpha);

	FVector Spread(const FVector& Direction, float HalfAngleDegrees, int32 Seed);

	/** Where every pellet of one shot goes. The first goes where a single bullet would, the rest around it. */
	TArray<FVector> PelletDirections(const FUplinkWeaponStats& Stats, const FVector& Direction, float HalfAngleDegrees, int32 Seed);
}
