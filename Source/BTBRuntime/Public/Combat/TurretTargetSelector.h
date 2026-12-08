// Ports Unity's turret target search: nearest visible enemy, cockpit priority, six hull probes and a
// per-frame search budget with FIFO fairness.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Combat
{
// A hostile unit as the pure selector sees it. Bounds and cockpit are world-space. HullPointsCm holds
// the six source hull samples (outermost module centre per +/- axis, in world space).
struct BTBRUNTIME_API FTurretCandidate
{
    int32 UnitId = INDEX_NONE;
    FBox BoundsCm = FBox(ForceInit);
    FVector CockpitCm = FVector::ZeroVector;
    FVector HullPointsCm[6];
    bool bHasHullPoints = false;
    bool bHasCockpit = false;
    bool bOperational = true;
};

struct BTBRUNTIME_API FTurretSearchResult
{
    int32 UnitId = INDEX_NONE;
    FVector SurfacePointCm = FVector::ZeroVector;
    float DistanceCm = 0.0f;
    int32 Probes = 0;
};

// Returns true when the foremost hit along the ray belongs to the intended target. The adapter owns
// engine traces; the selector owns candidate order, range checks and the nearest-surface decision.
using FTurretVisibility = TFunctionRef<bool(const FVector& FromCm, const FVector& ToCm, FVector& OutSurfaceCm)>;

class BTBRUNTIME_API FTurretTargetSelector
{
public:
    explicit FTurretTargetSelector(int32 InTurretId = 0) : TurretId(InTurretId) {}

    // Probes the cockpit (or bounds center) first, then six hull faces rotating by phase.
    FTurretSearchResult FindNearest(TConstArrayView<FTurretCandidate> Candidates, int32 OwnerUnitId,
        const FVector& OriginCm, float RangeCm, bool bPrioritizeCockpit, const FTurretVisibility& Visibility);

    int32 GetTurretId() const { return TurretId; }
    int32 GetPhase() const { return Phase; }

private:
    int32 TurretId = 0;
    int32 Phase = 0;
};

// Unity TurretTargetSelector.TryScheduleSearch: at most 16 searches per render frame, FIFO for the rest.
class BTBRUNTIME_API FTurretSearchScheduler
{
public:
    static constexpr int32 SearchesPerFrame = 16;

    // Returns true when this turret may search now; false queues it for a later frame.
    bool TrySchedule(int32 FrameNumber, int32 TurretId);
    int32 GetPendingCount() const { return Waiting.Num(); }
    void Reset();

private:
    void BeginFrame(int32 FrameNumber);

    int32 CurrentFrame = -1;
    int32 Remaining = 0;
    TArray<int32> Waiting;
    TArray<int32> Granted;
};

// Fire cadence is independent from search cadence: a turret can hold a target and wait on cooldown.
class BTBRUNTIME_API FTurretCooldown
{
public:
    void SetIntervalSeconds(float Seconds) { IntervalSeconds = FMath::Max(0.0f, Seconds); }
    float GetIntervalSeconds() const { return IntervalSeconds; }
    bool CanFire(double NowSeconds) const { return NowSeconds >= NextFireSeconds; }
    void NotifyFired(double NowSeconds) { NextFireSeconds = NowSeconds + IntervalSeconds; }
    void Reset() { NextFireSeconds = 0.0; }
    double GetNextFireSeconds() const { return NextFireSeconds; }

private:
    float IntervalSeconds = 0.5f;
    double NextFireSeconds = 0.0;
};
}
