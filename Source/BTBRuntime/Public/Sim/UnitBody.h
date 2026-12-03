// Declares the engine-side sink the fixed step writes hover output to.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Sim
{
// Implemented by the owning rigid body. The runtime pushes forces and angular velocity during the fixed step,
// which matches Unity's FixedUpdate order instead of depending on actor tick ordering.
class BTBRUNTIME_API IUnitBody
{
public:
    virtual ~IUnitBody() = default;

    // Force is kg·cm/s² applied along world up at the thruster's unit-local mount.
    virtual void ApplyHoverThrust(int32 ThrusterIndex, const FVector& LocalPositionCm, float ForceKgCmPerSec2) = 0;

    // Replaces the body's world angular velocity, as HoverFlightController's rotation correction does.
    virtual void SetWorldAngularVelocity(const FVector& RadPerSec) = 0;
};
}
