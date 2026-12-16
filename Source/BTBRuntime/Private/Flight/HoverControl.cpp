// Ports the hover control solver's math. Distances are centimeters and angular velocity is radians per second.
#include "Flight/HoverControl.h"
#include "Flight/FlightControlMath.h"

namespace BTB::Flight
{
void FHoverControlSolver::Reset()
{
    HeightIntegral = 0.0f;
    LastHeightError = 0.0f;
    bHasHeading = false;
    HeadingDegrees = 0.0f;
}

float FHoverControlSolver::StepHeight(float HeightErrorCm, float ProportionalGain, float IntegralGain,
    float DerivativeGain, float DeltaTime)
{
    HeightIntegral += HeightErrorCm * DeltaTime;
    const float InverseDeltaTime = DeltaTime > 1e-5f ? 1.0f / DeltaTime : 0.0f;
    const float Derivative = (HeightErrorCm - LastHeightError) * InverseDeltaTime;
    LastHeightError = HeightErrorCm;
    return HeightErrorCm * ProportionalGain + HeightIntegral * IntegralGain + Derivative * DerivativeGain;
}

float FHoverControlSolver::StepMeasuredHeight(float ErrorCm, float VerticalVelocityCmPerSec, float MassKg,
    float GravityCmPerSecSquared, float Compensation, float ProportionalGain, float IntegralGain,
    float DerivativeGain, float MaxThrust, float DeltaTime)
{
    if (MaxThrust <= 0.0f) { ResetHeight(); return 0.0f; }

    // Force is in kg*cm/s^2. Use a near-critical damping floor in force/speed units, rather
    // than treating the derivative of a repeated frame snapshot as the actual vertical rate.
    constexpr float MinimumDampingRatio = 0.85f;
    const float Damping = FMath::Max(DerivativeGain, 2.0f * MinimumDampingRatio *
        FMath::Sqrt(FMath::Max(0.0f, ProportionalGain * MassKg)));
    const float Base = MassKg * GravityCmPerSecSquared * Compensation +
        ProportionalGain * ErrorCm - Damping * VerticalVelocityCmPerSec;
    float IntegralForce = 0.0f;
    if (IntegralGain > UE_SMALL_NUMBER)
    {
        const float Limit = MaxThrust / IntegralGain;
        const float Candidate = FMath::Clamp(HeightIntegral + ErrorCm * DeltaTime, -Limit, Limit);
        const float Requested = Base + Candidate * IntegralGain;
        if ((Requested >= 0.0f && Requested <= MaxThrust) ||
            (Requested < 0.0f && ErrorCm > 0.0f) || (Requested > MaxThrust && ErrorCm < 0.0f))
        {
            HeightIntegral = Candidate;
        }
        IntegralForce = HeightIntegral * IntegralGain;
    }
    return FMath::Clamp(Base + IntegralForce, 0.0f, MaxThrust);
}

float FHoverControlSolver::StepHeading(const FVector& Forward, float YawSpeedRadPerSec, float Response,
    float DeltaTime, float Efficiency)
{
    // Unity measures the horizontal part in the XZ plane; UE's horizontal axes are XY.
    if (Response <= 0.0f || Forward.X * Forward.X + Forward.Y * Forward.Y < 0.001f)
    {
        bHasHeading = false;
        return YawSpeedRadPerSec;
    }

    const float Heading = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X)));
    if (!bHasHeading)
    {
        HeadingDegrees = Heading;
        bHasHeading = true;
    }

    // The 90-degree axis difference between Unity and UE cancels in the difference; both wrap at 360.
    const float ErrorRad = static_cast<float>(FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(Heading, HeadingDegrees)));
    const float TargetSpeed = FMath::Clamp(ErrorRad * 2.0f, -1.0f, 1.0f);
    const float Blend = FFlightControlMath::ResponseBlend(Response * FMath::Clamp(Efficiency, 0.0f, 1.0f),
        DeltaTime);
    return FMath::Lerp(YawSpeedRadPerSec, TargetSpeed, Blend);
}

float FHoverControlSolver::CalculateGravityCompensation(float Mass, float GravityMagnitudeCmPerSecSquared,
    float CompensationFactor, float AbsoluteHeightErrorCm, float HeightToleranceCm)
{
    const float GravityForce = Mass * GravityMagnitudeCmPerSecSquared * CompensationFactor;
    const float SafeHeightTolerance = FMath::Max(HeightToleranceCm, 1e-5f);
    return GravityForce * FMath::Clamp(AbsoluteHeightErrorCm / SafeHeightTolerance, 0.0f, 1.0f);
}

FHoverTiltCorrection FHoverControlSolver::CalculateTilt(const FVector& CurrentUp,
    const FVector& AngularVelocityRadPerSec, float MaximumTiltCos, float ProportionalGain, float DerivativeGain)
{
    const float UpDot = static_cast<float>(FMath::Clamp(FVector::DotProduct(CurrentUp, FVector::UpVector), -1.0, 1.0));
    if (UpDot >= MaximumTiltCos)
    {
        return {};
    }

    FVector Direction = FVector::CrossProduct(CurrentUp, FVector::UpVector);
    const double DirectionSquared = Direction.SizeSquared();
    if (DirectionSquared <= 1e-6f)
    {
        return {};
    }

    Direction /= FMath::Sqrt(DirectionSquared);
    const float AngularSpeed = static_cast<float>(FMath::Abs(FVector::DotProduct(AngularVelocityRadPerSec, Direction)));
    return {FMath::Acos(UpDot) * ProportionalGain + AngularSpeed * DerivativeGain, Direction};
}

bool FHoverControlSolver::TryCalculateAngularVelocity(const FQuat& Rotation, const FVector& CurrentUp,
    float RotationSmoothing, float DeltaTime, float Efficiency, FVector& OutAngularVelocityRadPerSec)
{
    OutAngularVelocityRadPerSec = FVector::ZeroVector;
    if (RotationSmoothing <= 0.0f || FVector::DotProduct(CurrentUp, FVector::UpVector) > 0.99995f)
    {
        return false;
    }

    const FQuat Alignment = FQuat::FindBetweenNormals(CurrentUp, FVector::UpVector);
    const FQuat TargetRotation = Alignment * Rotation;
    const float Blend = FMath::Clamp(RotationSmoothing * DeltaTime, 0.0f, 1.0f);
    const FQuat NewRotation = FQuat::Slerp(Rotation, TargetRotation, Blend);
    FQuat RotationDelta = NewRotation * Rotation.Inverse();
    RotationDelta.Normalize();

    FVector Axis;
    float AngleRad = 0.0f;
    RotationDelta.ToAxisAndAngle(Axis, AngleRad);
    // Unity maps angles above 180 degrees to the equivalent negative angle.
    if (AngleRad > PI)
    {
        AngleRad -= 2.0f * PI;
    }
    if (FMath::Abs(AngleRad) <= FMath::DegreesToRadians(0.01f))
    {
        return false;
    }

    const float InverseDeltaTime = DeltaTime > 1e-5f ? 1.0f / DeltaTime : 0.0f;
    OutAngularVelocityRadPerSec = Axis * AngleRad * InverseDeltaTime * Efficiency;
    return true;
}
}
