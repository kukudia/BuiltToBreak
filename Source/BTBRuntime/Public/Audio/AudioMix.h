// Pure audio policy: per-category voice limits, priority preemption, virtual voices and the
// CombatIntensity -> bus/mix mapping used by the audio subsystem.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Audio
{
enum class EAudioCategory : uint8
{
    Music = 0,
    Turret,
    Explosion,
    Hit,
    UI,
    Ambience,
    Voice,
    Count,
};

enum class EAudioBus : uint8
{
    Master = 0,
    Music,
    SFX,
    UI,
    Ambience,
    Voice,
    Count,
};

BTBRUNTIME_API EAudioBus GetBusForCategory(EAudioCategory Category);

// Default concurrency caps from the technical route §15.4; total 64.
struct BTBRUNTIME_API FVoiceLimits
{
    int32 PerCategory[static_cast<int32>(EAudioCategory::Count)] = {2, 8, 4, 12, 4, 3, 4};
    int32 Total = 64;
};

class BTBRUNTIME_API FVoiceLimiter
{
public:
    FVoiceLimiter();

    void SetLimits(const FVoiceLimits& InLimits);
    const FVoiceLimits& GetLimits() const { return Limits; }

    // Returns an active voice id, or INDEX_NONE when the request was dropped or went virtual.
    int32 Request(EAudioCategory Category, float Priority, double NowSeconds);
    void Release(int32 VoiceId);
    // Expires virtual voices and optionally active voices older than MaxActiveSeconds.
    void Update(double NowSeconds, float MaxVirtualSeconds = 2.0f, float MaxActiveSeconds = 8.0f);

    int32 GetActiveCount() const { return Active.Num(); }
    int32 GetCategoryActive(EAudioCategory Category) const;
    int32 GetVirtualCount() const;
    int32 GetDroppedCount() const { return Dropped; }
    int32 GetRequestCount() const { return Requests; }
    // Sub-counts of Dropped: virtualized voices are LOD, preempted voices were replaced by a higher priority.
    int32 GetVirtualizedCount() const { return Virtualized; }
    int32 GetPreemptedCount() const { return Preempted; }
    // Hard drops exclude virtualization/preemption, matching the P3 steady-state drop gate.
    int32 GetHardDropCount() const { return FMath::Max(0, Dropped - Virtualized - Preempted); }
    float GetDropRate() const;
    float GetHardDropRate() const;

private:
    struct FVoice
    {
        int32 Id = INDEX_NONE;
        EAudioCategory Category = EAudioCategory::UI;
        float Priority = 0.0f;
        double StartedAt = 0.0;
    };
    struct FVirtualVoice
    {
        EAudioCategory Category = EAudioCategory::UI;
        float Priority = 0.0f;
        double StartedAt = 0.0;
    };

    int32 FindLowestPriorityInCategory(EAudioCategory Category) const;
    int32 FindLowestPriorityOverall() const;

    FVoiceLimits Limits;
    TArray<FVoice> Active;
    TArray<FVirtualVoice> Virtual;
    int32 NextId = 1;
    int32 Requests = 0;
    int32 Dropped = 0;
    int32 Virtualized = 0;
    int32 Preempted = 0;
};

class BTBRUNTIME_API FCombatMixer
{
public:
    FCombatMixer();

    void SetBaseGain(EAudioBus Bus, float Gain);
    float GetBaseGain(EAudioBus Bus) const;
    // CombatIntensity is clamped to 0..1. Ducks music and ambience and raises SFX compression.
    void Update(float CombatIntensity01);
    float GetBusGain(EAudioBus Bus) const;
    float GetCombatIntensity() const { return CombatIntensity; }
    float GetSfxCompression() const { return SfxCompression; }
    float GetMusicDuckDb() const;

private:
    float BaseGain[static_cast<int32>(EAudioBus::Count)] = {1.0f, 0.7f, 0.9f, 0.8f, 0.6f, 1.0f};
    float CurrentGain[static_cast<int32>(EAudioBus::Count)] = {1.0f, 0.7f, 0.9f, 0.8f, 0.6f, 1.0f};
    float CombatIntensity = 0.0f;
    float SfxCompression = 0.0f;
};
}
