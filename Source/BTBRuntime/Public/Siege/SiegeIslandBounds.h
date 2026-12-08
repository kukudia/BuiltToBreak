// Shared finite-island boundaries. The source keeps attacker spawns inside the rim and retires units
// that leave the playable area, so both the island actor and automation read the same math.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Siege
{
struct BTBRUNTIME_API FIslandBounds
{
    // Playable surface centre in world centimetres and the half extents on the two horizontal axes.
    FVector CenterCm = FVector::ZeroVector;
    FVector2D HalfCm = FVector2D::ZeroVector;
    // Source defaults: a unit 80 m below the surface, or 200 m across the rim, is out of recovery.
    float VoidDistanceCm = 8000.0f;
    float RecoveryMarginCm = 20000.0f;
    // The source keeps the spawn ring 12 m clear of the rim and spawns 14 m above the surface.
    float SpawnMarginCm = 1200.0f;
    float SpawnHeightCm = 1400.0f;

    bool IsValid() const
    {
        return FMath::IsFinite(HalfCm.X) && FMath::IsFinite(HalfCm.Y) && HalfCm.X > 0.0 && HalfCm.Y > 0.0;
    }

    // Clamps the requested ring radius to the island and returns the world spawn point.
    FVector SpawnPositionCm(double AngleRad, double DesiredRadiusCm) const;
    // True once a unit drops below the island depth or drifts past the lateral slack.
    bool BeyondRecovery(const FVector& LocationCm) const;
};
}
