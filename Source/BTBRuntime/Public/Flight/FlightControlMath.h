// Exposes the shared flight math from Unity's FlightControlMath: response blending and horizontal course steps.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Flight
{
class BTBRUNTIME_API FFlightControlMath
{
public:
    // Unity ResponseBlend: first-order response over DeltaTime. Non-positive inputs freeze the blend.
    static float ResponseBlend(float Response, float DeltaTime);

    // Unity StepCourse: stays in the horizontal plane, limits speed change by acceleration and heading change by
    // turn rate. Z is up in UE. Current and Desired keep their own speeds.
    static FVector StepCourse(const FVector& Current, const FVector& Desired, float TurnRateDegPerSec,
        float AccelerationCmPerSecSquared, float DeltaTime);
};
}
