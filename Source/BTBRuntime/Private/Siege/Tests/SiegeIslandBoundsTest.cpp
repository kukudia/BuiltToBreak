// Covers the finite island ring placement and the recovery limits used by the siege stage.
#include "Siege/SiegeIslandBounds.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Siege;

namespace
{
FIslandBounds MakeBounds()
{
    FIslandBounds Bounds;
    Bounds.CenterCm = FVector(0.0, 0.0, 5000.0);
    Bounds.HalfCm = FVector2D(9600.0, 12000.0);
    return Bounds;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBIslandSpawnTest, "BTB.Siege.IslandSpawn",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBIslandSpawnTest::RunTest(const FString& Parameters)
{
    const FIslandBounds Bounds = MakeBounds();
    TestTrue(TEXT("Authored bounds are usable"), Bounds.IsValid());

    // The requested 130 m ring does not fit along X, so the source clamps it to the island.
    const FVector Clamped = Bounds.SpawnPositionCm(0.0, 13000.0);
    TestEqual(TEXT("Clamped X clears the rim"), Clamped.X, 8400.0, 0.5);
    TestEqual(TEXT("Clamped Y is unchanged"), Clamped.Y, 0.0, 0.5);
    TestEqual(TEXT("Spawn floats above the surface"), Clamped.Z, 6400.0, 0.5);

    const FVector Diagonal = Bounds.SpawnPositionCm(UE_DOUBLE_PI * 0.25, 13000.0);
    TestEqual(TEXT("Diagonal runner clamps on its own axis"), Diagonal.X, 8400.0, 0.5);
    TestEqual(TEXT("Diagonal runner stays square"), Diagonal.Y, 8400.0, 0.5);
    TestTrue(TEXT("Diagonal point is inside the island"), FMath::Abs(Diagonal.Y) < Bounds.HalfCm.Y);

    const FVector Near = Bounds.SpawnPositionCm(0.5, 5000.0);
    TestEqual(TEXT("A fitting radius is preserved"), FVector::Dist2D(Near, Bounds.CenterCm), 5000.0, 0.5);
    const FVector Floor = Bounds.SpawnPositionCm(1.5, 0.0);
    TestEqual(TEXT("Zero radius still keeps the 12 m rim margin"), FVector::Dist2D(Floor, Bounds.CenterCm),
        1200.0, 0.5);

    TestFalse(TEXT("Surface is reachable"), Bounds.BeyondRecovery(FVector(9000.0, 9000.0, 5000.0)));
    TestTrue(TEXT("Dropping past the void distance is out of recovery"),
        Bounds.BeyondRecovery(FVector(0.0, 0.0, 5000.0 - 8001.0)));
    TestFalse(TEXT("Exactly at the void distance is still recoverable"),
        Bounds.BeyondRecovery(FVector(0.0, 0.0, 5000.0 - 8000.0)));
    TestTrue(TEXT("Drifting past the X slack is out of recovery"),
        Bounds.BeyondRecovery(FVector(9600.0 + 20001.0, 0.0, 5000.0)));
    TestFalse(TEXT("Inside the lateral slack is still recoverable"),
        Bounds.BeyondRecovery(FVector(9600.0 + 19999.0, 0.0, 5000.0)));
    TestTrue(TEXT("Drifting past the Y slack is out of recovery"),
        Bounds.BeyondRecovery(FVector(0.0, -(12000.0 + 20001.0), 5000.0)));

    const FIslandBounds Empty;
    TestFalse(TEXT("An unbuilt island never retires units"), Empty.BeyondRecovery(FVector(0.0, 0.0, -100000.0)));
    return true;
}
#endif
