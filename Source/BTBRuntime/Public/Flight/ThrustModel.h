// Exposes the six-direction thrust budget used by cruise control and AI propulsion.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Flight
{
// Mirrors the Unity thruster subclasses that contribute to cruise acceleration.
enum class EThrusterKind : uint8
{
    Hover = 0,
    Main,
    Universal,
};

// One owned thruster as the budget sees it. Axes are world-space unit vectors.
struct FThrustSource
{
    EThrusterKind Kind = EThrusterKind::Hover;
    // Unity thruster.transform.forward. Only main thrusters use it as the input axis.
    FVector ThrustAxis = FVector::ForwardVector;
    // Unity model.forward, or the transform axis when the prefab has no model.
    FVector NozzleAxis = FVector::ForwardVector;
    float MaxThrust = 0.0f;
    // Confirmed supply ratio; power loss keeps the thruster registered but removes its contribution.
    float PowerSupplyEfficiency = 0.0f;
    bool bActive = true;
    bool bBelongsToUnit = true;
    // Universal thrusters that steer their nozzle count as omni-directional.
    bool bAlignsToDirection = false;
};

class BTBRUNTIME_API FThrustModel
{
public:
    // Unity FlightPropulsionControl.AvailableAcceleration: force projected onto Direction divided by mass.
    // Direction must be a world-space unit vector. Hover thrusters contribute nothing here.
    static float AvailableAcceleration(TConstArrayView<FThrustSource> Sources, const FVector& Direction, float Mass);
};
}
