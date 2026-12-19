// Computes bounded per-surface lift and drag in the vehicle's local flight frame.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Flight
{
struct FWingAerodynamicsInput
{
    FVector LocalVelocityCmPerSec = FVector::ZeroVector;
    float AreaM2 = 0.0f;
    float LiftSlopePerRadian = 0.0f;
    float IncidenceRadians = 0.0f;
    float MaximumLiftCoefficient = 0.0f;
    float DragCoefficient = 0.0f;
    float StallAngleRadians = 0.0f;
    float DeflectionRadians = 0.0f;
};

struct FWingAerodynamicsOutput
{
    FVector LocalForceKgCmPerSecSquared = FVector::ZeroVector;
    float AngleOfAttackRadians = 0.0f;
    float LiftCoefficient = 0.0f;
};

class BTBRUNTIME_API FWingAerodynamics
{
public:
    // UE uses kg·cm/s²; dynamic pressure is evaluated in SI then converted once here.
    static FWingAerodynamicsOutput Evaluate(const FWingAerodynamicsInput& Input);
};

class BTBRUNTIME_API FWingSurfaceControl
{
public:
    // Ailerons lower the commanded-down wing's lift; an unpowered or missing controller leaves the surface fixed.
    static float TargetDeflectionRadians(float RollAxis, float SpanSide, float MaximumDeflectionRadians,
        bool bControllerPowered);
};
}
