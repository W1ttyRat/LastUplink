// Checks every map the menu offers: enough spawn points, room to stand, and no view from one team's side to the other's.

#include "Misc/AutomationTest.h"

#if WITH_AUTOMATION_TESTS

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Tests/AutomationCommon.h"
#include "UplinkCharacter.h"
#include "UplinkGameMode.h"
#include "UplinkMenu.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FUplinkMapsTest, "LastUplink.Maps", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

void FUplinkMapsTest::GetTests(TArray<FString>& OutNames, TArray<FString>& OutCommands) const
{
	for (const TCHAR* Map : UUplinkGameInstance::Maps)
	{
		OutNames.Add(Map);
		OutCommands.Add(FString(TEXT("/Game/Uplink/Maps/Lvl_")) + Map);
	}
	OutNames.Add(UUplinkGameInstance::HuntMap);
	OutCommands.Add(FString(TEXT("/Game/Uplink/Maps/Lvl_")) + UUplinkGameInstance::HuntMap);
}

bool FUplinkMapsTest::RunTest(const FString& Map)
{
	if (!TestTrue("The map opens", AutomationOpenMap(Map)))
	{
		return false;
	}
	AddCommand(new FFunctionLatentCommand([this]()
	{
		UWorld* World = AutomationCommon::GetAnyGameWorld();
		if (!TestNotNull("World", World))
		{
			return true;
		}
		// Players may be standing on the starts already
		FCollisionQueryParams Query;
		for (TActorIterator<AUplinkCharacter> It(World); It; ++It)
		{
			Query.AddIgnoredActor(*It);
		}
		TArray<const APlayerStart*> Starts[2];
		TArray<FVector> Hunt;
		int32 Targets = 0;
		for (TActorIterator<APlayerStart> It(World); It; ++It)
		{
			const FString Tag = It->PlayerStartTag.ToString();
			const FVector At = It->GetActorLocation();
			const FString Name = Tag + " start at " + At.ToCompactString();
			FHitResult Ground;
			World->LineTraceSingleByChannel(Ground, At, At - FVector(0.f, 0.f, 200.f), ECC_Pawn, Query);
			TestTrue(Name + " stands on the ground, not on " + GetNameSafe(Ground.GetActor()), Ground.bBlockingHit && FMath::IsNearlyEqual(Ground.Distance, 100.f, 10.f));
			TestFalse(Name + " has room to stand", World->OverlapBlockingTestByChannel(At + FVector(0.f, 0.f, 15.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(36.f, 96.f), Query));
			if (Tag == TEXT("Target"))
			{
				++Targets;
			}
			else if (Tag == TEXT("Hunt"))
			{
				Hunt.Add(At);
			}
			else
			{
				Starts[Tag == TEXT("Team1") ? 1 : 0].Add(*It);
			}
		}
		if (World->GetMapName().EndsWith(UUplinkGameInstance::HuntMap))
		{
			TestTrue("Plenty of hunt starts", Hunt.Num() >= 30);
		}
		else
		{
			TestTrue("Practice targets", Targets > 0);
			TestTrue("At least four starts on each side", FMath::Min(Starts[0].Num(), Starts[1].Num()) >= 4);
		}
		for (const FVector& A : Hunt)
		{
			const int32 Partners = Hunt.FilterByPredicate([World, &A](const FVector& B) { return AUplinkGameMode::IsFairHunt(World, A, B); }).Num();
			TestTrue(FString::Printf(TEXT("%s has fair places for the other hunter (%d)"), *A.ToCompactString(), Partners), Partners >= 5);
		}

		const FVector Eye(0.f, 0.f, 78.f);
		for (const APlayerStart* A : Starts[0])
		{
			for (const APlayerStart* B : Starts[1])
			{
				TestTrue(FString::Printf(TEXT("%s is hidden from %s"), *A->GetActorLocation().ToCompactString(), *B->GetActorLocation().ToCompactString()),
					World->LineTraceTestByChannel(A->GetActorLocation() + Eye, B->GetActorLocation() + Eye, ECC_Visibility, Query));
			}
		}
		return true;
	}));
	return true;
}

#endif
