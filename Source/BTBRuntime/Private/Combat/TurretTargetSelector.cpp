#include "Combat/TurretTargetSelector.h"

namespace BTB::Combat
{
namespace
{
// Unity probes the cockpit/center plus three of the six hull samples (TurretTargetSelector.ProbeCount).
constexpr int32 HullProbeCount = 6;
constexpr int32 ProbeCount = 4;

FVector HullSample(const FBox& Bounds, int32 Side)
{
    const FVector Center = Bounds.GetCenter();
    const FVector Extent = Bounds.GetExtent();
    switch (Side % HullProbeCount)
    {
    case 0: return Center + FVector(Extent.X, 0.0, 0.0);
    case 1: return Center - FVector(Extent.X, 0.0, 0.0);
    case 2: return Center + FVector(0.0, Extent.Y, 0.0);
    case 3: return Center - FVector(0.0, Extent.Y, 0.0);
    case 4: return Center + FVector(0.0, 0.0, Extent.Z);
    default: return Center - FVector(0.0, 0.0, Extent.Z);
    }
}

float DistanceSquaredToBounds(const FBox& Bounds, const FVector& Point)
{
    const FVector Closest = FVector(
        FMath::Clamp(Point.X, Bounds.Min.X, Bounds.Max.X),
        FMath::Clamp(Point.Y, Bounds.Min.Y, Bounds.Max.Y),
        FMath::Clamp(Point.Z, Bounds.Min.Z, Bounds.Max.Z));
    return FVector::DistSquared(Point, Closest);
}
}

FTurretSearchResult FTurretTargetSelector::FindNearest(TConstArrayView<FTurretCandidate> Candidates,
    int32 OwnerUnitId, const FVector& OriginCm, float RangeCm, bool bPrioritizeCockpit,
    const FTurretVisibility& Visibility)
{
    FTurretSearchResult Result;
    if (RangeCm <= 0.0f)
    {
        return Result;
    }

    const int32 StartPhase = Phase;
    Phase = (Phase + 1) % HullProbeCount;
    const float RangeSquared = FMath::Square(RangeCm);
    float BestDistanceSquared = TNumericLimits<float>::Max();

    for (const FTurretCandidate& Candidate : Candidates)
    {
        if (Candidate.UnitId == OwnerUnitId || Candidate.UnitId == INDEX_NONE || !Candidate.bOperational)
        {
            continue;
        }
        if (!Candidate.BoundsCm.IsValid)
        {
            continue;
        }
        // Bounds lower bound: skip without a trace when the whole target is out of range.
        if (DistanceSquaredToBounds(Candidate.BoundsCm, OriginCm) > RangeSquared)
        {
            continue;
        }

        for (int32 ProbeIndex = 0; ProbeIndex < ProbeCount; ++ProbeIndex)
        {
            FVector Point;
            if (ProbeIndex == 0)
            {
                Point = bPrioritizeCockpit && Candidate.bHasCockpit
                    ? Candidate.CockpitCm
                    : Candidate.BoundsCm.GetCenter();
            }
            else if (Candidate.bHasHullPoints)
            {
                Point = Candidate.HullPointsCm[(StartPhase + ProbeIndex - 1) % HullProbeCount];
            }
            else
            {
                Point = HullSample(Candidate.BoundsCm, (StartPhase + ProbeIndex - 1) % HullProbeCount);
            }

            if (FVector::DistSquared(OriginCm, Point) > RangeSquared)
            {
                continue;
            }

            ++Result.Probes;
            FVector Surface = Point;
            if (!Visibility(OriginCm, Point, Surface))
            {
                continue;
            }

            const float SurfaceDistanceSquared = FVector::DistSquared(OriginCm, Surface);
            if (SurfaceDistanceSquared < BestDistanceSquared)
            {
                BestDistanceSquared = SurfaceDistanceSquared;
                Result.UnitId = Candidate.UnitId;
                Result.SurfacePointCm = Surface;
                Result.DistanceCm = FMath::Sqrt(SurfaceDistanceSquared);
            }
            // The foremost visible sample on this target is enough; do not spend more probes.
            break;
        }
    }

    return Result;
}

void FTurretSearchScheduler::Reset()
{
    CurrentFrame = -1;
    Remaining = 0;
    Waiting.Reset();
    Granted.Reset();
}

void FTurretSearchScheduler::BeginFrame(int32 FrameNumber)
{
    if (FrameNumber == CurrentFrame)
    {
        return;
    }
    CurrentFrame = FrameNumber;
    Remaining = SearchesPerFrame;
    Granted.Reset();
    // The source drains the FIFO at the start of a new frame before new requests.
    while (Remaining > 0 && !Waiting.IsEmpty())
    {
        Granted.Add(Waiting[0]);
        Waiting.RemoveAt(0);
        --Remaining;
    }
}

bool FTurretSearchScheduler::TrySchedule(int32 FrameNumber, int32 TurretId)
{
    BeginFrame(FrameNumber);

    const int32 GrantedIndex = Granted.IndexOfByKey(TurretId);
    if (GrantedIndex != INDEX_NONE)
    {
        Granted.RemoveAt(GrantedIndex);
        return true;
    }

    if (Remaining > 0)
    {
        --Remaining;
        return true;
    }

    if (!Waiting.Contains(TurretId))
    {
        Waiting.Add(TurretId);
    }
    return false;
}
}
