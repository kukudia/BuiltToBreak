// Deterministic AI pilot that emits the same quantized input frame as a player.
#pragma once

#include "CoreMinimal.h"
#include "Input/InputFrame.h"

namespace BTB::AI
{
struct BTBRUNTIME_API FFleetUnitView
{
    FVector LocationCm = FVector::ZeroVector;
    FVector VelocityCmPerSec = FVector::ZeroVector;
    FVector TargetLocationCm = FVector::ZeroVector;
    float PreferredRangeCm = 7000.0f;
    float FireRangeCm = 6500.0f;
    // Supplied by the world's visibility query; the pilot never fakes line of sight.
    bool bTargetVisible = false;
    float TimeSeconds = 0.0f;
    int32 Slot = 0;
};

struct BTBRUNTIME_API FFleetCommand
{
    Input::FInputFrame Frame;
    // The player controller supplies the camera yaw; AI supplies the direction it wants to face.
    float ViewYawDegrees = 0.0f;
};

// Keeps the target inside a preferred band, orbits with alternating side, and fires only when the
// world reports a visible target inside range. Pure and deterministic for a fixed view.
class BTBRUNTIME_API FFleetPilot
{
public:
    static FFleetCommand Evaluate(const FFleetUnitView& View);

    // Exposed for HUD/debug text and tests.
    static float ComputeViewYawDegrees(const FVector& Direction);
};
}
