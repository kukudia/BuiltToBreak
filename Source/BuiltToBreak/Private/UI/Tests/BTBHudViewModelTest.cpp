// Covers the HUD view model's formatting and visibility rules without creating Slate widgets.
#include "UI/BTBHudViewModel.h"
#include "UI/BTBPrompt.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBHudViewModelTest, "BTB.UI.HudViewModel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBHudViewModelTest::RunTest(const FString& Parameters)
{
    UBTBHudViewModel* Model = NewObject<UBTBHudViewModel>();
    FBTBHudSnapshot Snapshot;
    Snapshot.HullCurrent = 75.0f;
    Snapshot.HullMax = 100.0f;
    Snapshot.TargetsDestroyed = 1;
    Snapshot.TargetsToWin = 3;
    Snapshot.TargetDistanceM = 42.0f;
    Snapshot.TargetHullFraction = 0.5f;
    Snapshot.bHasTarget = true;
    Snapshot.bTargetLocked = true;
    Snapshot.bHoverPowered = true;
    Model->Refresh(Snapshot);

    TestEqual(TEXT("Hull fraction is normalized"), Model->GetHullFraction(), 0.75f, 1e-5f);
    TestEqual(TEXT("Hull text shows current and max"), Model->GetHullText().ToString(), FString(TEXT("HULL  75 / 100")));
    TestEqual(TEXT("Targets text shows progress"), Model->GetTargetsText().ToString(), FString(TEXT("TARGETS  1 / 3")));
    TestEqual(TEXT("Hover text follows power"), Model->GetHoverText().ToString(), FString(TEXT("HOVER  ON")));
    TestTrue(TEXT("Target text carries the lock and distance"),
        Model->GetTargetText().ToString().Contains(TEXT("TARGET LOCKED")) &&
        Model->GetTargetText().ToString().Contains(TEXT("42 m")) &&
        Model->GetTargetText().ToString().Contains(TEXT("HULL 50%")));
    TestFalse(TEXT("A healthy mission has no banner"), Model->IsBannerVisible());

    Snapshot.bHasTarget = false;
    Snapshot.bTargetLocked = false;
    Model->Refresh(Snapshot);
    TestEqual(TEXT("No target shows the inbound state"), Model->GetTargetText().ToString(),
        FString(TEXT("NEXT TARGET INBOUND")));

    Snapshot.bMissionComplete = true;
    Model->Refresh(Snapshot);
    TestTrue(TEXT("Completion shows a banner"), Model->IsBannerVisible());
    TestEqual(TEXT("Completion text is stable"), BTB::Prompt::Plain(Model->GetBannerText().ToString()),
        FString(TEXT("TRIAL COMPLETE  |  PRESS R TO FLY AGAIN")));
    TestEqual(TEXT("Target text reports completion"), Model->GetTargetText().ToString(),
        FString(TEXT("MISSION COMPLETE")));

    Snapshot.bCockpitDestroyed = true;
    Snapshot.bMissionComplete = false;
    Model->Refresh(Snapshot);
    TestEqual(TEXT("Loss takes priority over hover"), Model->GetHoverText().ToString(),
        FString(TEXT("HOVER  OFFLINE")));
    TestEqual(TEXT("Loss replaces the inbound target text"), Model->GetTargetText().ToString(),
        FString(TEXT("TRIAL FAILED")));
    TestEqual(TEXT("Loss banner is stable"), BTB::Prompt::Plain(Model->GetBannerText().ToString()),
        FString(TEXT("SHIP LOST  |  PRESS R TO RESTART")));

    FBTBHudSnapshot Empty;
    Model->Refresh(Empty);
    TestEqual(TEXT("A missing hull reports zero"), Model->GetHullFraction(), 0.0f);
    TestEqual(TEXT("Zero max health does not divide by zero"), Model->GetHullText().ToString(),
        FString(TEXT("HULL  0 / 0")));
    return true;
}
#endif
