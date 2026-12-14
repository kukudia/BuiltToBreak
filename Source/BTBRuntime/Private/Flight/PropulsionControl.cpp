// Implements the reference-velocity throttle and brake hysteresis in UE centimeters.
#include "Flight/PropulsionControl.h"

namespace BTB::Flight
{
namespace
{
// Unity thresholds converted from meters to centimeters.
constexpr float HeadingSpeedCmPerSec = 5.0f;
constexpr float StoppingSpeedCmPerSec = 5.0f;
constexpr float BrakingSpeedCmPerSec = 15.0f;
constexpr float BrakeRequestMarginCmPerSec = 10.0f;
constexpr float BrakingMarginCmPerSec = 20.0f;
constexpr float IdleMarginCmPerSec = 75.0f;
constexpr float MinimumBrakingAccelerationCmPerSecSquared = 10.0f;
constexpr float TurningSpeedCmPerSec = 50.0f;
constexpr float TurningEnterDegrees = 25.0f;
constexpr float TurningExitDegrees = 8.0f;
constexpr float CapacityEpsilonCmPerSecSquared = 0.1f;
constexpr float RequestEpsilonSquared = 1.0f;
constexpr float CapacityCacheDurationSeconds = 0.08f;
constexpr float CapacityDirectionDot = 0.995f;

FVector Horizontal(const FVector& Vector)
{
    return FVector(Vector.X, Vector.Y, 0.0);
}

float PlanarAngleDegrees(const FVector& A, const FVector& B)
{
    const double SizeA = A.Size();
    const double SizeB = B.Size();
    if (SizeA < UE_SMALL_NUMBER || SizeB < UE_SMALL_NUMBER)
    {
        return 0.0f;
    }
    const double Dot = FVector::DotProduct(A, B) / (SizeA * SizeB);
    return static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Dot, -1.0, 1.0))));
}

// Unity Mathf.MoveTowards: never overshoots the target.
float MoveTowards(float Current, float Target, float MaxDelta)
{
    return Current < Target ? FMath::Min(Current + MaxDelta, Target) : FMath::Max(Current - MaxDelta, Target);
}
}

void FPropulsionControl::Reset()
{
    Throttle = 0.0f;
    bTurning = false;
    bBraking = false;
    LastInputHeading = FVector::ZeroVector;
    CachedCapacityDirection = FVector::ZeroVector;
    CachedCapacity = 0.0f;
    CapacityCacheAgeSeconds = TNumericLimits<double>::Max();
}

FPropulsionCommand FPropulsionControl::Evaluate(const FVector& VelocityCmPerSec,
    const FVector& ReferenceVelocityCmPerSec, const FVector& FallbackHeading, bool bRequestBrake,
    float BrakingAccelerationCmPerSecSquared, float ResponsePerSecond, float DeltaTime,
    float LinearDampingPerSecond, TFunctionRef<float(const FVector& Direction)> AvailableAccelerationCmPerSecSquared,
    EPropulsionSteering Steering)
{
    FPropulsionCommand Command;
    if (!FMath::IsFinite(DeltaTime) || DeltaTime <= 0.0f)
    {
        return Command;
    }

    CapacityCacheAgeSeconds += DeltaTime;

    const FVector Velocity = Horizontal(VelocityCmPerSec);
    const FVector Reference = Horizontal(ReferenceVelocityCmPerSec);
    const float Speed = static_cast<float>(Velocity.Size());
    const float TargetSpeed = static_cast<float>(Reference.Size());
    const FVector Heading = TargetSpeed > HeadingSpeedCmPerSec
        ? Reference / TargetSpeed
        : Horizontal(FallbackHeading).GetSafeNormal();
    const float AlongSpeed = static_cast<float>(FVector::DotProduct(Velocity, Heading));
    const bool bStopping = TargetSpeed < StoppingSpeedCmPerSec;
    const bool bGuideHeading = Steering == EPropulsionSteering::VelocityCorrection;
    if (!bGuideHeading && !bStopping)
    {
        LastInputHeading = Heading;
    }
    // Cruising has an explicit overspeed hysteresis so the nozzles do not flip at zero error.
    bBraking = Speed > BrakingSpeedCmPerSec &&
        ((bGuideHeading && bStopping) || (bRequestBrake && Speed > TargetSpeed + BrakeRequestMarginCmPerSec) ||
            (bGuideHeading && AlongSpeed > TargetSpeed + (bBraking ? BrakingMarginCmPerSec : IdleMarginCmPerSec)));

    FVector Acceleration = FVector::ZeroVector;
    FVector CommandHeading = Heading;
    if (bBraking)
    {
        CommandHeading = -Velocity / Speed;
        Acceleration = CommandHeading * FMath::Max(MinimumBrakingAccelerationCmPerSecSquared,
            BrakingAccelerationCmPerSecSquared);
        bTurning = false;
    }
    else if (bStopping)
    {
        // Preserve the last pilot heading while the shared throttle winds down after release.
        Throttle = !bGuideHeading && ResponsePerSecond > 0.0f ?
            MoveTowards(Throttle, 0.0f, ResponsePerSecond * DeltaTime) : 0.0f;
        bTurning = false;
        Command.Direction = !bGuideHeading && !LastInputHeading.IsNearlyZero() ? LastInputHeading : Heading;
        Command.Throttle = Throttle;
        return Command;
    }
    else
    {
        const float Angle = Speed > TurningSpeedCmPerSec ? PlanarAngleDegrees(Velocity, Heading) : 0.0f;
        // Direct pilot input owns heading; speed feedback can change the throttle but cannot steer across it.
        bTurning = bGuideHeading && Angle > (bTurning ? TurningExitDegrees : TurningEnterDegrees);
        // PhysX adds force before damping each step; feed forward the steady-state drag so proportional throttle
        // does not sit permanently under speed.
        const float Damping = FMath::Max(0.0f, LinearDampingPerSecond);
        const float Drag = Damping / FMath::Max(0.1f, 1.0f - Damping * DeltaTime);
        if (bTurning)
        {
            Acceleration = Reference * Drag + Reference - Velocity;
            CommandHeading = Acceleration.GetSafeNormal();
        }
        else
        {
            Acceleration = Heading * FMath::Max(0.0f, TargetSpeed * Drag + TargetSpeed - AlongSpeed);
        }
    }

    const bool bDirectionChanged = CachedCapacityDirection.SizeSquared() < 0.001 ||
        FVector::DotProduct(CachedCapacityDirection, CommandHeading) < CapacityDirectionDot;
    if (bDirectionChanged || CapacityCacheAgeSeconds >= CapacityCacheDurationSeconds)
    {
        CachedCapacityDirection = CommandHeading;
        CachedCapacity = AvailableAccelerationCmPerSecSquared(CommandHeading);
        CapacityCacheAgeSeconds = 0.0;
    }

    // An idle supply state may still try to start; a fully unpowered one keeps the request so recovery can restart.
    // Pilot input requests sustained thrust. Only velocity guidance and braking regulate speed.
    const float Requested = !bGuideHeading && !bBraking ? 1.0f : CachedCapacity > CapacityEpsilonCmPerSecSquared
        ? FMath::Clamp(static_cast<float>(Acceleration.Size()) / CachedCapacity, 0.0f, 1.0f)
        : (Acceleration.SizeSquared() > RequestEpsilonSquared ? 1.0f : 0.0f);
    Throttle = bBraking
        ? Requested
        : (ResponsePerSecond > 0.0f ? MoveTowards(Throttle, Requested, ResponsePerSecond * DeltaTime) : 0.0f);

    Command.Direction = CommandHeading;
    Command.Throttle = Throttle;
    Command.bBraking = bBraking;
    return Command;
}
}
