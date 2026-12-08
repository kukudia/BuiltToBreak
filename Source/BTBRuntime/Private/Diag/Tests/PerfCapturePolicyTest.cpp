// Covers capture warmup, P95/spike triggers, cooldown dedupe and the rolling window.
#include "Diag/PerfCapturePolicy.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Diag;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBPerfCapturePolicyTest, "BTB.Diag.PerfCapturePolicy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBPerfCapturePolicyTest::RunTest(const FString& Parameters)
{
    FPerfCaptureSettings Settings;
    Settings.WindowFrames = 200;
    Settings.MinSamples = 20;
    Settings.CooldownSeconds = 5.0f;
    FPerfCapturePolicy Policy(Settings);

    for (int32 Index = 0; Index < 10; ++Index)
    {
        Policy.AddFrame(10.0);
    }
    TestFalse(TEXT("Capture waits for the minimum sample count"), Policy.ShouldCapture(100.0));

    for (int32 Index = 0; Index < 10; ++Index)
    {
        Policy.AddFrame(10.0);
    }
    TestFalse(TEXT("A healthy window does not capture"), Policy.ShouldCapture(100.0));
    TestEqual(TEXT("P95 of a healthy window is ten"), Policy.GetP95Ms(), 10.0, 0.01);

    for (int32 Index = 0; Index < 20; ++Index)
    {
        Policy.AddFrame(20.0);
    }
    TestTrue(TEXT("A slow P95 triggers a capture"), Policy.ShouldCapture(100.0));
    Policy.MarkCaptured(100.0);
    TestEqual(TEXT("A capture is recorded"), Policy.GetCaptureCount(), 1);
    TestFalse(TEXT("Cooldown dedupes the same event"), Policy.ShouldCapture(101.0));
    TestTrue(TEXT("The capture re-arms after cooldown"), Policy.ShouldCapture(105.0));

    Policy.Reset();
    TestEqual(TEXT("Reset clears samples"), Policy.GetSampleCount(), 0);
    for (int32 Index = 0; Index < 20; ++Index)
    {
        Policy.AddFrame(10.0);
    }
    Policy.AddFrame(30.0);
    TestTrue(TEXT("A single spike triggers a capture"), Policy.ShouldCapture(0.0));
    TestEqual(TEXT("The worst frame is tracked"), Policy.GetWorstMs(), 30.0, 0.01);

    Policy.Reset();
    Settings.WindowFrames = 5;
    FPerfCapturePolicy Windowed(Settings);
    for (int32 Index = 0; Index < 10; ++Index)
    {
        Windowed.AddFrame(Index < 5 ? 30.0 : 8.0);
    }
    TestEqual(TEXT("The rolling window keeps only the newest frames"), Windowed.GetSampleCount(), 5);
    TestEqual(TEXT("Old spikes fall out of the window"), Windowed.GetP95Ms(), 8.0, 0.01);

    FPerfCapturePolicy Ignored;
    Ignored.AddFrame(-1.0);
    Ignored.AddFrame(0.0);
    Ignored.AddFrame(FMath::Sqrt(-1.0));
    TestEqual(TEXT("Invalid frame times are ignored"), Ignored.GetSampleCount(), 0);
    return true;
}
#endif
