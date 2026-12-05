// Shared keyboard actions for the standalone and streamed Meridian stage.
#pragma once

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Siege/BTBSiegeStage.h"

inline void ReadBTBSiegeActions(APlayerController& Controller, ABTBSiegeStage& Stage, FString& Status)
{
    if (Controller.WasInputKeyJustPressed(EKeys::Tab))
    {
        Stage.CycleSpectatorTarget(Controller);
        return;
    }
    if (Controller.WasInputKeyJustPressed(EKeys::V))
    {
        Stage.ToggleFreeSpectator(Controller);
        return;
    }
    if (Stage.IsFreeSpectator())
    {
        const auto Axis = [&Controller](const FKey& Positive, const FKey& Negative)
        {
            return static_cast<float>(Controller.IsInputKeyDown(Positive)) - Controller.IsInputKeyDown(Negative);
        };
        float MouseX = 0.0f;
        float MouseY = 0.0f;
        if (Controller.IsInputKeyDown(EKeys::RightMouseButton))
        {
            Controller.GetInputMouseDelta(MouseX, MouseY);
        }
        Stage.MoveFreeSpectator(FVector(Axis(EKeys::W, EKeys::S), Axis(EKeys::D, EKeys::A),
            Axis(EKeys::E, EKeys::Q)), FVector2D(MouseX, MouseY), Controller.GetWorld()->GetDeltaSeconds());
        return;
    }
    const FKey SlotKeys[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six};
    for (int32 Slot = 0; Slot < Stage.GetHangarCount() && Slot < UE_ARRAY_COUNT(SlotKeys); ++Slot)
    {
        if (Controller.WasInputKeyJustPressed(SlotKeys[Slot]))
        {
            Stage.DeployDefender(Slot, Status);
            return;
        }
    }
    if (Controller.WasInputKeyJustPressed(EKeys::D))
    {
        Stage.DeployDefender(INDEX_NONE, Status);
    }
    else if (Controller.WasInputKeyJustPressed(EKeys::SpaceBar))
    {
        Stage.BeginWave(Status);
    }
}
