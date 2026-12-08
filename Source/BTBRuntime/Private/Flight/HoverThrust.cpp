// Splits hover lift across thrusters and gates each thruster's output by power and change rate.
#include "Flight/HoverThrust.h"

namespace BTB::Flight
{
void AllocateHoverThrust(TConstArrayView<FHoverThruster> Thrusters, const FVector& CenterOfMassCm,
    const FVector& CurrentUp, float TotalMaxThrust, float MaxDistanceFromComCm, float HeightAdjustment,
    const FHoverTiltCorrection& Tilt, TArray<float>& OutThrust)
{
    OutThrust.SetNum(Thrusters.Num());
    if (TotalMaxThrust <= 0.0f)
    {
        for (float& Thrust : OutThrust)
        {
            Thrust = 0.0f;
        }
        return;
    }

    const float ClampedAdjustment = FMath::Clamp(HeightAdjustment, 0.0f, TotalMaxThrust);
    const float InverseMaxDistance = MaxDistanceFromComCm > 1e-5f ? 1.0f / MaxDistanceFromComCm : 1.0f;
    for (int32 Index = 0; Index < Thrusters.Num(); ++Index)
    {
        const FHoverThruster& Thruster = Thrusters[Index];
        if (!Thruster.bActive)
        {
            OutThrust[Index] = 0.0f;
            continue;
        }

        const float BaseThrust = ClampedAdjustment * (Thruster.MaxThrust / TotalMaxThrust);
        float TiltThrust = 0.0f;
        if (Tilt.IsActive())
        {
            const FVector PositionFromCom = Thruster.PositionCm - CenterOfMassCm;
            FVector TorqueDirection = FVector::CrossProduct(PositionFromCom, CurrentUp);
            const double TorqueDirectionSquared = TorqueDirection.SizeSquared();
            if (TorqueDirectionSquared > 1e-6f)
            {
                TorqueDirection /= FMath::Sqrt(TorqueDirectionSquared);
                const float TorqueEffectiveness = static_cast<float>(FVector::DotProduct(TorqueDirection, Tilt.Direction));
                // Far thrusters get more of the tilt aid; a thruster on the center of mass gets none.
                const float DistanceWeight = static_cast<float>(FMath::Sqrt(PositionFromCom.SizeSquared())) *
                    InverseMaxDistance;
                TiltThrust = Tilt.Force * TorqueEffectiveness * DistanceWeight;
            }
        }
        OutThrust[Index] = FMath::Clamp(BaseThrust + TiltThrust, 0.0f, Thruster.MaxThrust);
    }
}

float ScaleThrustByPower(float Thrust, float PowerEfficiency, float MaxThrust)
{
    return FMath::Clamp(Thrust * PowerEfficiency, 0.0f, FMath::Max(0.0f, MaxThrust));
}

float StepThrustRateLimit(float LastThrust, float TargetThrust, float MaxChangeRatePerSecond, float DeltaTime)
{
    const float MaxChange = FMath::Max(0.0f, MaxChangeRatePerSecond) * FMath::Max(0.0f, DeltaTime);
    return LastThrust + FMath::Clamp(TargetThrust - LastThrust, -MaxChange, MaxChange);
}
}
