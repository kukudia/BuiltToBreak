// Covers category/total voice caps, priority preemption, virtual expiry and combat mix gains.
#include "Audio/AudioMix.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Audio;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBAudioMixTest, "BTB.Audio.Mix",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBAudioMixTest::RunTest(const FString& Parameters)
{
    FVoiceLimiter Limiter;
    TestEqual(TEXT("Default total cap is 64"), Limiter.GetLimits().Total, 64);
    TestEqual(TEXT("Default turret cap is eight"), Limiter.GetLimits().PerCategory[static_cast<int32>(EAudioCategory::Turret)], 8);

    TArray<int32> Ids;
    for (int32 Index = 0; Index < 8; ++Index)
    {
        Ids.Add(Limiter.Request(EAudioCategory::Turret, 0.2f, 0.0));
    }
    TestEqual(TEXT("Eight turret voices are admitted"), Limiter.GetActiveCount(), 8);
    TestTrue(TEXT("Every admitted voice has an id"), !Ids.Contains(INDEX_NONE));
    TestEqual(TEXT("The ninth turret voice is dropped"), Limiter.Request(EAudioCategory::Turret, 0.2f, 0.0), INDEX_NONE);
    TestEqual(TEXT("The dropped voice is virtualized"), Limiter.GetVirtualCount(), 1);
    TestEqual(TEXT("The drop counter increments"), Limiter.GetDroppedCount(), 1);
    TestEqual(TEXT("Virtualization is not a hard drop"), Limiter.GetHardDropCount(), 0);

    const int32 HighId = Limiter.Request(EAudioCategory::Turret, 0.9f, 0.01);
    TestTrue(TEXT("A higher-priority voice preempts a low one"), HighId != INDEX_NONE);
    TestEqual(TEXT("The cap still holds after preemption"), Limiter.GetActiveCount(), 8);
    TestEqual(TEXT("The evicted voice counts as dropped"), Limiter.GetDroppedCount(), 2);
    TestEqual(TEXT("Preemption is not a hard drop"), Limiter.GetHardDropCount(), 0);

    for (const int32 Id : Ids)
    {
        Limiter.Release(Id);
    }
    Limiter.Release(HighId);
    TestEqual(TEXT("Release frees the voices"), Limiter.GetActiveCount(), 0);

    Limiter.Update(3.0, 2.0f, 0.0f);
    TestEqual(TEXT("Virtual voices expire"), Limiter.GetVirtualCount(), 0);

    FVoiceLimits Tight = Limiter.GetLimits();
    Tight.Total = 4;
    Tight.PerCategory[static_cast<int32>(EAudioCategory::Hit)] = 32;
    Limiter.SetLimits(Tight);
    for (int32 Index = 0; Index < 4; ++Index)
    {
        TestTrue(TEXT("Requests below the total cap are admitted"),
            Limiter.Request(EAudioCategory::Hit, 0.5f, 0.0) != INDEX_NONE);
    }
    TestEqual(TEXT("The total cap is enforced"), Limiter.GetActiveCount(), 4);
    TestEqual(TEXT("A fifth request is dropped"),
        Limiter.Request(EAudioCategory::Hit, 0.1f, 0.0), INDEX_NONE);
    TestEqual(TEXT("The fifth request is virtual"), Limiter.GetVirtualCount(), 1);

    FVoiceLimits Muted = Limiter.GetLimits();
    Muted.PerCategory[static_cast<int32>(EAudioCategory::UI)] = 0;
    Limiter.SetLimits(Muted);
    TestEqual(TEXT("A zero category cap drops the request"),
        Limiter.Request(EAudioCategory::UI, 1.0f, 0.0), INDEX_NONE);
    TestEqual(TEXT("A disabled category is a hard drop"), Limiter.GetHardDropCount(), 1);

    TestEqual(TEXT("Turret maps to the SFX bus"), GetBusForCategory(EAudioCategory::Turret), EAudioBus::SFX);
    TestEqual(TEXT("Hit maps to the SFX bus"), GetBusForCategory(EAudioCategory::Hit), EAudioBus::SFX);
    TestEqual(TEXT("UI maps to its own bus"), GetBusForCategory(EAudioCategory::UI), EAudioBus::UI);

    FCombatMixer Mixer;
    Mixer.Update(0.0f);
    TestEqual(TEXT("No combat leaves music untouched"), Mixer.GetBusGain(EAudioBus::Music), 0.7f, 1e-5f);
    TestEqual(TEXT("No combat leaves SFX untouched"), Mixer.GetBusGain(EAudioBus::SFX), 0.9f, 1e-5f);
    TestEqual(TEXT("No combat has no compression"), Mixer.GetSfxCompression(), 0.2f, 1e-5f);

    Mixer.Update(1.0f);
    TestEqual(TEXT("Full combat ducks music by six dB"), Mixer.GetMusicDuckDb(), -6.0206f, 0.01f);
    TestEqual(TEXT("Full combat halves music gain"), Mixer.GetBusGain(EAudioBus::Music), 0.35f, 1e-5f);
    TestEqual(TEXT("Full combat raises SFX compression"), Mixer.GetSfxCompression(), 0.8f, 1e-5f);
    TestEqual(TEXT("Full combat raises SFX gain"), Mixer.GetBusGain(EAudioBus::SFX), 0.99f, 1e-5f);
    TestEqual(TEXT("Full combat ducks ambience"), Mixer.GetBusGain(EAudioBus::Ambience), 0.42f, 1e-5f);

    Mixer.Update(2.0f);
    TestEqual(TEXT("Intensity clamps above one"), Mixer.GetCombatIntensity(), 1.0f, 1e-5f);
    Mixer.SetBaseGain(EAudioBus::UI, 0.5f);
    TestEqual(TEXT("Base UI gain is applied immediately"), Mixer.GetBusGain(EAudioBus::UI), 0.5f, 1e-5f);
    return true;
}
#endif
