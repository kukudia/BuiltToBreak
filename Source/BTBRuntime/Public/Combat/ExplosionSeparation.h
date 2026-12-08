// Evaluates the authored blast rule for an eligible part before the connector graph is cut.
#pragma once

#include "Design/DesignStore.h"
#include "Templates/Function.h"

namespace BTB::Combat
{
inline bool ShouldSeparatePart(const Design::FDesignExplosionDefinition& Explosion, double DistanceSquaredCm,
    TFunctionRef<float()> Sample)
{
    // Use the part origin and include the sphere boundary, as in the Unity source.
    return Explosion.bEnabled && Explosion.RadiusCm > 0.0f && FMath::IsFinite(Explosion.RadiusCm) &&
        DistanceSquaredCm <= FMath::Square(static_cast<double>(Explosion.RadiusCm)) &&
        Explosion.DisconnectProbability > 0.0f &&
        (Explosion.DisconnectProbability >= 1.0f || Sample() < Explosion.DisconnectProbability);
}
}
