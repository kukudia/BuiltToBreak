// Ports Unity's FlightPropulsionControl: reference-velocity throttle and brake hysteresis without touching bodies.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Flight
{
// Unity EnemyController's Movement Response Rate, shared by main and universal thrusters.
inline constexpr float DefaultThrottleResponsePerSecond = 2.5f;

enum class EPropulsionSteering : uint8
{
    VelocityCorrection,
    InputHeading
};

struct FPropulsionCommand
{
    // World-space unit thrust heading. Presentation may still be turning toward it.
    FVector Direction = FVector::ZeroVector;
    float Throttle = 0.0f;
    bool bBraking = false;
};

class BTBRUNTIME_API FPropulsionControl
{
public:
    // Drops throttle and brake memory when ownership, activation or grouping changes.
    void Reset();

    bool IsBraking() const { return bBraking; }
    float GetThrottle() const { return Throttle; }

    // Velocity and reference use cm/s and are measured in the horizontal plane. FallbackHeading is the
    // source's PropulsionDirection used while the reference is too small to define one.
    // AvailableAccelerationCmPerSecSquared must return the confirmed capacity for a world-space unit direction.
    FPropulsionCommand Evaluate(const FVector& VelocityCmPerSec, const FVector& ReferenceVelocityCmPerSec,
        const FVector& FallbackHeading, bool bRequestBrake, float BrakingAccelerationCmPerSecSquared,
        float ResponsePerSecond, float DeltaTime, float LinearDampingPerSecond,
        TFunctionRef<float(const FVector& Direction)> AvailableAccelerationCmPerSecSquared,
        EPropulsionSteering Steering = EPropulsionSteering::VelocityCorrection);

private:
    float Throttle = 0.0f;
    bool bTurning = false;
    bool bBraking = false;
    FVector LastInputHeading = FVector::ZeroVector;
    FVector CachedCapacityDirection = FVector::ZeroVector;
    float CachedCapacity = 0.0f;
    double CapacityCacheAgeSeconds = TNumericLimits<double>::Max();
};
}
