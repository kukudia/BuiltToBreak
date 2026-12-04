// Shared keyboard actions for the standalone and streamed Meridian stage.
#pragma once

#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Siege/BTBSiegeStage.h"

inline void ReadBTBSiegeActions(APlayerController& Controller, ABTBSiegeStage& Stage, FString& Status)
{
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
