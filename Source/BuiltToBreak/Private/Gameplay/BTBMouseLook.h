// Converts viewport mouse deltas to yaw-right and pitch-up degrees for all player cameras.
#pragma once

#include "GameFramework/PlayerController.h"

inline FVector2D ReadBTBMouseLook(const APlayerController& Controller, float Sensitivity)
{
    FVector2D Delta;
    // SceneViewport already flips screen Y when it publishes MouseY (positive means up).
    Controller.GetInputMouseDelta(Delta.X, Delta.Y);
    constexpr double DegreesPerUnit = 0.25;
    return Delta * (DegreesPerUnit * Sensitivity);
}
