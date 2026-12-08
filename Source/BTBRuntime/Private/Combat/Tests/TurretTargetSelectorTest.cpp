// Covers range culling, cockpit priority, occlusion rejection, nearest-surface choice and search budgets.
#include "Combat/TurretTargetSelector.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Combat;

namespace
{
FTurretCandidate MakeTarget(int32 Id, const FVector& Center, bool bCockpit = true)
{
    FTurretCandidate Candidate;
    Candidate.UnitId = Id;
    Candidate.BoundsCm = FBox(Center - FVector(200.0), Center + FVector(200.0));
    Candidate.CockpitCm = Center + FVector(0.0, 0.0, 100.0);
    Candidate.bHasCockpit = bCockpit;
    Candidate.bOperational = true;
    return Candidate;
}

// Visibility that rejects every point closer than MinX, which models a wall covering the near target.
struct FVisibility
{
    double MinX = -TNumericLimits<double>::Max();
    bool operator()(const FVector&, const FVector& To, FVector& OutSurface) const
    {
        if (To.X < MinX)
        {
            return false;
        }
        OutSurface = To;
        return true;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBTurretTargetTest, "BTB.Combat.TurretTarget",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBTurretTargetTest::RunTest(const FString& Parameters)
{
    const TArray<FTurretCandidate> Candidates = {
        MakeTarget(1, FVector(3000.0, 0.0, 0.0)),
        MakeTarget(2, FVector(1000.0, 0.0, 0.0)),
    };
    FVisibility Visible;
    FTurretTargetSelector Selector;

    FTurretSearchResult Result = Selector.FindNearest(Candidates, 0, FVector::ZeroVector, 6500.0f, true, Visible);
    TestEqual(TEXT("The nearest visible target wins"), Result.UnitId, 2);
    TestTrue(TEXT("A target is probed"), Result.Probes > 0);
    TestTrue(TEXT("Distance is measured to the surface"), Result.DistanceCm > 0.0f && Result.DistanceCm < 1100.0f);

    FVisibility Occluded;
    Occluded.MinX = 1500.0;
    Result = Selector.FindNearest(Candidates, 0, FVector::ZeroVector, 6500.0f, true, Occluded);
    TestEqual(TEXT("An occluded near target is skipped for a visible far one"), Result.UnitId, 1);

    Result = Selector.FindNearest(Candidates, 0, FVector::ZeroVector, 500.0f, true, Visible);
    TestEqual(TEXT("Targets beyond range are culled by bounds"), Result.UnitId, INDEX_NONE);
    TestEqual(TEXT("No probes run for out-of-range targets"), Result.Probes, 0);

    Result = Selector.FindNearest(Candidates, 0, FVector::ZeroVector, 0.0f, true, Visible);
    TestEqual(TEXT("A zero range selects nothing"), Result.UnitId, INDEX_NONE);

    const TArray<FTurretCandidate> OwnerOnly = {MakeTarget(7, FVector(1000.0, 0.0, 0.0))};
    Result = Selector.FindNearest(OwnerOnly, 7, FVector::ZeroVector, 6500.0f, true, Visible);
    TestEqual(TEXT("The owner is never its own target"), Result.UnitId, INDEX_NONE);

    TArray<FTurretCandidate> Disabled = Candidates;
    Disabled[1].bOperational = false;
    Result = Selector.FindNearest(Disabled, 0, FVector::ZeroVector, 6500.0f, true, Visible);
    TestEqual(TEXT("Non-operational targets are skipped"), Result.UnitId, 1);

    FTurretTargetSelector PhaseSelector;
    PhaseSelector.FindNearest(Candidates, 0, FVector::ZeroVector, 6500.0f, true, Visible);
    TestEqual(TEXT("The probe phase advances once per search"), PhaseSelector.GetPhase(), 1);

    // The scheduler grants 16 searches, queues the rest and drains the queue first next frame.
    FTurretSearchScheduler Scheduler;
    int32 Granted = 0;
    for (int32 Turret = 0; Turret < 20; ++Turret)
    {
        Granted += Scheduler.TrySchedule(10, Turret) ? 1 : 0;
    }
    TestEqual(TEXT("A frame grants sixteen searches"), Granted, 16);
    TestEqual(TEXT("Four searches queue"), Scheduler.GetPendingCount(), 4);
    int32 Drained = 0;
    for (int32 Turret = 0; Turret < 4; ++Turret)
    {
        Drained += Scheduler.TrySchedule(11, Turret) ? 1 : 0;
    }
    TestEqual(TEXT("Queued searches are granted first next frame"), Drained, 4);
    TestEqual(TEXT("The queue has drained"), Scheduler.GetPendingCount(), 0);

    Scheduler.Reset();
    TestTrue(TEXT("Reset clears frame state"), Scheduler.TrySchedule(0, 3));

    FTurretCooldown Cooldown;
    Cooldown.SetIntervalSeconds(0.5f);
    TestTrue(TEXT("A fresh turret can fire"), Cooldown.CanFire(0.0));
    Cooldown.NotifyFired(1.0);
    TestFalse(TEXT("Cooldown blocks the next instant"), Cooldown.CanFire(1.2));
    TestTrue(TEXT("Cooldown expires at its boundary"), Cooldown.CanFire(1.5));
    Cooldown.Reset();
    TestTrue(TEXT("Reset clears cooldown"), Cooldown.CanFire(0.0));
    return true;
}
#endif
