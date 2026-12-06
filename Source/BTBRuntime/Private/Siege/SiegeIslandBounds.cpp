// Ports the source ring placement and recovery test as pure geometry.
#include "Siege/SiegeIslandBounds.h"

namespace BTB::Siege
{
FVector FIslandBounds::SpawnPositionCm(double AngleRad, double DesiredRadiusCm) const
{
    const FVector Direction(FMath::Cos(AngleRad), FMath::Sin(AngleRad), 0.0);
    // The source divides by the absolute direction component, then picks the tighter of the three
    // limits. A tiny guard keeps an axis-aligned angle finite instead of dividing by zero.
    const auto Limit = [](double Half, double Margin, double Component)
    {
        return (Half - Margin) / FMath::Max(0.001, FMath::Abs(Component));
    };
    const double LimitX = Limit(HalfCm.X, SpawnMarginCm, Direction.X);
    const double LimitY = Limit(HalfCm.Y, SpawnMarginCm, Direction.Y);
    const double Radius = FMath::Max(static_cast<double>(SpawnMarginCm),
        FMath::Min(DesiredRadiusCm, FMath::Min(LimitX, LimitY)));
    return CenterCm + Direction * Radius + FVector(0.0, 0.0, SpawnHeightCm);
}

bool FIslandBounds::BeyondRecovery(const FVector& LocationCm) const
{
    if (!IsValid())
    {
        return false;
    }
    const FVector Delta = LocationCm - CenterCm;
    return Delta.Z < -VoidDistanceCm || FMath::Abs(Delta.X) > HalfCm.X + RecoveryMarginCm ||
        FMath::Abs(Delta.Y) > HalfCm.Y + RecoveryMarginCm;
}
}
