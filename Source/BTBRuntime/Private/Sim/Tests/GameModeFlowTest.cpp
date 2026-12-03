// Covers the exploration/siege mode flow guards: selection, single transition, failure return, play end and the
// build-input gate. Scene loading itself is the world layer's responsibility and is not exercised here.
#include "Sim/GameModeFlow.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Sim;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSimGameModeFlowTest, "BTB.Sim.GameModeFlow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSimGameModeFlowTest::RunTest(const FString& Parameters)
{
    FGameModeFlow Flow;
    FString Reason;
    TestTrue(TEXT("A new flow starts in building"), Flow.GetState() == EGameModeState::Building);
    TestFalse(TEXT("Building does not block placement"), Flow.BlocksBuildInput());
    TestFalse(TEXT("Building is not a transition"), Flow.IsTransitioning());
    TestEqual(TEXT("No mode scene is loaded"), Flow.GetLoadedModeSceneCount(), 0);

    // Selection is only available from building and only when the build session is idle.
    TestFalse(TEXT("A busy build session refuses selection"), Flow.ShowSelection(true, Reason));
    TestTrue(TEXT("The busy rejection is explained"), Reason.Contains(TEXT("build operation")));
    TestTrue(TEXT("The flow stays in building"), Flow.GetState() == EGameModeState::Building);

    TestTrue(TEXT("An idle build session opens the panel"), Flow.ShowSelection(false, Reason));
    TestTrue(TEXT("The panel state is choosing"), Flow.GetState() == EGameModeState::Choosing);
    TestTrue(TEXT("Choosing blocks placement"), Flow.BlocksBuildInput());
    TestFalse(TEXT("Selection cannot reopen while choosing"), Flow.ShowSelection(false, Reason));
    TestTrue(TEXT("The flow keeps choosing"), Flow.GetState() == EGameModeState::Choosing);

    // Exploration requires a playable construction; the failed request must not consume the selection.
    FModeSelectRequest Exploration;
    Exploration.Target = EGameModeTarget::Exploration;
    Exploration.bCanStartPlay = false;
    Exploration.NotReadyReason = TEXT("Place a cockpit before playing.");
    TestFalse(TEXT("Exploration without a cockpit is rejected"), Flow.Select(Exploration, Reason));
    TestTrue(TEXT("The play-ready rejection is surfaced"), Reason.Contains(TEXT("cockpit")));
    TestTrue(TEXT("The selection state is kept"), Flow.GetState() == EGameModeState::Choosing);
    TestTrue(TEXT("The panel shows the rejection"), Flow.GetStatus().Contains(TEXT("cockpit")));

    // Siege skips the play-ready check and enters the single loading transition.
    FModeSelectRequest Siege;
    Siege.Target = EGameModeTarget::Siege;
    Siege.bCanStartPlay = false;
    TestTrue(TEXT("Siege loads without a cockpit check"), Flow.Select(Siege, Reason));
    TestTrue(TEXT("The flow enters loading"), Flow.GetState() == EGameModeState::Loading);
    TestTrue(TEXT("Loading is a transition"), Flow.IsTransitioning());
    TestTrue(TEXT("The target is siege"), Flow.GetTarget() == EGameModeTarget::Siege);
    TestTrue(TEXT("The loading status names siege"), Flow.GetStatus().Contains(TEXT("Siege")));
    TestEqual(TEXT("No scene is loaded yet"), Flow.GetLoadedModeSceneCount(), 0);
    TestFalse(TEXT("A second selection is refused during loading"), Flow.Select(Siege, Reason));
    TestFalse(TEXT("Selection cannot reopen during loading"), Flow.ShowSelection(false, Reason));

    Flow.NotifyLoadSucceeded();
    TestTrue(TEXT("The flow enters siege"), Flow.GetState() == EGameModeState::Siege);
    TestTrue(TEXT("Siege blocks placement"), Flow.BlocksBuildInput());
    TestEqual(TEXT("Exactly one mode scene is loaded"), Flow.GetLoadedModeSceneCount(), 1);
    TestFalse(TEXT("Siege is not a transition"), Flow.IsTransitioning());

    // Returning from siege is immediate and finishes in building.
    TestTrue(TEXT("Returning from siege starts a return"), Flow.RequestReturn() == EModeReturnRequest::Returning);
    TestTrue(TEXT("The flow enters returning"), Flow.GetState() == EGameModeState::Returning);
    TestTrue(TEXT("Returning blocks placement"), Flow.BlocksBuildInput());
    TestFalse(TEXT("Returning ignores a second request"), Flow.RequestReturn() == EModeReturnRequest::Returning);
    TestTrue(TEXT("The duplicate return is ignored"), Flow.GetState() == EGameModeState::Returning);
    Flow.NotifyReturnFinished();
    TestTrue(TEXT("A clean return restores building"), Flow.GetState() == EGameModeState::Building);
    TestEqual(TEXT("Returning unloads the mode scene"), Flow.GetLoadedModeSceneCount(), 0);
    TestTrue(TEXT("The clean status is cleared"), Flow.GetStatus().IsEmpty());

    // Exploration returns through the world's play-end path.
    TestTrue(TEXT("The panel reopens"), Flow.ShowSelection(false, Reason));
    FModeSelectRequest Ready;
    Ready.Target = EGameModeTarget::Exploration;
    Ready.bCanStartPlay = true;
    TestTrue(TEXT("Exploration loads"), Flow.Select(Ready, Reason));
    Flow.NotifyLoadSucceeded();
    TestTrue(TEXT("The flow enters exploration"), Flow.GetState() == EGameModeState::Exploring);
    TestFalse(TEXT("Exploring keeps placement available"), Flow.BlocksBuildInput());
    TestEqual(TEXT("Exploration keeps its scene loaded"), Flow.GetLoadedModeSceneCount(), 1);
    TestTrue(TEXT("Exploration defers the return to the world"), Flow.RequestReturn() == EModeReturnRequest::EndExploration);
    TestTrue(TEXT("The flow keeps exploring until play ends"), Flow.GetState() == EGameModeState::Exploring);
    Flow.NotifyExplorationEnded();
    TestTrue(TEXT("Play end starts the return"), Flow.GetState() == EGameModeState::Returning);
    Flow.NotifyReturnFinished();
    TestTrue(TEXT("Exploration returns to building"), Flow.GetState() == EGameModeState::Building);

    // Load failure returns and ends in the failed panel, and a retry is allowed from there.
    Flow.ShowSelection(false, Reason);
    TestTrue(TEXT("Siege loads again"), Flow.Select(Siege, Reason));
    Flow.NotifyLoadFailed(TEXT("Scene is not enabled in Build Settings"));
    TestTrue(TEXT("A load failure enters returning"), Flow.GetState() == EGameModeState::Returning);
    TestTrue(TEXT("The failed transition is recorded"), Flow.HasFailedTransition());
    Flow.NotifyReturnFinished();
    TestTrue(TEXT("A failed return stops in the failed panel"), Flow.GetState() == EGameModeState::Failed);
    TestTrue(TEXT("Failed blocks placement"), Flow.BlocksBuildInput());
    TestEqual(TEXT("The failed load leaves no mode scene"), Flow.GetLoadedModeSceneCount(), 0);
    TestTrue(TEXT("The failure reason survives the return"), Flow.GetStatus().Contains(TEXT("Build Settings")));
    TestTrue(TEXT("A failed panel can retry"), Flow.Select(Siege, Reason));
    TestTrue(TEXT("The retry reloads"), Flow.GetState() == EGameModeState::Loading);
    Flow.NotifyLoadSucceeded();
    TestTrue(TEXT("The retry enters siege"), Flow.GetState() == EGameModeState::Siege);

    // Late notifications from a cancelled load never overwrite an active state.
    Flow.RequestReturn();
    Flow.NotifyReturnFinished();
    Flow.NotifyLoadSucceeded();
    TestTrue(TEXT("A late load success is ignored after returning"), Flow.GetState() == EGameModeState::Building);
    TestEqual(TEXT("The late success does not open a scene"), Flow.GetLoadedModeSceneCount(), 0);

    Flow.NotifyExplorationEnded();
    TestTrue(TEXT("Exploration end outside exploration is ignored"), Flow.GetState() == EGameModeState::Building);
    Flow.NotifyLoadFailed(TEXT("stale"));
    TestTrue(TEXT("A stale load failure is ignored"), Flow.GetState() == EGameModeState::Building);
    return true;
}
#endif
