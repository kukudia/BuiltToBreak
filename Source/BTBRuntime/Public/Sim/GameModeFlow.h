// Ports Unity GameModeController's mode selection and return state machine without scene loads.
// The world layer performs additive level loading; this core enforces the legal transitions, the single
// play-mode scene invariant and when building input must stay blocked.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Sim
{
enum class EGameModeState : uint8
{
    Building = 0,
    Choosing,
    Loading,
    Exploring,
    Siege,
    Returning,
    Failed,
};

enum class EGameModeTarget : uint8
{
    Exploration = 0,
    Siege,
};

struct FModeSelectRequest
{
    EGameModeTarget Target = EGameModeTarget::Exploration;
    // Unity asks PlayManager.CanStartPlay before entering exploration; siege skips the check.
    bool bCanStartPlay = true;
    FString NotReadyReason = TEXT("Load a cockpit design before playing.");
};

// ReturnToBuild has three source outcomes: ignored, delegated to the world's play-end path, or an actual return.
enum class EModeReturnRequest : uint8
{
    Ignored = 0,
    EndExploration,
    Returning,
};

class BTBRUNTIME_API FGameModeFlow
{
public:
    // Unity ShowSelection: only from Building and only when the build session is idle.
    bool ShowSelection(bool bBuildBusy, FString& OutReason);

    // Unity SelectExploration/SelectSiege through Select(): allowed from Choosing or Failed, and always starts a
    // single loading transition. A rejected exploration request leaves the current state untouched.
    bool Select(const FModeSelectRequest& Request, FString& OutReason);

    // GuardTransition success: exactly one additive mode scene is active afterwards.
    void NotifyLoadSucceeded();
    // GuardTransition failure: the state enters Returning and finishes in Failed.
    void NotifyLoadFailed(const FString& InStatus);

    // From Exploring the controller hands off to the world's play-end path and keeps Exploring.
    EModeReturnRequest RequestReturn();
    // Called by the world when exploration play actually ends.
    void NotifyExplorationEnded();
    // ReturnRoutine completion: unloads the mode scene and restores building or reports the stored failure.
    void NotifyReturnFinished();

    EGameModeState GetState() const { return State; }
    EGameModeTarget GetTarget() const { return Target; }
    // Unity BlocksBuildInput: build placement is disabled while a mode panel, load or return owns input.
    bool BlocksBuildInput() const { return State != EGameModeState::Building && State != EGameModeState::Exploring; }
    bool IsTransitioning() const { return State == EGameModeState::Loading || State == EGameModeState::Returning; }
    // 0 or 1; the source keeps exactly one mode scene loaded and unloads it on return.
    int32 GetLoadedModeSceneCount() const { return LoadedModeScenes; }
    const FString& GetStatus() const { return Status; }
    bool HasFailedTransition() const { return bFailedTransition; }

private:
    void BeginReturn(bool bFailed);

    EGameModeState State = EGameModeState::Building;
    EGameModeTarget Target = EGameModeTarget::Exploration;
    FString Status;
    int32 LoadedModeScenes = 0;
    bool bFailedTransition = false;
};
}
