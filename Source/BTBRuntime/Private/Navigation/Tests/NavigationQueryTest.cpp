// Covers sweep distance, deepest horizontal escape, saturation conservatism and recovery.
#include "Navigation/NavigationQuery.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Nav;

namespace
{
FNavigationObstacle MakeObstacle(int32 Id, const FVector& Min, const FVector& Max)
{
    FNavigationObstacle Obstacle;
    Obstacle.Id = Id;
    Obstacle.BoundsCm = FBox(Min, Max);
    return Obstacle;
}

FBox HullAt(const FVector& Center)
{
    return FBox(Center - FVector(100.0), Center + FVector(100.0));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBNavigationTest, "BTB.Nav.ObstacleQuery",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBNavigationTest::RunTest(const FString& Parameters)
{
    const FBox Hull = HullAt(FVector::ZeroVector);
    const TArray<FNavigationObstacle> Wall = {MakeObstacle(1, FVector(300, -300, -300), FVector(400, 300, 300))};
    FNavigationHit Hit = FNavigationQuery::SweepHull(Hull, FVector(1, 0, 0), 1000.0f, Wall);
    TestTrue(TEXT("The wall is hit"), Hit.bHit);
    TestEqual(TEXT("The nearest wall is reported"), Hit.ObstacleId, 1);
    TestEqual(TEXT("Distance accounts for the hull extent"), Hit.DistanceCm, 200.0f, 0.01f);
    TestFalse(TEXT("A clear sweep is not saturated"), Hit.bSaturated);

    Hit = FNavigationQuery::SweepHull(Hull, FVector(-1, 0, 0), 1000.0f, Wall);
    TestFalse(TEXT("The wall behind is not hit"), Hit.bHit);

    FNavigationObstacle Overlap = MakeObstacle(2, FVector(50, -100, -100), FVector(250, 100, 100));
    const TArray<FNavigationObstacle> Blocking = {Overlap};
    FNavigationEscape Escape = FNavigationQuery::ComputeEscape(Hull, Blocking, 0.0f);
    TestTrue(TEXT("An overlapping obstacle blocks"), Escape.bBlocked);
    TestEqual(TEXT("The escape pushes on the shallow axis"), static_cast<float>(Escape.Direction.X), -1.0f, 0.01f);
    TestEqual(TEXT("The escape magnitude is the overlap"), Escape.PenetrationCm, 150.0f, 0.01f);
    TestTrue(TEXT("Moving into the obstacle blocks the command"),
        FNavigationQuery::ShouldBlock(Escape, FVector(1, 0, 0)));
    TestFalse(TEXT("Moving away is not blocked"),
        FNavigationQuery::ShouldBlock(Escape, FVector(-1, 0, 0)));

    FNavigationObstacle Diagonal = MakeObstacle(3, FVector(60, 60, -100), FVector(400, 400, 100));
    const TArray<FNavigationObstacle> Diagonals = {Diagonal};
    Escape = FNavigationQuery::ComputeEscape(Hull, Diagonals, 10.0f);
    TestTrue(TEXT("A diagonal overlap blocks"), Escape.bBlocked);
    TestEqual(TEXT("The shallow axis wins on a diagonal"), static_cast<float>(Escape.Direction.X), -1.0f, 0.01f);
    TestEqual(TEXT("Clearance is subtracted"), Escape.PenetrationCm, 130.0f, 0.01f);

    Escape = FNavigationQuery::ComputeEscape(Hull, Wall, 0.0f);
    TestFalse(TEXT("A wall outside the hull does not block"), Escape.bBlocked);

    const TArray<FNavigationObstacle> NoObstacles;
    Escape = FNavigationQuery::ComputeEscape(Hull, NoObstacles, 10.0f);
    TestFalse(TEXT("No obstacles means no escape"), Escape.bBlocked);

    TArray<FNavigationObstacle> Crowd;
    for (int32 Index = 0; Index < 40; ++Index)
    {
        Crowd.Add(MakeObstacle(Index, FVector(50 + Index, -10, -10), FVector(60 + Index, 10, 10)));
    }
    Escape = FNavigationQuery::ComputeEscape(Hull, Crowd, 0.0f, 8);
    TestTrue(TEXT("A saturated query is conservative"), Escape.bBlocked);
    TestTrue(TEXT("Saturation is reported"), Escape.bSaturated);

    const TArray<FNavigationObstacle> Recovered;
    Hit = FNavigationQuery::SweepHull(Hull, FVector(1, 0, 0), 1000.0f, Recovered);
    TestFalse(TEXT("Clearing the wall recovers the path"), Hit.bHit);
    Escape = FNavigationQuery::ComputeEscape(Hull, Recovered, 0.0f);
    TestFalse(TEXT("Clearing the wall clears the escape"), Escape.bBlocked);
    return true;
}
#endif
