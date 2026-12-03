// Bot navigation, docking and boundary math.
#include "Bots/BotNavigation.h"

namespace BTB::Bots
{
float ComputeDesiredSpeedCmPerSec(float RemainingDistanceCm)
{
    const float Remaining = FMath::Max(0.0f, RemainingDistanceCm);
    return FMath::Sqrt(2.0f * FBotNavigationPolicy::AccelerationCmPerSec2 * Remaining) * 0.8f;
}

float ComputeDockingCaptureDistanceCm(float RelativeSpeedCmPerSec, float DeltaSeconds)
{
    return FMath::Max(FBotNavigationPolicy::DockingApproachToleranceCm,
        FMath::Abs(RelativeSpeedCmPerSec) * FMath::Max(0.0f, DeltaSeconds) * 1.5f);
}

FVector RotateDirectionTowards(const FVector& CurrentDirection, const FVector& DesiredDirection,
    float MaxRadiansPerSecond, float DeltaSeconds)
{
    const FVector Current = CurrentDirection.GetSafeNormal();
    const FVector Desired = DesiredDirection.GetSafeNormal();
    if (Current.IsNearlyZero())
    {
        return Desired;
    }
    if (Desired.IsNearlyZero() || Current.Equals(Desired, 1.0e-4))
    {
        return Current;
    }

    const float Dot = FMath::Clamp(static_cast<float>(FVector::DotProduct(Current, Desired)), -1.0f, 1.0f);
    const float Angle = FMath::Acos(Dot);
    const float MaxStep = FMath::Max(0.0f, MaxRadiansPerSecond) * FMath::Max(0.0f, DeltaSeconds);
    if (Angle <= MaxStep || Angle <= KINDA_SMALL_NUMBER)
    {
        return Desired;
    }

    FVector Axis = FVector::CrossProduct(Current, Desired);
    if (Axis.IsNearlyZero())
    {
        // Opposite directions have no unique turn plane; pick a stable perpendicular axis.
        Axis = FVector::CrossProduct(Current, FVector::UpVector);
        if (Axis.IsNearlyZero())
        {
            Axis = FVector::CrossProduct(Current, FVector::ForwardVector);
        }
    }
    const FQuat Step(Axis.GetSafeNormal(), MaxStep);
    return (Step * Current).GetSafeNormal();
}

FVector ConstrainAcceleration(const FVector& RequestedAcceleration, const FVector& CurrentVelocity,
    float MaxAccelerationCmPerSec2)
{
    const float MaxAccel = FMath::Max(0.0f, MaxAccelerationCmPerSec2);
    FVector Acceleration = RequestedAcceleration.GetClampedToMaxSize(MaxAccel);
    // 1 m/s in the source; velocities are centimeters here.
    if (CurrentVelocity.SizeSquared() > 10000.0f)
    {
        const FVector Heading = CurrentVelocity.GetSafeNormal();
        const float Braking = FMath::Clamp(static_cast<float>(FVector::DotProduct(RequestedAcceleration, Heading)),
            -MaxAccel, 0.0f);
        const float TurningBudget = FMath::Sqrt(FMath::Max(0.0f, MaxAccel * MaxAccel - Braking * Braking));
        if (Braking < 0.0f)
        {
            const FVector Lateral = FVector::VectorPlaneProject(RequestedAcceleration, Heading)
                .GetClampedToMaxSize(TurningBudget);
            Acceleration = Heading * Braking + Lateral;
        }
    }
    return Acceleration;
}

FVector ComputeBotAcceleration(const FVector& CurrentVelocity, const FVector& DesiredVelocity, float DeltaSeconds)
{
    const float Step = FMath::Max(DeltaSeconds, 0.001f);
    return ConstrainAcceleration((DesiredVelocity - CurrentVelocity) / Step, CurrentVelocity,
        FBotNavigationPolicy::AccelerationCmPerSec2);
}

FVector ComputeDockingApproachPosition(const FTransform& Home, const FVector& HomeOffsetLocal)
{
    const FVector Offset = HomeOffsetLocal + FVector(0.0f, 0.0f, FBotNavigationPolicy::DockingApproachHeightCm);
    return Home.TransformPosition(Offset);
}

FDockingStep StepDocking(const FDockingStep& Current, const FVector& DockPosition, const FQuat& DockRotation,
    float DeltaSeconds)
{
    FDockingStep Result;
    const float Step = FMath::Max(0.0f, DeltaSeconds);
    Result.Position = FMath::VInterpConstantTo(Current.Position, DockPosition, Step,
        FMath::Max(0.1f, FBotNavigationPolicy::DockingPositionSpeedCmPerSec));

    FQuat Rotation = Current.Rotation.GetNormalized();
    const FQuat Target = DockRotation.GetNormalized();
    const float Angle = static_cast<float>(Rotation.AngularDistance(Target));
    const float MaxAngle = FMath::DegreesToRadians(FBotNavigationPolicy::DockingRotationSpeedDegPerSec) * Step;
    Rotation = Angle <= MaxAngle || Angle <= KINDA_SMALL_NUMBER
        ? Target
        : FQuat::Slerp(Rotation, Target, FMath::Clamp(MaxAngle / Angle, 0.0f, 1.0f)).GetNormalized();
    Result.Rotation = Rotation;

    const float PositionTolerance = FBotNavigationPolicy::DockingPositionToleranceCm;
    const float AlignmentTolerance = FMath::DegreesToRadians(FBotNavigationPolicy::DockingAlignmentAngleDeg);
    Result.bDocked = FVector::DistSquared(Result.Position, DockPosition) <= PositionTolerance * PositionTolerance &&
        static_cast<float>(Result.Rotation.AngularDistance(Target)) <= AlignmentTolerance;
    return Result;
}

FVector ClampToWorldBounds(const FVector& Position, const FVector& LocalExtentsCm, const FBox& WorldBounds)
{
    if (!WorldBounds.IsValid)
    {
        return Position;
    }

    // Unity clamps the horizontal footprint only; vertical terrain collision is handled by the world.
    const float Radius = LocalExtentsCm.Size();
    const float MinimumX = WorldBounds.Min.X + Radius;
    const float MaximumX = WorldBounds.Max.X - Radius;
    const float MinimumZ = WorldBounds.Min.Z + Radius;
    const float MaximumZ = WorldBounds.Max.Z - Radius;

    FVector Result = Position;
    Result.X = MinimumX <= MaximumX ? FMath::Clamp(Result.X, MinimumX, MaximumX) : WorldBounds.GetCenter().X;
    Result.Z = MinimumZ <= MaximumZ ? FMath::Clamp(Result.Z, MinimumZ, MaximumZ) : WorldBounds.GetCenter().Z;
    return Result;
}
}
