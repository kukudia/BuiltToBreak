// Exposes Unity's HoverControlSolver math without reading scene state or writing a rigid body.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Flight
{
struct FHoverTiltCorrection
{
    // Force command along Direction, in the same force units as the height output.
    float Force = 0.0f;
    FVector Direction = FVector::ZeroVector;

    bool IsActive() const { return Force > 1e-5f; }
};

class BTBRUNTIME_API FHoverControlSolver
{
public:
    // Clears the height integral and heading memory when control output stops or ownership changes.
    void Reset();
    void ResetHeight()
    {
        HeightIntegral = 0.0f;
        LastHeightError = 0.0f;
    }

    // Height PID. Distances are centimeters and the result is a force command, not an acceleration.
    float StepHeight(float HeightErrorCm, float ProportionalGain, float IntegralGain, float DerivativeGain,
        float DeltaTime);

    // Holds the captured heading while powered. Forward is horizontal in world space; the result is yaw rate in
    // radians per second. Response 0 releases the heading.
    float StepHeading(const FVector& Forward, float YawSpeedRadPerSec, float Response, float DeltaTime,
        float Efficiency);

    // Live hold: gravity feed-forward and measured-rate damping, constrained by available lift.
    float StepMeasuredHeight(float ErrorCm, float VerticalVelocityCmPerSec, float MassKg, float GravityCmPerSecSquared,
        float Compensation, float ProportionalGain, float IntegralGain, float DerivativeGain, float MaxThrust, float DeltaTime);

    static float CalculateGravityCompensation(float Mass, float GravityMagnitudeCmPerSecSquared,
        float CompensationFactor, float AbsoluteHeightErrorCm, float HeightToleranceCm);

    // Returns no correction while the up vector is within MaximumTiltCos of world up.
    static FHoverTiltCorrection CalculateTilt(const FVector& CurrentUp, const FVector& AngularVelocityRadPerSec,
        float MaximumTiltCos, float ProportionalGain, float DerivativeGain);

    // Shortest-arc rotation toward upright, scaled by smoothing and power efficiency. Returns false when the body is
    // already upright or smoothing is off.
    static bool TryCalculateAngularVelocity(const FQuat& Rotation, const FVector& CurrentUp,
        float RotationSmoothing, float DeltaTime, float Efficiency, FVector& OutAngularVelocityRadPerSec);

private:
    float HeightIntegral = 0.0f;
    float LastHeightError = 0.0f;
    bool bHasHeading = false;
    float HeadingDegrees = 0.0f;
};
}
