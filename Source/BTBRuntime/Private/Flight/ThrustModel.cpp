// Sums the thrust that can act along a requested direction, including power and alignment losses.
#include "Flight/ThrustModel.h"

namespace BTB::Flight
{
float FThrustModel::AvailableAcceleration(TConstArrayView<FThrustSource> Sources, const FVector& Direction,
    float Mass)
{
    float Force = 0.0f;
    for (const FThrustSource& Source : Sources)
    {
        if (!Source.bActive || !Source.bBelongsToUnit)
        {
            continue;
        }
        const float Available = FMath::Max(0.0f, Source.MaxThrust) *
            FMath::Clamp(Source.PowerSupplyEfficiency, 0.0f, 1.0f);
        if (Source.Kind == EThrusterKind::Universal && Source.bAlignsToDirection)
        {
            Force += Available;
        }
        else if (Source.Kind == EThrusterKind::Main || Source.Kind == EThrusterKind::Universal)
        {
            // A main thruster only pushes along its own forward axis; a fixed universal thruster also needs the
            // input direction to agree. Both factors are clamped to zero when facing away.
            const FVector InputAxis = Source.Kind == EThrusterKind::Main ? Source.ThrustAxis : Direction;
            const float Activation = FMath::Max(0.0f,
                static_cast<float>(FVector::DotProduct(InputAxis, Direction)));
            const float Projection = FMath::Max(0.0f,
                static_cast<float>(FVector::DotProduct(Source.NozzleAxis, Direction)));
            Force += Available * Activation * Projection;
        }
    }
    return Force / FMath::Max(0.01f, Mass);
}
}
