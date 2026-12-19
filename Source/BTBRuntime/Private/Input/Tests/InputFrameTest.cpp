// Covers frame layout, byte quantization and the replay/delay ring.
#include "Input/InputFrame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Input;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBInputFrameTest, "BTB.Input.Frame",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBInputFrameTest::RunTest(const FString& Parameters)
{
    TestEqual(TEXT("Frame stays an 8-byte replay contract"), static_cast<int32>(sizeof(FInputFrame)), 8);
    TestEqual(TEXT("Quantize keeps full positive scale"), FInputFrame::Quantize(1.0f), int8(127));
    TestEqual(TEXT("Quantize keeps full negative scale"), FInputFrame::Quantize(-1.0f), int8(-127));
    TestEqual(TEXT("Quantize clamps above one"), FInputFrame::Quantize(2.0f), int8(127));
    TestEqual(TEXT("Quantize clamps below minus one"), FInputFrame::Quantize(-2.0f), int8(-127));
    TestEqual(TEXT("Quantize rounds half away from zero"), FInputFrame::Quantize(0.5f), int8(64));
    TestEqual(TEXT("Quantize keeps zero"), FInputFrame::Quantize(0.0f), int8(0));
    TestEqual(TEXT("Positive one round trips"), FInputFrame::Dequantize(127), 1.0f, 1e-6f);
    TestEqual(TEXT("Negative one round trips"), FInputFrame::Dequantize(-127), -1.0f, 1e-6f);
    TestEqual(TEXT("Throttle full"), FInputFrame::QuantizeThrottle(1.0f), uint8(255));
    TestEqual(TEXT("Throttle clamps"), FInputFrame::QuantizeThrottle(-1.0f), uint8(0));

    FInputFrame Frame = FInputFrame::FromAnalog(0.5f, -0.25f, 0.0f, 1.0f, 0.5f,
        static_cast<uint16>(EInputButton::Fire) | static_cast<uint16>(EInputButton::Brake), EInputMode::Build);
    TestTrue(TEXT("Fire is set"), Frame.HasButton(EInputButton::Fire));
    TestTrue(TEXT("Brake is set"), Frame.HasButton(EInputButton::Brake));
    TestFalse(TEXT("Hover is clear"), Frame.HasButton(EInputButton::Hover));
    TestEqual(TEXT("Move X survives quantization"), static_cast<float>(Frame.GetMoveAxis().X), 0.5f, 0.01f);
    TestEqual(TEXT("Move Y survives quantization"), static_cast<float>(Frame.GetMoveAxis().Y), -0.25f, 0.01f);
    TestEqual(TEXT("Look Y survives quantization"), static_cast<float>(Frame.GetLookAxis().Y), 1.0f, 1e-6f);
    TestEqual(TEXT("Throttle survives quantization"), Frame.GetThrottle01(), 0.5f, 0.01f);
    TestEqual(TEXT("Mode is carried"), static_cast<int32>(Frame.GetMode()), static_cast<int32>(EInputMode::Build));
    Frame.SetButton(EInputButton::Hover, true);
    TestTrue(TEXT("Button set works"), Frame.HasButton(EInputButton::Hover));
    Frame.SetButton(EInputButton::Hover, false);
    TestFalse(TEXT("Button clear works"), Frame.HasButton(EInputButton::Hover));
    Frame.SetButton(EInputButton::RollRight, true);
    TestEqual(TEXT("Right roll is positive"), Frame.GetRollAxis(), 1.0f);
    Frame.SetButton(EInputButton::RollRight, false);
    Frame.SetButton(EInputButton::RollLeft, true);
    TestEqual(TEXT("Left roll is negative"), Frame.GetRollAxis(), -1.0f);

    FInputRing Ring;
    FInputFrame Sample;
    TestFalse(TEXT("An empty ring has no delayed frame"), Ring.GetDelayed(0, Sample));
    for (int32 Index = 0; Index < 6; ++Index)
    {
        FInputFrame Pushed;
        Pushed.MoveX = static_cast<int8>(Index);
        Ring.Push(Pushed);
    }
    TestEqual(TEXT("The ring caps at its depth"), Ring.Num(), FInputRing::Depth);
    TestTrue(TEXT("Newest frame is readable"), Ring.GetDelayed(0, Sample));
    TestEqual(TEXT("Newest frame is the last push"), Sample.MoveX, int8(5));
    TestTrue(TEXT("Frame age three is readable"), Ring.GetDelayed(3, Sample));
    TestEqual(TEXT("Frame age three is three pushes back"), Sample.MoveX, int8(2));
    TestFalse(TEXT("Frame age four is unavailable"), Ring.GetDelayed(4, Sample));
    return true;
}
#endif
