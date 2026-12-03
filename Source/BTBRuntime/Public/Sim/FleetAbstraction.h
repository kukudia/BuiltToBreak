// M9 statistical fleet mode: a far, offscreen and non-interactive fleet advances by expected rates, then
// materializes with the same aggregate health/parts it would have had under the fixed-step formula.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Sim
{
struct BTBRUNTIME_API FAbstractShipState
{
    int32 Id = INDEX_NONE;
    FVector PositionCm = FVector::ZeroVector;
    FVector VelocityCmPerSec = FVector::ZeroVector;
    float Health = 0.0f;
    float MaxHealth = 0.0f;
    int32 AliveParts = 0;
    int32 TotalParts = 0;
};

struct BTBRUNTIME_API FFleetAbstractionSettings
{
    // Hysteresis: abstract beyond Enter, resume below Exit. Both are distances from the local player.
    float EnterDistanceCm = 60000.0f;
    float ExitDistanceCm = 30000.0f;
    // The far path advances at a low rate; the integration formula is shared with the full path.
    float StepSeconds = 0.2f;
};

class BTBRUNTIME_API FFleetAbstraction
{
public:
    void Configure(const FFleetAbstractionSettings& InSettings);
    const FFleetAbstractionSettings& GetSettings() const { return Settings; }

    // M9 is only legal for far, offscreen fleets without player/near-field interaction.
    bool ShouldAbstract(float DistanceCm, bool bOffscreen, bool bInteractive) const;
    bool ShouldResume(float DistanceCm, bool bOffscreen, bool bInteractive) const;

    void SetShips(TArray<FAbstractShipState> InShips);
    const TArray<FAbstractShipState>& GetShips() const { return Ships; }

    // Applies shared-rate integration. Deterministic for the same initial state, delta and damage rate.
    void Advance(float DeltaSeconds, float DamagePerSecond);
    // Time-skip catch-up; steps at StepSeconds with the final partial step preserved.
    void AdvanceTimeSkip(float Seconds, float DamagePerSecond);

    int64 GetStepCount() const { return StepCount; }
    float GetHealthFraction() const;
    int32 GetAliveParts() const;
    bool IsEmpty() const { return Ships.IsEmpty(); }

private:
    FFleetAbstractionSettings Settings;
    TArray<FAbstractShipState> Ships;
    int64 StepCount = 0;
};

// Reference full-step integration used by the consistency test and world-side materialization checks.
BTBRUNTIME_API float IntegrateHealth(float Health, float DamagePerSecond, float DeltaSeconds);
}
