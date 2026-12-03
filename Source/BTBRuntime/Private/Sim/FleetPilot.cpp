#include "Sim/FleetPilot.h"

namespace BTB::AI
{
namespace
{
constexpr float RangeSlackCm = 3000.0f;
constexpr float BrakeBandCm = 900.0f;
}

float FFleetPilot::ComputeViewYawDegrees(const FVector& Direction)
{
    return FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X));
}

FFleetCommand FFleetPilot::Evaluate(const FFleetUnitView& View)
{
    FFleetCommand Command;
    FVector ToTarget = View.TargetLocationCm - View.LocationCm;
    ToTarget.Z = 0.0;
    const float Distance = ToTarget.Size();
    const FVector Direction = Distance > 1.0f ? ToTarget / Distance : FVector(1.0, 0.0, 0.0);

    Command.ViewYawDegrees = ComputeViewYawDegrees(Direction);

    // Positive forward closes the gap; negative backs off once inside the preferred band.
    const float RangeError = Distance - View.PreferredRangeCm;
    float Forward = FMath::Clamp(RangeError / RangeSlackCm, -1.0f, 1.0f);
    // Alternate the orbit side by slot so the fleet does not collapse onto one line.
    const float Strafe = (View.Slot % 2 == 0) ? 0.75f : -0.75f;
    if (Distance <= View.PreferredRangeCm * 0.35f)
    {
        // Inside the close band the pilot backs out while still sliding sideways.
        Forward = -1.0f;
    }

    Command.Frame = Input::FInputFrame::FromAnalog(Forward, Strafe, 0.0f, 0.0f, 1.0f, 0, Input::EInputMode::Gameplay);
    Command.Frame.SetButton(Input::EInputButton::Fire, View.bTargetVisible && Distance <= View.FireRangeCm);
    Command.Frame.SetButton(Input::EInputButton::Brake, Distance <= View.PreferredRangeCm - BrakeBandCm);
    Command.Frame.SetButton(Input::EInputButton::Boost, Distance > View.PreferredRangeCm + RangeSlackCm);
    return Command;
}
}
