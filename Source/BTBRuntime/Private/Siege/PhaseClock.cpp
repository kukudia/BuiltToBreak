// Implements the siege deadlines and recovery stall rules without touching fleets, AI or UI.
#include "Siege/PhaseClock.h"

namespace BTB::Siege
{
FPhaseClock::FPhaseClock(const FPhaseClockSettings& InSettings)
    : Settings(InSettings)
{
}

void FPhaseClock::BeginBattle(double PreparationSeconds)
{
    Observed = EPhase::Battle;
    PreparationRemaining = FMath::Max(0.0, PreparationSeconds);
    Remaining = FMath::Max(1.0f, Settings.BattleSeconds);
    StallRemaining = FMath::Max(1.0f, Settings.StalledSeconds);
    Progress.Reset();
}

void FPhaseClock::Reset()
{
    Observed = EPhase::Deployment;
    Remaining = 0.0;
    PreparationRemaining = 0.0;
    StallRemaining = 0.0;
    Progress.Reset();
}

bool FPhaseClock::Tick(EPhase Phase, double DeltaSeconds, TConstArrayView<FPhaseShip> Ships,
    TArray<FPhaseFailure>& OutFailures)
{
    const double Delta = FMath::Max(0.0, DeltaSeconds);
    if (Phase != Observed)
    {
        Observed = Phase;
        Remaining = Phase == EPhase::Returning ? FMath::Max(1.0f, Settings.ReturnSeconds) : 0.0;
        PreparationRemaining = 0.0;
        Progress.Reset();
    }
    if (!IsActive())
    {
        return false;
    }

    // Preparation is free time: only the elapsed time beyond it counts against the deadline.
    const double PreparationStep = FMath::Min(Delta, PreparationRemaining);
    PreparationRemaining -= PreparationStep;
    Remaining = FMath::Max(0.0, Remaining - (Delta - PreparationStep));
    if (Remaining <= 0.0)
    {
        if (Phase == EPhase::Battle)
        {
            return true;
        }
        OutFailures.Add({INDEX_NONE, EFailureReason::RecoveryTimeLimit});
        return false;
    }

    StallRemaining = FMath::Max(1.0f, Settings.StalledSeconds);
    if (Phase != EPhase::Returning || Ships.IsEmpty())
    {
        return false;
    }

    const double SignificantSquared = FMath::Square(FMath::Max(0.0f, Settings.SignificantMovementCm));
    const double StallLimit = FMath::Max(1.0f, Settings.StalledSeconds);
    for (const FPhaseShip& Ship : Ships)
    {
        if (Ship.Id == INDEX_NONE || !Ship.bAlive || !Ship.bGuided)
        {
            continue;
        }
        FProgress* Sample = Progress.Find(Ship.Id);
        if (!Sample)
        {
            FProgress& Created = Progress.Add(Ship.Id);
            Created.AnchorCm = Ship.PositionCm;
            Sample = &Created;
        }
        if (FVector::DistSquared(Ship.PositionCm, Sample->AnchorCm) >= SignificantSquared)
        {
            Sample->AnchorCm = Ship.PositionCm;
            Sample->IdleSeconds = 0.0;
        }
        else
        {
            Sample->IdleSeconds += Delta;
        }

        if (Sample->IdleSeconds >= StallLimit)
        {
            OutFailures.Add({Ship.Id, EFailureReason::RecoveryStalled});
            Progress.Remove(Ship.Id);
            continue;
        }
        StallRemaining = FMath::Min(StallRemaining, StallLimit - Sample->IdleSeconds);
    }
    return false;
}
}
