// Ports the horizontal course step from Unity's FlightControlMath without reading scene state.
#include "Flight/FlightControlMath.h"

namespace BTB::Flight
{
float FFlightControlMath::ResponseBlend(float Response, float DeltaTime)
{
    return 1.0f - FMath::Exp(-FMath::Max(0.0f, Response) * FMath::Max(0.0f, DeltaTime));
}

FVector FFlightControlMath::StepCourse(const FVector& Current, const FVector& Desired, float TurnRateDegPerSec,
    float AccelerationCmPerSecSquared, float DeltaTime)
{
    FVector FlatCurrent = Current;
    FVector FlatDesired = Desired;
    FlatCurrent.Z = 0.0;
    FlatDesired.Z = 0.0;

    // Unity moves the speed toward the desired magnitude; direction is handled separately.
    const double CurrentSpeed = FlatCurrent.Size();
    const double DesiredSpeed = FlatDesired.Size();
    const double MaxChange = FMath::Max(0.0, static_cast<double>(AccelerationCmPerSecSquared) * DeltaTime);
    const double Speed = CurrentSpeed + FMath::Clamp(DesiredSpeed - CurrentSpeed, -MaxChange, MaxChange);
    if (FlatDesired.SizeSquared() < 0.0001)
    {
        return FlatCurrent.GetSafeNormal() * Speed;
    }
    if (FlatCurrent.SizeSquared() < 0.0001)
    {
        return FlatDesired.GetSafeNormal() * Speed;
    }

    // Shortest horizontal turn; the source clamps the step to turnRate * deltaTime.
    const double Angle = FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(FlatCurrent, FlatDesired).Z,
        FVector::DotProduct(FlatCurrent, FlatDesired)));
    const double MaxStep = FMath::Max(0.0, static_cast<double>(TurnRateDegPerSec)) * DeltaTime;
    const double Step = FMath::Clamp(Angle, -MaxStep, MaxStep);
    return FQuat(FVector::UpVector, FMath::DegreesToRadians(Step)).RotateVector(FlatCurrent.GetSafeNormal()) * Speed;
}
}
