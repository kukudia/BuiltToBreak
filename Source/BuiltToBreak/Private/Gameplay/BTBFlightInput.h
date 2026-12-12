// Builds the common keyboard flight frame for exploration and player-controlled siege defenders.
#pragma once

#include "GameFramework/PlayerController.h"
#include "Input/InputFrame.h"
#include "Gameplay/Input/BTBInputProfile.h"
#include "InputCoreTypes.h"

inline BTB::Input::FInputFrame ReadBTBFlightInput(const APlayerController& Controller)
{
    const FVector Movement = UBTBInputProfile::ReadMovement(Controller);
    BTB::Input::FInputFrame Frame;
    Frame.MoveX = BTB::Input::FInputFrame::Quantize(Movement.X);
    Frame.MoveY = BTB::Input::FInputFrame::Quantize(Movement.Y);
    Frame.Throttle = 255;
    Frame.Mode = static_cast<uint8>(BTB::Input::EInputMode::Gameplay);
    Frame.SetButton(BTB::Input::EInputButton::Hover, UBTBInputProfile::Read(Controller, TEXT("IA_Hover")) > 0);
    Frame.SetButton(BTB::Input::EInputButton::LiftUp, Movement.Z > 0);
    Frame.SetButton(BTB::Input::EInputButton::LiftDown, Movement.Z < 0);
    Frame.SetButton(BTB::Input::EInputButton::Brake, UBTBInputProfile::Read(Controller, TEXT("IA_Brake")) > 0);
    return Frame;
}
