// Covers the siege deadlines: preparation, battle limit, recovery limit and per-ship stall detection.
#include "Siege/PhaseClock.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Siege;

namespace
{
FPhaseShip MakeShip(int32 Id, const FVector& PositionCm, bool bAlive = true, bool bGuided = true)
{
    FPhaseShip Ship;
    Ship.Id = Id;
    Ship.bAlive = bAlive;
    Ship.bGuided = bGuided;
    Ship.PositionCm = PositionCm;
    return Ship;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegePhaseClockTest, "BTB.Siege.PhaseClock",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegePhaseClockTest::RunTest(const FString& Parameters)
{
    TArray<FPhaseFailure> Failures;
    const TArray<FPhaseShip> NoShips;

    FPhaseClock Clock;
    Clock.BeginBattle(3.0);
    TestEqual(TEXT("Battle starts with the authored limit"), Clock.GetRemainingSeconds(), 180.0, 1e-6);
    TestEqual(TEXT("Preparation is tracked separately"), Clock.GetPreparationRemainingSeconds(), 3.0, 1e-6);
    TestTrue(TEXT("Battle is active"), Clock.IsActive());

    TestFalse(TEXT("Early ticks do not end the battle"), Clock.Tick(EPhase::Battle, 1.0, NoShips, Failures));
    TestEqual(TEXT("Preparation absorbs the tick"), Clock.GetPreparationRemainingSeconds(), 2.0, 1e-6);
    TestEqual(TEXT("The battle limit does not move during preparation"), Clock.GetRemainingSeconds(), 180.0, 1e-6);
    TestFalse(TEXT("The tick after preparation advances the limit"), Clock.Tick(EPhase::Battle, 5.0, NoShips, Failures));
    TestEqual(TEXT("Preparation is consumed first"), Clock.GetPreparationRemainingSeconds(), 0.0, 1e-6);
    TestEqual(TEXT("Only the excess counts against the battle limit"), Clock.GetRemainingSeconds(), 177.0, 1e-6);
    TestFalse(TEXT("Paused time does not advance"), Clock.Tick(EPhase::Battle, 0.0, NoShips, Failures));
    TestEqual(TEXT("Paused time keeps the limit"), Clock.GetRemainingSeconds(), 177.0, 1e-6);

    // Battle deadline.
    FPhaseClock Limited(FPhaseClockSettings{10.0f, 60.0f, 15.0f, 200.0f});
    Limited.BeginBattle(0.0);
    TestFalse(TEXT("The battle survives inside its limit"), Limited.Tick(EPhase::Battle, 9.0, NoShips, Failures));
    TestEqual(TEXT("The battle counts down"), Limited.GetRemainingSeconds(), 1.0, 1e-6);
    TestTrue(TEXT("The battle limit reports expiry"), Limited.Tick(EPhase::Battle, 1.0, NoShips, Failures));
    TestEqual(TEXT("The limit clamps at zero"), Limited.GetRemainingSeconds(), 0.0, 1e-6);

    // Phase changes reset the deadlines and drop per-ship progress.
    Failures.Reset();
    TestFalse(TEXT("An untimed phase is inactive"), Clock.Tick(EPhase::Intermission, 5.0, NoShips, Failures));
    TestFalse(TEXT("Intermission has no active deadline"), Clock.IsActive());
    TestEqual(TEXT("Intermission clears the remaining time"), Clock.GetRemainingSeconds(), 0.0, 1e-6);
    TestFalse(TEXT("Returning starts a fresh deadline"), Clock.Tick(EPhase::Returning, 1.0, NoShips, Failures));
    TestTrue(TEXT("Returning is active"), Clock.IsActive());
    TestEqual(TEXT("Returning uses the authored recovery limit"), Clock.GetRemainingSeconds(), 59.0, 1e-6);

    // Recovery deadline: a fleet-wide failure without a ship id.
    FPhaseClock Recovery(FPhaseClockSettings{180.0f, 10.0f, 15.0f, 200.0f});
    Recovery.BeginBattle(0.0);
    Recovery.Tick(EPhase::Returning, 10.0, NoShips, Failures);
    TestEqual(TEXT("Recovery expiry reports one failure"), Failures.Num(), 1);
    if (Failures.Num() == 1)
    {
        TestEqual(TEXT("Recovery expiry has no ship"), Failures[0].ShipId, INDEX_NONE);
        TestTrue(TEXT("Recovery expiry reason"), Failures[0].Reason == EFailureReason::RecoveryTimeLimit);
    }

    // Stall detection counts only guided living ships and resets on significant movement.
    FPhaseClock Stall(FPhaseClockSettings{180.0f, 60.0f, 15.0f, 200.0f});
    Stall.BeginBattle(0.0);
    TArray<FPhaseShip> Ships{MakeShip(7, FVector::ZeroVector)};
    Failures.Reset();
    Stall.Tick(EPhase::Returning, 5.0, Ships, Failures);
    TestEqual(TEXT("Stall time counts against the remaining window"), Stall.GetStallRemainingSeconds(), 10.0, 1e-6);
    TestTrue(TEXT("No stall failure before the limit"), Failures.IsEmpty());
    Failures.Reset();
    Stall.Tick(EPhase::Returning, 5.0, Ships, Failures);
    TestEqual(TEXT("Halfway to the stall limit"), Stall.GetStallRemainingSeconds(), 5.0, 1e-6);
    Failures.Reset();
    Stall.Tick(EPhase::Returning, 5.0, Ships, Failures);
    TestEqual(TEXT("A stalled ship reports one failure"), Failures.Num(), 1);
    if (Failures.Num() == 1)
    {
        TestEqual(TEXT("The stalled ship is identified"), Failures[0].ShipId, 7);
        TestTrue(TEXT("The failure is a stall"), Failures[0].Reason == EFailureReason::RecoveryStalled);
    }
    TestEqual(TEXT("A removed ship restores the full stall window"), Stall.GetStallRemainingSeconds(), 15.0, 1e-6);

    FPhaseClock Moving(FPhaseClockSettings{180.0f, 60.0f, 15.0f, 200.0f});
    Moving.BeginBattle(0.0);
    TArray<FPhaseShip> MovingShips{MakeShip(1, FVector::ZeroVector)};
    Moving.Tick(EPhase::Returning, 5.0, MovingShips, Failures);
    MovingShips[0].PositionCm = FVector(199, 0, 0);
    Moving.Tick(EPhase::Returning, 5.0, MovingShips, Failures);
    TestEqual(TEXT("Movement under the threshold does not reset"), Moving.GetStallRemainingSeconds(), 5.0, 1e-6);
    MovingShips[0].PositionCm = FVector(399, 0, 0);
    Moving.Tick(EPhase::Returning, 5.0, MovingShips, Failures);
    TestEqual(TEXT("Movement past the threshold resets the stall"), Moving.GetStallRemainingSeconds(), 15.0, 1e-6);

    FPhaseClock Skipping(FPhaseClockSettings{180.0f, 60.0f, 15.0f, 200.0f});
    Skipping.BeginBattle(0.0);
    TArray<FPhaseShip> DeadShips{MakeShip(9, FVector::ZeroVector, false, true),
        MakeShip(10, FVector::ZeroVector, true, false)};
    Failures.Reset();
    Skipping.Tick(EPhase::Returning, 30.0, DeadShips, Failures);
    TestTrue(TEXT("Dead and unguided ships never stall"), Failures.IsEmpty());
    TestEqual(TEXT("Skipped ships keep the full stall window"), Skipping.GetStallRemainingSeconds(), 15.0, 1e-6);

    // Two ships: the reported window follows the most idle ship.
    FPhaseClock Pair(FPhaseClockSettings{180.0f, 60.0f, 15.0f, 200.0f});
    Pair.BeginBattle(0.0);
    TArray<FPhaseShip> PairShips{MakeShip(1, FVector::ZeroVector), MakeShip(2, FVector(1000, 0, 0))};
    Pair.Tick(EPhase::Returning, 4.0, PairShips, Failures);
    PairShips[1].PositionCm = FVector(1500, 0, 0);
    Failures.Reset();
    Pair.Tick(EPhase::Returning, 4.0, PairShips, Failures);
    TestTrue(TEXT("No failure while both ships recover"), Failures.IsEmpty());
    TestEqual(TEXT("The smallest remaining window is reported"), Pair.GetStallRemainingSeconds(), 7.0, 1e-6);

    // BeginBattle clears progress and restarts the preparation window.
    Pair.BeginBattle(2.0);
    TestEqual(TEXT("BeginBattle restarts preparation"), Pair.GetPreparationRemainingSeconds(), 2.0, 1e-6);
    TestEqual(TEXT("BeginBattle restarts the battle limit"), Pair.GetRemainingSeconds(), 180.0, 1e-6);
    TestEqual(TEXT("BeginBattle restores the stall window"), Pair.GetStallRemainingSeconds(), 15.0, 1e-6);
    Pair.Reset();
    TestFalse(TEXT("Reset leaves no active phase"), Pair.IsActive());
    TestTrue(TEXT("Reset observes deployment"), Pair.GetObservedPhase() == EPhase::Deployment);
    return true;
}
#endif
