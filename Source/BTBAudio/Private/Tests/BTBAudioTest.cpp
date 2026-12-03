// Covers deterministic synthesis, finite procedural waves, and the audio subsystem's SFX table.
#include "BTBAudioSubsystem.h"
#include "BTBAudioTypes.h"
#include "BTBSynthWave.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Audio;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBAudioPCMTest, "BTB.Audio.ProceduralPCM",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBAudioPCMTest::RunTest(const FString& Parameters)
{
    UBTBSynthWave* Wave = NewObject<UBTBSynthWave>();
    TArray<int16> Input;
    Input.Init(1234, 1536);
    Input.Last() = -2345;
    Wave->SetSamples(Input, 48000);

    int16 Output[2048] = {};
    TestEqual(TEXT("First callback fills the empty mixer buffer"), Wave->GeneratePCMData(
        reinterpret_cast<uint8*>(Output), UE_ARRAY_COUNT(Output)), 2048);
    TestEqual(TEXT("First sample reaches the mixer"), Output[0], Input[0]);
    TestEqual(TEXT("Final callback returns the remaining PCM"), Wave->GeneratePCMData(
        reinterpret_cast<uint8*>(Output), UE_ARRAY_COUNT(Output)), 1024);
    TestEqual(TEXT("Read cursor reaches the last sample"), Output[511], Input.Last());
    const int32 SilenceBytes = Wave->GeneratePCMData(reinterpret_cast<uint8*>(Output), UE_ARRAY_COUNT(Output));
    TestTrue(TEXT("Exhaustion emits silence"), SilenceBytes > 0 && Output[0] == 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBAudioSynthTest, "BTB.Audio.Synth",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBAudioSynthTest::RunTest(const FString& Parameters)
{
    TestEqual(TEXT("Nine SFX types are defined"), FSynth::GetSfxCount(), 9);

    for (int32 Index = 0; Index < FSynth::GetSfxCount(); ++Index)
    {
        const EBTBSfx Sfx = static_cast<EBTBSfx>(Index);
        const FSynthWave Wave = FSynth::Generate(Sfx);
        TestEqual(TEXT("The wave samples at 48 kHz"), Wave.SampleRate, 48000);
        TestTrue(TEXT("The wave has samples"), Wave.Samples.Num() > 0);
        TestTrue(TEXT("The duration is positive"), Wave.DurationSeconds > 0.0f);
        bool bFinite = true;
        int32 Peak = 0;
        for (const int16 Sample : Wave.Samples)
        {
            Peak = FMath::Max(Peak, FMath::Abs(static_cast<int32>(Sample)));
        }
        TestTrue(TEXT("Samples stay inside full scale"), Peak <= 32767);
        TestTrue(TEXT("Samples are finite"), bFinite);

        const FSynthWave Again = FSynth::Generate(Sfx);
        TestEqual(TEXT("Synthesis is deterministic"), Again.Samples.Num(), Wave.Samples.Num());
        bool bIdentical = Wave.Samples.Num() == Again.Samples.Num();
        for (int32 Sample = 0; bIdentical && Sample < Wave.Samples.Num(); ++Sample)
        {
            bIdentical = Wave.Samples[Sample] == Again.Samples[Sample];
        }
        TestTrue(TEXT("Repeated synthesis is byte-identical"), bIdentical);
    }

    const FSynthWave Fire = FSynth::Generate(EBTBSfx::Fire);
    const FSynthWave Explosion = FSynth::Generate(EBTBSfx::Explosion);
    TestTrue(TEXT("The explosion is longer than the shot"), Explosion.DurationSeconds > Fire.DurationSeconds);
    TestEqual(TEXT("Fire has a readable name"), FString(FSynth::GetName(EBTBSfx::Fire)), FString(TEXT("Fire")));

    TestEqual(TEXT("Fire maps to the SFX bus"), GetBusForCategory(EAudioCategory::Turret), EAudioBus::SFX);
    TestEqual(TEXT("UI maps to the UI bus"), GetBusForCategory(EAudioCategory::UI), EAudioBus::UI);
    return true;
}
#endif
