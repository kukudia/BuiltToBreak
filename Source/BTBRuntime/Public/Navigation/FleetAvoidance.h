// Reciprocal horizontal passing for autonomous hulls. Ports the Unity fleet snapshot loop and the
// agent-only part of RVO2's ORCA solver; static obstacles stay with the existing flight path.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Nav
{
// One hull submitted for passing. Heights are absolute Z in world centimeters, the plane is world X/Y.
struct FFleetAvoidanceSample
{
    int32 Id = INDEX_NONE;
    FVector2D PositionCm = FVector2D::ZeroVector;
    FVector2D ActualVelocityCmPerSec = FVector2D::ZeroVector;
    FVector2D DesiredVelocityCmPerSec = FVector2D::ZeroVector;
    double MinHeightCm = 0.0;
    double MaxHeightCm = 0.0;
    double VerticalSpeedCmPerSec = 0.0;
    double RadiusCm = 0.0;
    int32 SceneId = 0;
};

struct FFleetAvoidanceStats
{
    // Cumulative since Reset, matching the source's PairCount/CorrectionCount telemetry.
    int32 PairCount = 0;
    int32 CorrectionCount = 0;
    int32 SolveCount = 0;
    int32 SampleCount = 0;
    double LastSolveMilliseconds = 0.0;
};

// Agent-only ORCA velocity solver. Neighbors are inserted by distance up to the configured limit,
// then Solve builds the velocity constraints and returns the new velocity.
class BTBRUNTIME_API FFleetOrcaAgent
{
public:
    void Prepare(const FVector2D& InPosition, const FVector2D& InVelocity, double InRadius,
        double InMaxSpeed, double InTimeHorizon, int32 InMaxNeighbors, double InTimeStep);
    void AddNeighbor(const FFleetOrcaAgent& Other);
    FVector2D Solve(const FVector2D& PreferredVelocity);

    int32 GetNeighborCount() const { return Neighbors.Num(); }

private:
    struct FLine
    {
        FVector2D Point = FVector2D::ZeroVector;
        FVector2D Direction = FVector2D::ZeroVector;
    };

    bool LinearProgram1(TConstArrayView<FLine> Lines, int32 LineIndex, double Radius,
        const FVector2D& OptVelocity, bool bDirectionOpt, FVector2D& Result) const;
    int32 LinearProgram2(TConstArrayView<FLine> Lines, double Radius, const FVector2D& OptVelocity,
        bool bDirectionOpt, FVector2D& Result) const;
    void LinearProgram3(TConstArrayView<FLine> Lines, int32 NumObstacleLines, int32 BeginLine,
        double Radius, FVector2D& Result) const;

    FVector2D Position = FVector2D::ZeroVector;
    FVector2D Velocity = FVector2D::ZeroVector;
    FVector2D PreferredVelocity = FVector2D::ZeroVector;
    double Radius = 0.0;
    double MaxSpeed = 0.0;
    double TimeHorizon = 2.5;
    double TimeStep = 0.1;
    int32 MaxNeighbors = 8;
    double NeighborRangeSquared = 0.0;
    FVector2D NewVelocity = FVector2D::ZeroVector;
    TArray<TPair<double, const FFleetOrcaAgent*>> Neighbors;
    TArray<FLine> Lines;
};

// Fleet-level snapshot scheduler. Evaluate() must be called once per hull per frame with the same
// world clock; the solver refreshes all constraints every IntervalSeconds using the previous samples.
class BTBRUNTIME_API FFleetAvoidance
{
public:
    static constexpr double IntervalSeconds = 0.1;
    static constexpr double HorizonSeconds = 2.5;
    static constexpr int32 NeighborLimit = 8;

    void Reset();
    void SetEnabled(bool bInEnabled) { bEnabled = bInEnabled; }
    bool IsEnabled() const { return bEnabled; }

    // Returns the horizontal velocity to fly. The vertical component stays with the caller.
    FVector2D Evaluate(double NowSeconds, double FixedDeltaSeconds, const FFleetAvoidanceSample& Sample);
    void Remove(int32 Id);

    const FFleetAvoidanceStats& GetStats() const { return Stats; }

private:
    struct FSample
    {
        FVector2D Position = FVector2D::ZeroVector;
        FVector2D Actual = FVector2D::ZeroVector;
        FVector2D Desired = FVector2D::ZeroVector;
        FVector2D SolvedFrom = FVector2D::ZeroVector;
        FVector2D Correction = FVector2D::ZeroVector;
        double MinHeightCm = 0.0;
        double MaxHeightCm = 0.0;
        double VerticalSpeedCmPerSec = 0.0;
        double RadiusCm = 0.0;
        double Time = 0.0;
        int32 SceneId = 0;
        bool bHeadOn = false;
        bool bHasNeighbor = false;
        FFleetOrcaAgent Agent;
    };

    void Solve(double NowSeconds, double FixedDeltaSeconds);
    static bool Threatens(const FSample& A, const FSample& B, const FVector2D& Delta,
        const FVector2D& Closing, double ClearanceCm);

    TMap<int32, FSample> Fleet;
    double NextSolveAt = 0.0;
    bool bEnabled = true;
    FFleetAvoidanceStats Stats;
};

// Equivalent to the source's -no-fleet-rvo command-line switch.
BTBRUNTIME_API bool IsFleetAvoidanceDisabledByCommandLine();
}
