// Implements a bounded low-speed airfoil model for buildable flight surfaces.
#include "Flight/WingAerodynamics.h"

namespace BTB::Flight
{
FWingAerodynamicsOutput FWingAerodynamics::Evaluate(const FWingAerodynamicsInput& Input)
{
    FWingAerodynamicsOutput Output;
    const float SpeedCmPerSec = static_cast<float>(FVector(Input.LocalVelocityCmPerSec.X, 0, Input.LocalVelocityCmPerSec.Z).Size());
    if (!FMath::IsFinite(SpeedCmPerSec) || SpeedCmPerSec < 50.0f || Input.LocalVelocityCmPerSec.X < 50 || Input.AreaM2 <= 0.0f)
    {
        return Output;
    }

    const FVector Velocity = FVector(Input.LocalVelocityCmPerSec.X, 0, Input.LocalVelocityCmPerSec.Z).GetSafeNormal();
    // Clamp the flow angle before applying lift; beyond stall, lift falls smoothly while drag rises.
    const float FlowAngle = FMath::Atan2(-Velocity.Z, Velocity.X);
    Output.AngleOfAttackRadians = FlowAngle + Input.IncidenceRadians + Input.DeflectionRadians;
    const float Stall = FMath::Clamp(Input.StallAngleRadians, FMath::DegreesToRadians(1.0f),
        FMath::DegreesToRadians(60.0f));
    const float AbsAngle = FMath::Abs(Output.AngleOfAttackRadians);
    const float StallFade = AbsAngle <= Stall ? 1.0f : FMath::Clamp(1.0f - (AbsAngle - Stall) / Stall, 0.0f, 1.0f);
    Output.LiftCoefficient = FMath::Clamp(Input.LiftSlopePerRadian * Output.AngleOfAttackRadians,
        -Input.MaximumLiftCoefficient, Input.MaximumLiftCoefficient) * StallFade;

    constexpr float AirDensityKgPerM3 = 1.225f;
    const float SpeedMPerSec = FMath::Min(80.0f, SpeedCmPerSec * 0.01f);
    const float DynamicPressure = 0.5f * AirDensityKgPerM3 * SpeedMPerSec * SpeedMPerSec;
    const float LiftNewtons = DynamicPressure * Input.AreaM2 * Output.LiftCoefficient;
    const float DragNewtons = DynamicPressure * Input.AreaM2 *
        (FMath::Max(0.0f, Input.DragCoefficient) + 0.4f * (1.0f - StallFade) + 0.04f * FMath::Square(Output.LiftCoefficient));
    const FVector LiftDirection = FVector::UpVector - Velocity * FVector::DotProduct(FVector::UpVector, Velocity);
    const FVector UnitLiftDirection = LiftDirection.GetSafeNormal();
    const FVector UnitDragDirection = -Velocity;
    Output.LocalForceKgCmPerSecSquared = (UnitLiftDirection * LiftNewtons + UnitDragDirection * DragNewtons) * 100.0f;
    return Output;
}

float FWingSurfaceControl::TargetDeflectionRadians(float RollAxis, float SpanSide,
    float MaximumDeflectionRadians, bool bControllerPowered)
{
    if (!bControllerPowered || !FMath::IsFinite(RollAxis) || !FMath::IsFinite(SpanSide) ||
        !FMath::IsFinite(MaximumDeflectionRadians) || MaximumDeflectionRadians <= 0.0f)
    {
        return 0.0f;
    }
    return FMath::Clamp(-RollAxis * FMath::Sign(SpanSide), -1.0f, 1.0f) * MaximumDeflectionRadians;
}
}
