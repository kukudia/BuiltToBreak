// Ports the decision layer of Unity's NavigationObstacleQuery: hull sweep, deepest penetration escape,
// conservative saturation handling and recovery once the path is clear. Engine traces live in the adapter.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Nav
{
struct BTBRUNTIME_API FNavigationObstacle
{
    int32 Id = INDEX_NONE;
    FBox BoundsCm = FBox(ForceInit);
    // Static obstacles block; dynamic traffic can be ignored by the caller before it reaches this layer.
    bool bBlocksNavigation = true;
};

struct BTBRUNTIME_API FNavigationHit
{
    bool bHit = false;
    bool bSaturated = false;
    int32 ObstacleId = INDEX_NONE;
    float DistanceCm = 0.0f;
    FVector PointCm = FVector::ZeroVector;
};

struct BTBRUNTIME_API FNavigationEscape
{
    bool bBlocked = false;
    bool bSaturated = false;
    FVector Direction = FVector::ZeroVector;
    float PenetrationCm = 0.0f;
    int32 ObstacleId = INDEX_NONE;
};

class BTBRUNTIME_API FNavigationQuery
{
public:
    // Sweeps the hull bounds along Direction. Returns the nearest blocking obstacle inside RangeCm.
    static FNavigationHit SweepHull(const FBox& HullBounds, const FVector& Direction, float RangeCm,
        TConstArrayView<FNavigationObstacle> Obstacles, int32 MaxCandidates = 32);

    // Finds the deepest horizontal separation direction. Saturation is reported conservatively as blocked.
    static FNavigationEscape ComputeEscape(const FBox& HullBounds, TConstArrayView<FNavigationObstacle> Obstacles,
        float ClearanceCm, int32 MaxCandidates = 32);

    // True when the desired travel direction points into the obstacle that produced the escape.
    static bool ShouldBlock(const FNavigationEscape& Escape, const FVector& DesiredDirection, float MinDot = -0.1f);
};
}
