#include "Navigation/NavigationQuery.h"

namespace BTB::Nav
{
namespace
{
// Slab test for a point moving through an AABB expanded by the hull extents.
bool SweepExpandedBox(const FBox& Expanded, const FVector& Origin, const FVector& Direction, float RangeCm,
    float& OutDistanceCm)
{
    float Enter = 0.0f;
    float Exit = RangeCm;
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        const double OriginAxis = Origin[Axis];
        const double DirectionAxis = Direction[Axis];
        const double Min = Expanded.Min[Axis];
        const double Max = Expanded.Max[Axis];
        if (FMath::IsNearlyZero(DirectionAxis))
        {
            if (OriginAxis < Min || OriginAxis > Max)
            {
                return false;
            }
            continue;
        }

        double Near = (Min - OriginAxis) / DirectionAxis;
        double Far = (Max - OriginAxis) / DirectionAxis;
        if (Near > Far)
        {
            Swap(Near, Far);
        }
        Enter = FMath::Max(Enter, static_cast<float>(Near));
        Exit = FMath::Min(Exit, static_cast<float>(Far));
        if (Enter > Exit)
        {
            return false;
        }
    }
    OutDistanceCm = FMath::Max(0.0f, Enter);
    return OutDistanceCm <= RangeCm;
}

bool IntersectsExpanded(const FBox& Expanded, const FBox& Hull)
{
    return Expanded.Min.X <= Hull.Max.X && Expanded.Max.X >= Hull.Min.X &&
        Expanded.Min.Y <= Hull.Max.Y && Expanded.Max.Y >= Hull.Min.Y &&
        Expanded.Min.Z <= Hull.Max.Z && Expanded.Max.Z >= Hull.Min.Z;
}
}

FNavigationHit FNavigationQuery::SweepHull(const FBox& HullBounds, const FVector& Direction, float RangeCm,
    TConstArrayView<FNavigationObstacle> Obstacles, int32 MaxCandidates)
{
    FNavigationHit Result;
    if (RangeCm <= 0.0f || Direction.IsNearlyZero())
    {
        return Result;
    }

    const FVector Unit = Direction.GetSafeNormal();
    const FVector Extent = HullBounds.GetExtent();
    const FVector Origin = HullBounds.GetCenter();
    float Nearest = TNumericLimits<float>::Max();
    int32 Considered = 0;

    for (const FNavigationObstacle& Obstacle : Obstacles)
    {
        if (!Obstacle.bBlocksNavigation || !Obstacle.BoundsCm.IsValid)
        {
            continue;
        }
        // A bounded candidate set is a conservative gate: report saturation instead of silently missing a wall.
        if (Considered >= MaxCandidates)
        {
            Result.bSaturated = true;
            break;
        }
        ++Considered;

        float Distance = 0.0f;
        const FBox Expanded = Obstacle.BoundsCm.ExpandBy(Extent);
        if (!SweepExpandedBox(Expanded, Origin, Unit, RangeCm, Distance))
        {
            continue;
        }
        if (Distance < Nearest || (Distance == Nearest && Obstacle.Id < Result.ObstacleId))
        {
            Nearest = Distance;
            Result.bHit = true;
            Result.ObstacleId = Obstacle.Id;
            Result.DistanceCm = Distance;
            Result.PointCm = Origin + Unit * Distance;
        }
    }
    return Result;
}

FNavigationEscape FNavigationQuery::ComputeEscape(const FBox& HullBounds, TConstArrayView<FNavigationObstacle> Obstacles,
    float ClearanceCm, int32 MaxCandidates)
{
    FNavigationEscape Result;
    const FVector HullCenter = HullBounds.GetCenter();
    const FVector Extent = HullBounds.GetExtent();
    float Deepest = 0.0f;
    int32 Considered = 0;

    for (const FNavigationObstacle& Obstacle : Obstacles)
    {
        if (!Obstacle.bBlocksNavigation || !Obstacle.BoundsCm.IsValid)
        {
            continue;
        }
        if (Considered >= MaxCandidates)
        {
            Result.bSaturated = true;
            // Saturation must not be mistaken for a clear path.
            if (!Result.bBlocked)
            {
                const FVector Away = HullCenter - Obstacle.BoundsCm.GetCenter();
                Result.bBlocked = true;
                Result.Direction = FVector(Away.X != 0.0 ? FMath::Sign(Away.X) : 1.0,
                    Away.Y != 0.0 ? FMath::Sign(Away.Y) : 0.0, 0.0).GetSafeNormal();
                Result.PenetrationCm = ClearanceCm;
                Result.ObstacleId = Obstacle.Id;
            }
            break;
        }
        ++Considered;

        const FBox Expanded = Obstacle.BoundsCm.ExpandBy(Extent);
        if (!IntersectsExpanded(Expanded, HullBounds))
        {
            continue;
        }

        // Horizontal push only; vertical overlap is resolved by hover control, not navigation.
        const float OverlapX = FMath::Min(HullBounds.Max.X, Expanded.Max.X) - FMath::Max(HullBounds.Min.X, Expanded.Min.X);
        const float OverlapY = FMath::Min(HullBounds.Max.Y, Expanded.Max.Y) - FMath::Max(HullBounds.Min.Y, Expanded.Min.Y);
        if (OverlapX <= 0.0f || OverlapY <= 0.0f)
        {
            continue;
        }

        FVector Direction;
        float Penetration;
        if (OverlapX <= OverlapY)
        {
            Direction = FVector(HullCenter.X >= Obstacle.BoundsCm.GetCenter().X ? 1.0 : -1.0, 0.0, 0.0);
            Penetration = OverlapX;
        }
        else
        {
            Direction = FVector(0.0, HullCenter.Y >= Obstacle.BoundsCm.GetCenter().Y ? 1.0 : -1.0, 0.0);
            Penetration = OverlapY;
        }
        Penetration -= ClearanceCm;

        if (Penetration > Deepest ||
            (Penetration == Deepest && Penetration > 0.0f && Obstacle.Id < Result.ObstacleId))
        {
            Deepest = Penetration;
            Result.bBlocked = Penetration > 0.0f;
            Result.Direction = Direction;
            Result.PenetrationCm = FMath::Max(0.0f, Penetration);
            Result.ObstacleId = Obstacle.Id;
        }
    }

    if (Result.bSaturated)
    {
        Result.bBlocked = true;
    }
    return Result;
}

bool FNavigationQuery::ShouldBlock(const FNavigationEscape& Escape, const FVector& DesiredDirection, float MinDot)
{
    if (!Escape.bBlocked || Escape.Direction.IsNearlyZero() || DesiredDirection.IsNearlyZero())
    {
        return false;
    }
    return FVector::DotProduct(DesiredDirection.GetSafeNormal(), Escape.Direction.GetSafeNormal()) < MinDot;
}
}
