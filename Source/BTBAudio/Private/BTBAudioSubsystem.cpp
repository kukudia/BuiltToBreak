// PlaySfx owns bounded components. Scene changes share the same limiter and live volume controls.
#include "BTBAudioSubsystem.h"

#include "Sound/SoundWave.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundGroups.h"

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
    case BTB::Audio::EBTBSfx::Dig:
    case BTB::Audio::EBTBSfx::Fill:
    case BTB::Audio::EBTBSfx::Hit: return BTB::Audio::EAudioCategory::Hit;
    case BTB::Audio::EBTBSfx::Explosion: return BTB::Audio::EAudioCategory::Explosion;
    case BTB::Audio::EBTBSfx::UI: return BTB::Audio::EAudioCategory::UI;
    case BTB::Audio::EBTBSfx::Menu:
    case BTB::Audio::EBTBSfx::Explore:
    case BTB::Audio::EBTBSfx::Battle: return BTB::Audio::EAudioCategory::Music;
    case BTB::Audio::EBTBSfx::Wind:
    case BTB::Audio::EBTBSfx::Hangar:
    case BTB::Audio::EBTBSfx::Engine:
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
    Playbacks.Reserve(MaxLivePlaybacks);
    for (int32 Index = 0; Index < static_cast<int32>(BTB::Audio::EBTBSfx::Count); ++Index)
    {
        Waves.Add(BTB::Audio::LoadWave(static_cast<BTB::Audio::EBTBSfx>(Index)));
    }
    // Distances are in cm. Keep the close field small even for events audible across the island.
    const auto MakeRange = [this](float OuterCm)
    {
        auto* Range = NewObject<USoundAttenuation>(this);
        auto& Settings = Range->Attenuation;
        Settings.bAttenuate = true;
        Settings.AttenuationShapeExtents = FVector(400.0f, 0.0f, 0.0f);
        Settings.FalloffDistance = OuterCm - 400.0f;
        Settings.bAttenuateWithLPF = true;
        Settings.LPFRadiusMin = 1800.0f;
        Settings.LPFRadiusMax = OuterCm * 0.85f;
        Settings.LPFFrequencyAtMin = 9000.0f;
        Settings.LPFFrequencyAtMax = 950.0f;
        return Range;
    };
    Attenuation = MakeRange(16000.0f);
    FireRange = MakeRange(30000.0f);
    BlastRange = MakeRange(50000.0f);
}

void UBTBAudioSubsystem::StopAll()
{
    for (const FPlayback& Playback : Playbacks)
    {
        if (auto* Component = Playback.Component.Get())
        {
            Component->Stop();
        }
        Limiter.Release(Playback.VoiceId);
    }
    Playbacks.Reset();
    CurrentScene.Reset();
}

void UBTBAudioSubsystem::Deinitialize()
{
    StopAll();
    Waves.Reset();
    Super::Deinitialize();
}

// Sound Waves are shared between PIE worlds. Never mutate their submix or volume per session.
float UBTBAudioSubsystem::GainFor(BTB::Audio::EBTBSfx Sound, float Volume) const
{
    return Volume * Mixer.GetBusGain(BTB::Audio::EAudioBus::Master)
        * Mixer.GetBusGain(BTB::Audio::GetBusForCategory(CategoryFor(Sound)));
}

void UBTBAudioSubsystem::ApplyBusGains()
{
    for (const FPlayback& Playback : Playbacks)
    {
        if (auto* Component = Playback.Component.Get())
        {
            Component->SetVolumeMultiplier(GainFor(Playback.Sound, Playback.Volume));
        }
    }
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
    if (Sfx == BTB::Audio::EBTBSfx::Cargo)
    {
        if (NowSeconds() - LastCargoTime < 0.35)
        {
            return false;
        }
        LastCargoTime = NowSeconds();
    }
    const int32 SfxIndex = static_cast<int32>(Sfx);
    if (!Waves.IsValidIndex(SfxIndex) || !Waves[SfxIndex] ||
        Playbacks.Num() >= MaxLivePlaybacks)
    {
        ++CulledCount;
        RecordAudit(AuditStart);
        return false;
    }

    const double Now = NowSeconds();
    const BTB::Audio::EAudioCategory Category = CategoryFor(Sfx);
    const int32 VoiceId = Limiter.Request(Category, PriorityFor(Sfx), Now);
    if (VoiceId == INDEX_NONE)
    {
        RecordAudit(AuditStart);
        return false;
    }
    USoundWave* Wave = Waves[SfxIndex];
    Volume = FMath::Max(0.0f, Volume);
    const float Gain = GainFor(Sfx, Volume);
    UAudioComponent* Component = nullptr;
    if (b2D)
    {
        Component = UGameplayStatics::SpawnSound2D(this, Wave, Gain, 1.0f, 0.0f, nullptr, false, true);
    }
    else
    {
        using BTB::Audio::EAudioCategory;
        auto* Range = Category == EAudioCategory::Explosion ? BlastRange.Get() :
            Category == EAudioCategory::Turret ? FireRange.Get() : Attenuation.Get();
        // Decorrelate simultaneous transients without touching the simulation RNG.
        const int32 Voices = Limiter.GetCategoryActive(Category);
        const float Scale = Category == EAudioCategory::Explosion ? 1.0f / FMath::Sqrt(float(Voices)) : 1.0f;
        const float Pitch = 0.94f + 0.02f * (VoiceId % 5);
        Component = UGameplayStatics::SpawnSoundAtLocation(this, Wave, Location, FRotator::ZeroRotator,
            Gain * Scale, Pitch, 0.0f, Range);
        Volume *= Scale;
    }
    if (!Component)
    {
        // Short 3D sounds outside every listener's attenuation range are culled by design.
        ++CulledCount;
        UE_LOG(LogBTBAudio, Verbose, TEXT("BTBAudio skipped %s at %s (out of range or no device)"),
            BTB::Audio::GetName(Sfx), *Location.ToCompactString());
        Limiter.Release(VoiceId);
        RecordAudit(AuditStart);
        return false;
    }

    Playbacks.Add({VoiceId, Sfx, Volume, Component});
    if (PlayedCount < 24 && UE_LOG_ACTIVE(LogBTBAudio, Verbose))
    {
        ++PlayedCount;
        UE_LOG(LogBTBAudio, Verbose, TEXT("Played %s voice=%d active=%d virtual=%d dropped=%d"),
            BTB::Audio::GetName(Sfx), VoiceId, Limiter.GetActiveCount(), Limiter.GetVirtualCount(),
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
    Mixer.Update(Mixer.GetCombatIntensity());
    ApplyBusGains();
}

void UBTBAudioSubsystem::Tick(float DeltaTime)
{
    const double Now = NowSeconds();
    for (int32 Index = Playbacks.Num() - 1; Index >= 0; --Index)
    {
        FPlayback& Playback = Playbacks[Index];
        if (!Playback.Component.IsValid() || !Playback.Component->IsPlaying())
        {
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

void UBTBAudioSubsystem::Notify(const UObject* Context, BTB::Audio::EBTBSfx Sfx)
{
    if (auto* Instance = UGameplayStatics::GetGameInstance(Context))
    {
        if (auto* Audio = Instance->GetSubsystem<UBTBAudioSubsystem>())
        {
            Audio->PlaySfx(Sfx, FVector::ZeroVector, true);
        }
    }
}

void UBTBAudioSubsystem::SetScene(BTB::Audio::EScene Scene, float SpeedCmPerSec)
{
    using namespace BTB::Audio;
    if (SceneWorld.Get() != GetWorld())
    {
        StopAll();
        SceneWorld = GetWorld();
    }
    const bool bBattle = Scene == EScene::Battle;
    const bool bIndoor = Scene == EScene::Menu || Scene == EScene::Workshop;
    const EBTBSfx Music = bBattle ? EBTBSfx::Battle : bIndoor ? EBTBSfx::Menu : EBTBSfx::Explore;
    const EBTBSfx Room = bIndoor ? EBTBSfx::Hangar : EBTBSfx::Wind;
    const bool bEngine = SpeedCmPerSec >= 0.0f;
    const float Speed = FMath::Clamp(SpeedCmPerSec / 4500.0f, 0.0f, 1.0f);
    if (!CurrentScene.IsSet() || CurrentScene.GetValue() != Scene)
    {
        UE_LOG(LogBTBAudio, Display, TEXT("Scene %d: %s / %s"), static_cast<int32>(Scene),
            BTB::Audio::GetName(Music), BTB::Audio::GetName(Room));
        CurrentScene = Scene;
        SetCombatIntensity(bBattle ? 0.75f : 0.0f);
        if (bBattle || Scene == EScene::Victory || Scene == EScene::Defeat || Scene == EScene::Returning)
        {
            PlaySfx(bBattle ? EBTBSfx::Launch : Scene == EScene::Defeat ? EBTBSfx::Defeat :
                EBTBSfx::Victory, FVector::ZeroVector, true);
        }
    }

    // Preserve the playhead when two scenes share a layer. One-shots can finish across transitions.
    bool bHasMusic = false;
    bool bHasRoom = false;
    bool bHasEngine = false;
    for (int32 Index = Playbacks.Num() - 1; Index >= 0; --Index)
    {
        FPlayback& P = Playbacks[Index];
        if (P.Sound < EBTBSfx::Menu)
        {
            continue;
        }
        auto* C = P.Component.Get();
        if (!C || (P.Sound != Music && P.Sound != Room && !(bEngine && P.Sound == EBTBSfx::Engine)))
        {
            if (C)
            {
                C->FadeOut(0.25f, 0.0f);
            }
            Limiter.Release(P.VoiceId);
            Playbacks.RemoveAtSwap(Index);
            continue;
        }
        bHasMusic |= P.Sound == Music;
        bHasRoom |= P.Sound == Room;
        if (P.Sound == EBTBSfx::Engine)
        {
            bHasEngine = true;
            P.Volume = 0.13f + Speed * 0.32f;
            C->SetVolumeMultiplier(GainFor(P.Sound, P.Volume));
            C->SetPitchMultiplier(0.8f + Speed * 0.65f);
        }
    }
    if (!bHasMusic)
    {
        PlaySfx(Music, FVector::ZeroVector, true, 0.48f);
    }
    if (!bHasRoom)
    {
        PlaySfx(Room, FVector::ZeroVector, true, 0.24f);
    }
    if (bEngine && !bHasEngine)
    {
        PlaySfx(EBTBSfx::Engine, FVector::ZeroVector, true, 0.13f);
    }
}
