#include "BTBAudioSubsystem.h"

#include "BTBDynamicSubmix.h"
#include "BTBSynthWave.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundGroups.h"
#include "Sound/SoundSubmix.h"
#include "Stats/Stats.h"

DEFINE_LOG_CATEGORY_STATIC(LogBTBAudio, Log, All);

namespace
{
constexpr int32 MaxLivePlaybacks = 64;

BTB::Audio::EAudioCategory CategoryFor(BTB::Audio::EBTBSfx Sfx)
{
    switch (Sfx)
    {
    case BTB::Audio::EBTBSfx::Fire: return BTB::Audio::EAudioCategory::Turret;
    case BTB::Audio::EBTBSfx::Hit: return BTB::Audio::EAudioCategory::Hit;
    case BTB::Audio::EBTBSfx::Explosion: return BTB::Audio::EAudioCategory::Explosion;
    case BTB::Audio::EBTBSfx::UI: return BTB::Audio::EAudioCategory::UI;
    case BTB::Audio::EBTBSfx::Hover: return BTB::Audio::EAudioCategory::Ambience;
    // Workshop feedback is UI-bus audio so it stays audible while the build HUD owns the cursor.
    case BTB::Audio::EBTBSfx::BuildPlace:
    case BTB::Audio::EBTBSfx::BuildDelete:
    case BTB::Audio::EBTBSfx::BuildRotate:
    case BTB::Audio::EBTBSfx::BuildError: return BTB::Audio::EAudioCategory::UI;
    default: return BTB::Audio::EAudioCategory::UI;
    }
}

float PriorityFor(BTB::Audio::EBTBSfx Sfx)
{
    switch (Sfx)
    {
    case BTB::Audio::EBTBSfx::Explosion: return 1.0f;
    case BTB::Audio::EBTBSfx::Hit: return 0.8f;
    case BTB::Audio::EBTBSfx::UI: return 0.9f;
    case BTB::Audio::EBTBSfx::BuildPlace:
    case BTB::Audio::EBTBSfx::BuildDelete:
    case BTB::Audio::EBTBSfx::BuildRotate:
    case BTB::Audio::EBTBSfx::BuildError: return 0.85f;
    case BTB::Audio::EBTBSfx::Fire: return 0.6f;
    default: return 0.3f;
    }
}
}

void UBTBAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    SynthWaves.SetNum(BTB::Audio::FSynth::GetSfxCount());
    for (int32 Index = 0; Index < SynthWaves.Num(); ++Index)
    {
        SynthWaves[Index] = BTB::Audio::FSynth::Generate(static_cast<BTB::Audio::EBTBSfx>(Index));
    }
    EnsureBuses();
    UE_LOG(LogBTBAudio, Display, TEXT("BTBAudio initialized: %d synth waves, %d live playback limit, 48 kHz"),
        SynthWaves.Num(), MaxLivePlaybacks);
}

void UBTBAudioSubsystem::Deinitialize()
{
    for (FPlayback& Playback : Playbacks)
    {
        if (UAudioComponent* Component = Playback.Component.Get())
        {
            Component->Stop();
        }
    }
    Playbacks.Reset();

    // Runtime submixes are rooted by the audio device while registered. They must not be
    // outered to the PIE GameInstance: PIE teardown marks every GameInstance child as garbage
    // and asserts on rooted objects. They live in the transient package instead, and are
    // unrooted here so the next session can collect them.
    const auto ReleaseSubmix = [](USoundSubmix* Submix)
    {
        if (Submix && Submix->IsRooted())
        {
            Submix->RemoveFromRoot();
        }
    };
    ReleaseSubmix(MasterSubmix);
    for (const TObjectPtr<UBTBDynamicSubmix>& Submix : DynamicBusSubmixes)
    {
        ReleaseSubmix(Submix);
    }
    DynamicBusSubmixes.Reset();
    MasterSubmix = nullptr;
    SFXSubmix = nullptr;
    UISubmix = nullptr;
    MusicSubmix = nullptr;
    AmbienceSubmix = nullptr;
    VoiceSubmix = nullptr;
    SynthWaves.Reset();
    Super::Deinitialize();
}

void UBTBAudioSubsystem::EnsureBuses()
{
    if (bBusesBuilt)
    {
        return;
    }
    DynamicMasterSubmix = NewObject<UBTBDynamicSubmix>(GetTransientPackage(), NAME_None, RF_Transient);
    MasterSubmix = DynamicMasterSubmix;
    DynamicBusSubmixes.Reset();
    for (int32 BusIndex = 0; BusIndex < 5; ++BusIndex)
    {
        UBTBDynamicSubmix* Submix = NewObject<UBTBDynamicSubmix>(GetTransientPackage(), NAME_None, RF_Transient);
        DynamicBusSubmixes.Add(Submix);
    }
    SFXSubmix = DynamicBusSubmixes[0];
    UISubmix = DynamicBusSubmixes[1];
    MusicSubmix = DynamicBusSubmixes[2];
    AmbienceSubmix = DynamicBusSubmixes[3];
    VoiceSubmix = DynamicBusSubmixes[4];

    for (USoundSubmix* Submix : {SFXSubmix.Get(), UISubmix.Get(), MusicSubmix.Get(), AmbienceSubmix.Get(),
        VoiceSubmix.Get()})
    {
        if (Submix)
        {
            // Set the parent directly. DynamicConnect requires a live audio device, which is not
            // guaranteed during subsystem initialization (it is created later in engine startup).
            Submix->SetParentSubmix(MasterSubmix, false);
        }
    }

    Attenuation = NewObject<USoundAttenuation>(this, TEXT("BTBSfxAttenuation"));
    if (Attenuation)
    {
        Attenuation->Attenuation.bAttenuate = true;
        Attenuation->Attenuation.FalloffDistance = 6000.0f;
        Attenuation->Attenuation.AttenuationShapeExtents = FVector(400.0f, 0.0f, 0.0f);
    }
    bBusesBuilt = true;
    ApplyBusGains();
}

USoundSubmix* UBTBAudioSubsystem::GetSubmixForCategory(BTB::Audio::EAudioCategory Category) const
{
    switch (BTB::Audio::GetBusForCategory(Category))
    {
    case BTB::Audio::EAudioBus::SFX: return SFXSubmix;
    case BTB::Audio::EAudioBus::UI: return UISubmix;
    case BTB::Audio::EAudioBus::Music: return MusicSubmix;
    case BTB::Audio::EAudioBus::Ambience: return AmbienceSubmix;
    case BTB::Audio::EAudioBus::Voice: return VoiceSubmix;
    default: return MasterSubmix;
    }
}

void UBTBAudioSubsystem::ApplyBusGains()
{
    UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
    if (!World)
    {
        return;
    }
    const auto Apply = [World, this](USoundSubmix* Submix, BTB::Audio::EAudioBus Bus)
    {
        if (Submix)
        {
            Submix->SetSubmixOutputVolume(World, Mixer.GetBusGain(Bus));
        }
    };
    Apply(MasterSubmix, BTB::Audio::EAudioBus::Master);
    Apply(SFXSubmix, BTB::Audio::EAudioBus::SFX);
    Apply(UISubmix, BTB::Audio::EAudioBus::UI);
    Apply(MusicSubmix, BTB::Audio::EAudioBus::Music);
    Apply(AmbienceSubmix, BTB::Audio::EAudioBus::Ambience);
    Apply(VoiceSubmix, BTB::Audio::EAudioBus::Voice);
}

double UBTBAudioSubsystem::NowSeconds() const
{
    return FPlatformTime::Seconds();
}

void UBTBAudioSubsystem::SetAuditEnabled(bool bEnabled)
{
    bAuditEnabled = bEnabled;
    if (bEnabled)
    {
        ResetAudit();
    }
}

void UBTBAudioSubsystem::ResetAudit()
{
    PeakActiveVoices = Limiter.GetActiveCount();
    PeakVirtualVoices = Limiter.GetVirtualCount();
    CulledCount = 0;
    AuditCalls = 0;
    AuditTotalMs = 0.0;
    AuditMaxMs = 0.0;
}

void UBTBAudioSubsystem::RecordAudit(double StartSeconds)
{
    if (!bAuditEnabled)
    {
        return;
    }
    const double ElapsedMs = (FPlatformTime::Seconds() - StartSeconds) * 1000.0;
    ++AuditCalls;
    AuditTotalMs += ElapsedMs;
    AuditMaxMs = FMath::Max(AuditMaxMs, ElapsedMs);
    PeakActiveVoices = FMath::Max(PeakActiveVoices, Limiter.GetActiveCount());
    PeakVirtualVoices = FMath::Max(PeakVirtualVoices, Limiter.GetVirtualCount());
}

bool UBTBAudioSubsystem::PlaySfx(BTB::Audio::EBTBSfx Sfx, const FVector& Location, bool b2D, float Volume)
{
    const double AuditStart = bAuditEnabled ? FPlatformTime::Seconds() : 0.0;
    const int32 SfxIndex = static_cast<int32>(Sfx);
    if (!SynthWaves.IsValidIndex(SfxIndex) || SynthWaves[SfxIndex].Samples.IsEmpty() ||
        Playbacks.Num() >= MaxLivePlaybacks)
    {
        ++CulledCount;
        RecordAudit(AuditStart);
        return false;
    }
    EnsureBuses();
    const double Now = NowSeconds();
    const BTB::Audio::EAudioCategory Category = CategoryFor(Sfx);
    const int32 VoiceId = Limiter.Request(Category, PriorityFor(Sfx), Now);
    if (VoiceId == INDEX_NONE)
    {
        RecordAudit(AuditStart);
        return false;
    }
    // Stop is asynchronous. A wave belongs to one playback so the mixer can finish
    // draining it without a new voice rewriting its PCM or cursor.
    UBTBSynthWave* Wave = NewObject<UBTBSynthWave>(this);
    const BTB::Audio::FSynthWave& Synth = SynthWaves[SfxIndex];
    Wave->SetSamples(Synth.Samples, Synth.SampleRate);
    Wave->SoundSubmixObject = GetSubmixForCategory(Category);
    Wave->bEnableBaseSubmix = true;

    const float Gain = FMath::Max(0.0f, Volume) * Mixer.GetBusGain(BTB::Audio::GetBusForCategory(Category));
    UAudioComponent* Component = nullptr;
    if (b2D)
    {
        Component = UGameplayStatics::SpawnSound2D(this, Wave, Gain, 1.0f, 0.0f, nullptr, false, true);
    }
    else
    {
        Component = UGameplayStatics::SpawnSoundAtLocation(this, Wave, Location, FRotator::ZeroRotator, Gain, 1.0f,
            0.0f, Attenuation);
    }
    if (!Component)
    {
        // Short 3D sounds outside every listener's attenuation range are culled by design.
        ++CulledCount;
        UE_LOG(LogBTBAudio, Verbose, TEXT("BTBAudio skipped %s at %s (out of range or no device)"),
            BTB::Audio::FSynth::GetName(Sfx), *Location.ToCompactString());
        Limiter.Release(VoiceId);
        RecordAudit(AuditStart);
        return false;
    }

    Playbacks.Add({VoiceId, Now + Synth.DurationSeconds, Component});
    if (PlayedCount < 24)
    {
        ++PlayedCount;
        UE_LOG(LogBTBAudio, Display, TEXT("Played %s voice=%d active=%d virtual=%d dropped=%d"),
            BTB::Audio::FSynth::GetName(Sfx), VoiceId, Limiter.GetActiveCount(), Limiter.GetVirtualCount(),
            Limiter.GetDroppedCount());
    }
    RecordAudit(AuditStart);
    return true;
}

void UBTBAudioSubsystem::SetCombatIntensity(float Intensity)
{
    Mixer.Update(Intensity);
    ApplyBusGains();
}

void UBTBAudioSubsystem::SetBusGain(BTB::Audio::EAudioBus Bus, float Gain)
{
    Mixer.SetBaseGain(Bus, Gain);
    ApplyBusGains();
}

void UBTBAudioSubsystem::Tick(float DeltaTime)
{
    const double Now = NowSeconds();
    for (int32 Index = Playbacks.Num() - 1; Index >= 0; --Index)
    {
        FPlayback& Playback = Playbacks[Index];
        if (Now >= Playback.EndTimeSeconds)
        {
            if (UAudioComponent* Component = Playback.Component.Get())
            {
                Component->Stop();
            }
            Limiter.Release(Playback.VoiceId);
            Playbacks.RemoveAt(Index);
        }
    }
    Limiter.Update(Now, 2.0f, 0.0f);
    if (bAuditEnabled)
    {
        PeakActiveVoices = FMath::Max(PeakActiveVoices, Limiter.GetActiveCount());
        PeakVirtualVoices = FMath::Max(PeakVirtualVoices, Limiter.GetVirtualCount());
    }
}

TStatId UBTBAudioSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UBTBAudioSubsystem, STATGROUP_Tickables);
}
