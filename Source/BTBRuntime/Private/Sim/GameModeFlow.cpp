// Implements the mode transition guards from GameModeController without loading levels.
#include "Sim/GameModeFlow.h"

namespace BTB::Sim
{
bool FGameModeFlow::ShowSelection(bool bBuildBusy, FString& OutReason)
{
    if (State != EGameModeState::Building)
    {
        OutReason = TEXT("Selection is only available while editing the base.");
        return false;
    }

    if (bBuildBusy)
    {
        // Unity silently ignores the request while blocks are loading or a developer blueprint is being edited.
        OutReason = TEXT("Finish the current build operation first.");
        return false;
    }

    State = EGameModeState::Choosing;
    Status = TEXT("Choose a play mode. Your construction stays in Main.");
    OutReason.Reset();
    return true;
}

bool FGameModeFlow::Select(const FModeSelectRequest& Request, FString& OutReason)
{
    if (IsTransitioning())
    {
        OutReason = TEXT("A mode transition is already running.");
        return false;
    }

    if (State != EGameModeState::Choosing && State != EGameModeState::Failed)
    {
        OutReason = TEXT("Choose a play mode before starting one.");
        return false;
    }

    // Only exploration validates the current construction; a siege run deploys from its own blueprint.
    if (Request.Target == EGameModeTarget::Exploration && !Request.bCanStartPlay)
    {
        Status = Request.NotReadyReason;
        OutReason = Request.NotReadyReason;
        return false;
    }

    Target = Request.Target;
    bFailedTransition = false;
    State = EGameModeState::Loading;
    Status = Target == EGameModeTarget::Exploration ? TEXT("Loading exploration...") : TEXT("Loading Siege...");
    OutReason.Reset();
    return true;
}

void FGameModeFlow::NotifyLoadSucceeded()
{
    if (State != EGameModeState::Loading)
    {
        return;
    }

    LoadedModeScenes = 1;
    State = Target == EGameModeTarget::Exploration ? EGameModeState::Exploring : EGameModeState::Siege;
    Status.Reset();
}

void FGameModeFlow::NotifyLoadFailed(const FString& InStatus)
{
    if (State != EGameModeState::Loading)
    {
        return;
    }

    // The source logs the failure, cancels the transition and returns; the panel then reports the stored reason.
    Status = InStatus;
    BeginReturn(true);
}

EModeReturnRequest FGameModeFlow::RequestReturn()
{
    if (State == EGameModeState::Building || State == EGameModeState::Returning)
    {
        return EModeReturnRequest::Ignored;
    }

    if (State == EGameModeState::Exploring)
    {
        // Exploration owns its own play-end flow; the controller does not tear the world down itself.
        return EModeReturnRequest::EndExploration;
    }

    BeginReturn(false);
    return EModeReturnRequest::Returning;
}

void FGameModeFlow::NotifyExplorationEnded()
{
    if (State != EGameModeState::Exploring)
    {
        return;
    }

    BeginReturn(false);
}

void FGameModeFlow::NotifyReturnFinished()
{
    if (State != EGameModeState::Returning)
    {
        return;
    }

    LoadedModeScenes = 0;
    State = bFailedTransition ? EGameModeState::Failed : EGameModeState::Building;
    if (!bFailedTransition)
    {
        Status.Reset();
    }
}

void FGameModeFlow::BeginReturn(bool bFailed)
{
    bFailedTransition = bFailed;
    State = EGameModeState::Returning;
}
}
