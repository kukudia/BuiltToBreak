// Ports Unity's SiegePhaseClock: battle/return deadlines and per-ship recovery stall detection.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Siege
{
// Unity SiegePhase. Returning owns the recovery deadline; only Battle and Returning are timed.
enum class EPhase : uint8
{
    Deployment = 0,
    Battle,
    Intermission,
    Defeat,
    Returning,
};

struct FPhaseClockSettings
{
    float BattleSeconds = 180.0f;
    float ReturnSeconds = 60.0f;
    float StalledSeconds = 15.0f;
    // Unity stores meters; the runtime compares UE centimeter positions.
    float SignificantMovementCm = 200.0f;
};

// One guided ship as the clock sees it. Dead or unguided entries are skipped without clearing their progress.
struct FPhaseShip
{
    int32 Id = INDEX_NONE;
    bool bAlive = true;
    bool bGuided = true;
    FVector PositionCm = FVector::ZeroVector;
};

enum class EFailureReason : uint8
{
    RecoveryTimeLimit = 0,
    RecoveryStalled,
};

// ShipId INDEX_NONE means the whole return phase failed.
struct FPhaseFailure
{
    int32 ShipId = INDEX_NONE;
    EFailureReason Reason = EFailureReason::RecoveryTimeLimit;
};

class BTBRUNTIME_API FPhaseClock
{
public:
    explicit FPhaseClock(const FPhaseClockSettings& InSettings = {});

    // Starts the battle timer; PreparationSeconds is consumed before the battle deadline counts down.
    void BeginBattle(double PreparationSeconds);
    void Reset();

    // Advances the clock. Returns true when the battle deadline expired on this call.
    // Recovery failures are appended to OutFailures; callers clear the array before the call.
    bool Tick(EPhase Phase, double DeltaSeconds, TConstArrayView<FPhaseShip> Ships,
        TArray<FPhaseFailure>& OutFailures);

    EPhase GetObservedPhase() const { return Observed; }
    double GetRemainingSeconds() const { return Remaining; }
    double GetPreparationRemainingSeconds() const { return PreparationRemaining; }
    double GetStallRemainingSeconds() const { return StallRemaining; }
    bool IsActive() const { return Observed == EPhase::Battle || Observed == EPhase::Returning; }
    const FPhaseClockSettings& GetSettings() const { return Settings; }

private:
    struct FProgress
    {
        FVector AnchorCm = FVector::ZeroVector;
        double IdleSeconds = 0.0;
    };

    FPhaseClockSettings Settings;
    EPhase Observed = EPhase::Deployment;
    double Remaining = 0.0;
    double PreparationRemaining = 0.0;
    double StallRemaining = 0.0;
    TMap<int32, FProgress> Progress;
};
}
