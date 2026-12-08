// Exposes the hover thrust split and per-thruster power gating from the live Unity flight code.
#pragma once

#include "CoreMinimal.h"
#include "Flight/HoverControl.h"

namespace BTB::Flight
{
// One cached hover thruster. MaxThrust is the component maximum, not the current output.
struct FHoverThruster
{
    FVector PositionCm = FVector::ZeroVector;
    float MaxThrust = 0.0f;
    bool bActive = true;
};

// Mirrors HoverFlightController.DistributeThrust: proportional lift plus a tilt aid, clamped per thruster.
// TotalMaxThrust sums every cached thruster, so an inactive thruster's share is not redistributed.
void BTBRUNTIME_API AllocateHoverThrust(TConstArrayView<FHoverThruster> Thrusters, const FVector& CenterOfMassCm,
    const FVector& CurrentUp, float TotalMaxThrust, float MaxDistanceFromComCm, float HeightAdjustment,
    const FHoverTiltCorrection& Tilt, TArray<float>& OutThrust);

// Unity's Thruster.GetPoweredThrust: confirmed power scales the target before the change rate applies.
float BTBRUNTIME_API ScaleThrustByPower(float Thrust, float PowerEfficiency, float MaxThrust);

// Unity's Thruster.ApplyThrustChangeRateLimit: ramps from the last committed value toward the target.
float BTBRUNTIME_API StepThrustRateLimit(float LastThrust, float TargetThrust, float MaxChangeRatePerSecond,
    float DeltaTime);
}
