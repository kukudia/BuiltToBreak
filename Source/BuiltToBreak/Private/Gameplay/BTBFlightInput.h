// Builds the common keyboard flight frame for exploration and player-controlled siege defenders.
#pragma once

#include "GameFramework/PlayerController.h"
#include "Input/InputFrame.h"
#include "InputCoreTypes.h"

inline BTB::Input::FInputFrame ReadBTBFlightInput(const APlayerController& Controller)
{
    const auto Axis = [&Controller](const FKey& Positive, const FKey& Negative)
    {
        return BTB::Input::FInputFrame::Quantize(
            static_cast<float>(Controller.IsInputKeyDown(Positive)) - Controller.IsInputKeyDown(Negative));
    };
    BTB::Input::FInputFrame Frame;
    Frame.MoveX = Axis(EKeys::W, EKeys::S);
    Frame.MoveY = Axis(EKeys::D, EKeys::A);
    Frame.Throttle = 255;
    Frame.Mode = static_cast<uint8>(BTB::Input::EInputMode::Gameplay);
    Frame.SetButton(BTB::Input::EInputButton::Hover, Controller.IsInputKeyDown(EKeys::SpaceBar));
    Frame.SetButton(BTB::Input::EInputButton::LiftUp, Controller.IsInputKeyDown(EKeys::Q));
    Frame.SetButton(BTB::Input::EInputButton::LiftDown, Controller.IsInputKeyDown(EKeys::E));
    Frame.SetButton(BTB::Input::EInputButton::Brake, Controller.IsInputKeyDown(EKeys::LeftShift));
    return Frame;
}
