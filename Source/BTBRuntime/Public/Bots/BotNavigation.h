// Ports Unity's BotNavigationPolicy/BotFlightMotion docking math into engine-independent helpers.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Bots
{
// Policy constants from BotNavigationPolicy.cs, converted to UE centimeters. Speed has no authored cap; only
// acceleration, braking distance and docking tolerances are fixed.
struct BTBRUNTIME_API FBotNavigationPolicy
{
    static constexpr float AccelerationCmPerSec2 = 4800.0f;
    static constexpr float SampleIntervalSeconds = 0.1f;
    static constexpr float DirectionResponseRateRadPerSec = 5.0f;
    static constexpr float RotationSpeed = 6.0f;
    static constexpr float PredictiveRangeCm = 1500.0f;
    static constexpr float ClearanceRadiusCm = 40.0f;
    static constexpr float DockingApproachHeightCm = 100.0f;
    static constexpr float DockingApproachToleranceCm = 20.0f;
    static constexpr float DockingPositionSpeedCmPerSec = 300.0f;
    static constexpr float DockingPositionToleranceCm = 8.0f;
    static constexpr float DockingAlignmentAngleDeg = 8.0f;
    static constexpr float EffectFullSpeedCmPerSec = 3000.0f;
    static constexpr float DockingRotationSpeedDegPerSec = 540.0f;
    static constexpr float DockingCooldownSeconds = 3.0f;
};

// Unity brakes with sqrt(2*a*d)*0.8 so the last discrete step still stops before the target.
BTBRUNTIME_API float ComputeDesiredSpeedCmPerSec(float RemainingDistanceCm);

// The capture distance grows with the relative speed of a moving home: max(tolerance, speed*dt*1.5).
BTBRUNTIME_API float ComputeDockingCaptureDistanceCm(float RelativeSpeedCmPerSec, float DeltaSeconds);

// Unity Vector3.RotateTowards for direction only: the target length is replaced by the current length.
BTBRUNTIME_API FVector RotateDirectionTowards(const FVector& CurrentDirection, const FVector& DesiredDirection,
    float MaxRadiansPerSecond, float DeltaSeconds);

// Clamps requested acceleration while preserving braking authority: a hard turn cannot spend the longitudinal
// deceleration budget the corridor needs.
BTBRUNTIME_API FVector ConstrainAcceleration(const FVector& RequestedAcceleration, const FVector& CurrentVelocity,
    float MaxAccelerationCmPerSec2);

// Frame acceleration for a desired world velocity, using the source's fixed-step conversion.
BTBRUNTIME_API FVector ComputeBotAcceleration(const FVector& CurrentVelocity, const FVector& DesiredVelocity,
    float DeltaSeconds);

// Docking approaches a point above the authored home offset so the final move is a straight drop.
BTBRUNTIME_API FVector ComputeDockingApproachPosition(const FTransform& Home, const FVector& HomeOffsetLocal);

struct BTBRUNTIME_API FDockingStep
{
    FVector Position = FVector::ZeroVector;
    FQuat Rotation = FQuat::Identity;
    bool bDocked = false;
};

// Kinematic final approach: MoveTowards at 300 cm/s, RotateTowards at 540 deg/s, dock within 8 cm and 8 degrees.
BTBRUNTIME_API FDockingStep StepDocking(const FDockingStep& Current, const FVector& DockPosition,
    const FQuat& DockRotation, float DeltaSeconds);

// Clamps a bot inside the world's horizontal footprint, leaving room for its local bounds.
BTBRUNTIME_API FVector ClampToWorldBounds(const FVector& Position, const FVector& LocalExtentsCm,
    const FBox& WorldBounds);
}
