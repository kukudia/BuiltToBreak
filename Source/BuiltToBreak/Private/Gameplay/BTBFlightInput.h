// Builds the common keyboard flight frame for exploration and player-controlled siege defenders.
#pragma once

#include "GameFramework/PlayerController.h"
#include "Input/InputFrame.h"
#include "Gameplay/Input/BTBInputProfile.h"
#include "InputCoreTypes.h"

inline BTB::Input::FInputFrame ReadBTBFlightInput(const APlayerController& Controller)
{
    FVector Movement = UBTBInputProfile::ReadMovement(Controller);
    const bool bBrake = UBTBInputProfile::Read(Controller, TEXT("IA_Brake")) > 0;
    const double Roll = bBrake ? UBTBInputProfile::Read(Controller, TEXT("IA_Roll")) : 0.0;
    if (FMath::Abs(Roll) > UE_SMALL_NUMBER)
    {
        // Shift+A/D is the roll chord; plain A/D retains its existing camera-relative movement.
        Movement.Y = 0.0f;
    }
    BTB::Input::FInputFrame Frame;
    Frame.MoveX = BTB::Input::FInputFrame::Quantize(Movement.X);
    Frame.MoveY = BTB::Input::FInputFrame::Quantize(Movement.Y);
    Frame.Throttle = 255;
    Frame.Mode = static_cast<uint8>(BTB::Input::EInputMode::Gameplay);
    Frame.SetButton(BTB::Input::EInputButton::Hover, UBTBInputProfile::Read(Controller, TEXT("IA_Hover")) > 0);
    Frame.SetButton(BTB::Input::EInputButton::LiftUp, Movement.Z > 0);
    Frame.SetButton(BTB::Input::EInputButton::LiftDown, Movement.Z < 0);
    Frame.SetButton(BTB::Input::EInputButton::RollLeft, Roll < -UE_SMALL_NUMBER);
    Frame.SetButton(BTB::Input::EInputButton::RollRight, Roll > UE_SMALL_NUMBER);
    Frame.SetButton(BTB::Input::EInputButton::Brake, bBrake &&
        FMath::Abs(Roll) <= UE_SMALL_NUMBER);
    return Frame;
}
