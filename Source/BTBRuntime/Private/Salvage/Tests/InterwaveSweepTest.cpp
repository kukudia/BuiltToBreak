// Covers the inter-wave sweep: band order, per-scan budget, display-period hold, protection of
// friendly hulls and completion only after the band passes with nothing pending.
#include "Salvage/InterwaveSweep.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Salvage;

namespace
{
// The band starts at the area's minimum Y, so a wreck at a lower Y is behind it.
const FBox Field(FVector(-1000.0, -1000.0, -1000.0), FVector(1000.0, 1000.0, 1000.0));

FInterwaveCandidate MakeWreck(const TCHAR* Id, double Y, int32 Modules = 3)
{
    FInterwaveCandidate Candidate;
    Candidate.Id = Id;
    Candidate.LocationCm = FVector(0.0, Y, 0.0);
    Candidate.bEnemyWreck = true;
    Candidate.ModuleCount = Modules;
    return Candidate;
}

FInterwaveSweep MakeSweep(double MinimumLifetime)
{
    FInterwaveSweep Sweep;
    Sweep.GetSettings().SweepSeconds = 2.0;
    Sweep.GetSettings().ScanIntervalSeconds = 0.5;
    Sweep.GetSettings().GroupsPerScan = 2;
    Sweep.GetSettings().MinimumFragmentLifetimeSeconds = MinimumLifetime;
    return Sweep;
}

void DropRetired(TArray<FInterwaveCandidate>& Wrecks, const FInterwaveSweepFrame& Frame)
{
    // The world retires the reported actors, so they stop being candidates.
    for (const FString& Id : Frame.RetireIds)
    {
        Wrecks.RemoveAll([&Id](const FInterwaveCandidate& Candidate) { return Candidate.Id == Id; });
    }
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBInterwaveSweepTest, "BTB.Salvage.InterwaveSweep",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBInterwaveSweepTest::RunTest(const FString& Parameters)
{
    {
        FInterwaveSweep Sweep = MakeSweep(0.0);
        Sweep.Begin(3, 10.0, Field);
        TestTrue(TEXT("A completed wave starts a sweep"), Sweep.IsActive());
        TestEqual(TEXT("Sweep records its wave"), Sweep.GetWave(), 3);
        Sweep.Begin(3, 12.0, Field);
        TestEqual(TEXT("The same wave cannot restart a sweep"), Sweep.GetWave(), 3);
        Sweep.Begin(2, 12.0, Field);
        TestEqual(TEXT("An older wave is ignored"), Sweep.GetWave(), 3);
        Sweep.Begin(4, 12.0, Field);
        TestEqual(TEXT("A newer wave restarts the sweep"), Sweep.GetWave(), 4);
        TestFalse(TEXT("A restart clears completion"), Sweep.IsComplete());
    }

    // Wrecks ahead of the band wait; wrecks behind it are recycled as it passes.
    {
        FInterwaveSweep Sweep = MakeSweep(0.0);
        Sweep.Begin(1, 0.0, Field);
        TArray<FInterwaveCandidate> Wrecks;
        Wrecks.Add(MakeWreck(TEXT("behind"), -900.0));
        Wrecks.Add(MakeWreck(TEXT("ahead"), 900.0));
        const FInterwaveSweepFrame Frame = Sweep.Tick(0.5, Wrecks);
        TestEqual(TEXT("The band sits between the two wrecks"), Frame.BandYCm, -500.0, 1.0);
        if (TestEqual(TEXT("Only the wreck behind the band retires"), Frame.RetireIds.Num(), 1))
        {
            TestEqual(TEXT("The behind wreck is the one"), Frame.RetireIds[0], FString(TEXT("behind")));
        }
        TestEqual(TEXT("Modules are reported"), Frame.RetiredModules, 3);
        TestEqual(TEXT("The ahead wreck stays pending"), Frame.PendingGroups, 1);
        TestFalse(TEXT("The sweep is not complete mid-pass"), Frame.bComplete);
    }

    // Each scan is budgeted, so a large field is cleared across several scans.
    {
        FInterwaveSweep Sweep = MakeSweep(0.0);
        Sweep.Begin(1, 0.0, Field);
        TArray<FInterwaveCandidate> Wrecks;
        for (int32 Index = 0; Index < 5; ++Index)
        {
            Wrecks.Add(MakeWreck(*FString::Printf(TEXT("wreck%d"), Index), -900.0 + 10.0 * Index));
        }
        const FInterwaveSweepFrame First = Sweep.Tick(0.5, Wrecks);
        TestEqual(TEXT("The first scan respects the budget"), First.RetiredGroups, 2);
        TestEqual(TEXT("Three wrecks are pending"), First.PendingGroups, 3);
        DropRetired(Wrecks, First);
        const FInterwaveSweepFrame Second = Sweep.Tick(1.0, Wrecks);
        TestEqual(TEXT("The next scan takes another pair"), Second.RetiredGroups, 2);
        TestEqual(TEXT("One wreck is pending"), Second.PendingGroups, 1);
        DropRetired(Wrecks, Second);
        const FInterwaveSweepFrame Third = Sweep.Tick(1.5, Wrecks);
        TestEqual(TEXT("The last wreck retires"), Third.RetiredGroups, 1);
    }

    // Nothing is taken before the shared fragment display period elapses.
    {
        FInterwaveSweep Sweep = MakeSweep(1.0);
        Sweep.Begin(1, 0.0, Field);
        TArray<FInterwaveCandidate> Wrecks;
        Wrecks.Add(MakeWreck(TEXT("fresh"), -900.0));
        TestEqual(TEXT("A fresh wreck keeps its display period"), Sweep.Tick(0.5, Wrecks).RetiredGroups, 0);
        TestEqual(TEXT("Half the period is not enough"), Sweep.Tick(1.0, Wrecks).RetiredGroups, 0);
        TestEqual(TEXT("The sweep stays active while a wreck is pending"), Sweep.GetPendingGroups(), 1);
        const FInterwaveSweepFrame Taken = Sweep.Tick(1.6, Wrecks);
        TestEqual(TEXT("The wreck retires once the period ends"), Taken.RetiredGroups, 1);
        TestTrue(TEXT("The band has crossed by then"), Taken.Progress >= 0.5f);
    }

    // A candidate that still owes fragment lifetime is held back until it clears.
    {
        FInterwaveSweep Sweep = MakeSweep(0.0);
        Sweep.Begin(1, 0.0, Field);
        TArray<FInterwaveCandidate> Wrecks;
        FInterwaveCandidate Owing = MakeWreck(TEXT("owing"), -900.0);
        Owing.RemainingLifetimeSeconds = 2.0;
        Wrecks.Add(Owing);
        TestEqual(TEXT("A candidate that still owes lifetime is skipped"), Sweep.Tick(0.5, Wrecks).RetiredGroups, 0);
        Wrecks[0].RemainingLifetimeSeconds = 0.0;
        TestEqual(TEXT("The same candidate retires afterwards"), Sweep.Tick(1.0, Wrecks).RetiredGroups, 1);
    }

    // Friendly and protected groups never enter the field.
    {
        FInterwaveSweep Sweep = MakeSweep(0.0);
        Sweep.Begin(1, 0.0, Field);
        TArray<FInterwaveCandidate> Wrecks;
        FInterwaveCandidate Friendly = MakeWreck(TEXT("friendly"), -900.0);
        Friendly.bEnemyWreck = false;
        Friendly.bProtected = true;
        Wrecks.Add(Friendly);
        FInterwaveCandidate Building = MakeWreck(TEXT("building"), -900.0);
        Building.bProtected = true;
        Wrecks.Add(Building);
        Wrecks.Add(MakeWreck(TEXT("empty"), -900.0, 0));
        const FInterwaveSweepFrame Frame = Sweep.Tick(0.5, Wrecks);
        TestEqual(TEXT("Protected groups are never recycled"), Frame.RetiredGroups, 0);
        TestEqual(TEXT("Protected groups are not pending either"), Frame.PendingGroups, 0);
    }

    // The sweep closes only after the band crossed the area and nothing is pending.
    {
        FInterwaveSweep Sweep = MakeSweep(0.0);
        Sweep.Begin(1, 0.0, Field);
        TArray<FInterwaveCandidate> Wrecks;
        Wrecks.Add(MakeWreck(TEXT("late"), 900.0));
        const FInterwaveSweepFrame MidPass = Sweep.Tick(1.0, Wrecks);
        TestEqual(TEXT("The ahead wreck waits for the band"), MidPass.RetiredGroups, 0);
        TestFalse(TEXT("An empty field mid-pass is not complete"), MidPass.bComplete);
        const FInterwaveSweepFrame Passed = Sweep.Tick(2.0, Wrecks);
        TestTrue(TEXT("The band reached the far edge"), Passed.bComplete);
        TestEqual(TEXT("The last wreck retires"), Passed.RetiredGroups, 1);
        TestFalse(TEXT("A completed sweep is inactive"), Sweep.IsActive());
    }

    // An empty field completes as soon as the band finishes its single pass.
    {
        FInterwaveSweep Sweep = MakeSweep(0.0);
        Sweep.Begin(7, 0.0, Field);
        TestTrue(TEXT("The sweep owns retirement while active"), Sweep.OwnsRetirement());
        const FInterwaveSweepFrame Frame = Sweep.Tick(2.0, {});
        TestTrue(TEXT("Nothing to do still completes"), Frame.bComplete);
        TestFalse(TEXT("A finished sweep no longer owns retirement"), Sweep.OwnsRetirement());
    }
    return true;
}
#endif
