// Covers the AI pilot's shared input path and its range/orbit/fire decisions.
#include "Sim/FleetPilot.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::AI;

namespace
{
FFleetUnitView MakeView(float DistanceCm, bool bVisible = true, int32 Slot = 0)
{
    FFleetUnitView View;
    View.LocationCm = FVector::ZeroVector;
    View.TargetLocationCm = FVector(DistanceCm, 0.0, 0.0);
    View.bTargetVisible = bVisible;
    View.Slot = Slot;
    return View;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBFleetPilotTest, "BTB.AI.FleetPilot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBFleetPilotTest::RunTest(const FString& Parameters)
{
    const FFleetCommand Far = FFleetPilot::Evaluate(MakeView(12000.0f));
    TestTrue(TEXT("A far target is approached"), Far.Frame.GetMoveAxis().X > 0.5f);
    TestTrue(TEXT("The pilot leaves the hover edge to mission setup"),
        !Far.Frame.HasButton(BTB::Input::EInputButton::Hover));
    TestTrue(TEXT("A far target is outside fire range"), !Far.Frame.HasButton(BTB::Input::EInputButton::Fire));
    TestEqual(TEXT("The pilot faces the target"), Far.ViewYawDegrees, 0.0f, 0.01f);

    const FFleetCommand InBand = FFleetPilot::Evaluate(MakeView(6500.0f));
    TestTrue(TEXT("A visible in-range target is fired on"), InBand.Frame.HasButton(BTB::Input::EInputButton::Fire));
    TestTrue(TEXT("Forward input stays inside the band"), FMath::Abs(InBand.Frame.GetMoveAxis().X) < 0.2f);

    const FFleetCommand Hidden = FFleetPilot::Evaluate(MakeView(5000.0f, false));
    TestFalse(TEXT("An occluded target is not fired on"), Hidden.Frame.HasButton(BTB::Input::EInputButton::Fire));
    TestTrue(TEXT("A close hidden target is backed away from"), Hidden.Frame.GetMoveAxis().X < 0.0f);

    const FFleetCommand Odd = FFleetPilot::Evaluate(MakeView(7000.0f, true, 1));
    const FFleetCommand Even = FFleetPilot::Evaluate(MakeView(7000.0f, true, 0));
    TestTrue(TEXT("Orbit sides alternate by slot"), Even.Frame.GetMoveAxis().Y > 0.0f && Odd.Frame.GetMoveAxis().Y < 0.0f);

    FFleetUnitView Behind;
    Behind.TargetLocationCm = FVector(-1000.0f, 0.0f, 0.0f);
    const FFleetCommand Turned = FFleetPilot::Evaluate(Behind);
    TestEqual(TEXT("A target behind faces 180 degrees"), FMath::Abs(Turned.ViewYawDegrees), 180.0f, 0.01f);

    const FFleetCommand Again = FFleetPilot::Evaluate(MakeView(12000.0f));
    TestEqual(TEXT("Identical views produce identical bytes"), Again.Frame.Buttons, Far.Frame.Buttons);
    TestEqual(TEXT("Identical views produce identical move X"), Again.Frame.MoveX, Far.Frame.MoveX);
    TestEqual(TEXT("Identical views produce identical yaw"), Again.ViewYawDegrees, Far.ViewYawDegrees);
    return true;
}
#endif
