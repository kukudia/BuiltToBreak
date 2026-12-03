#include "Audio/AudioMix.h"

namespace BTB::Audio
{
EAudioBus GetBusForCategory(EAudioCategory Category)
{
    switch (Category)
    {
    case EAudioCategory::Music: return EAudioBus::Music;
    case EAudioCategory::Turret:
    case EAudioCategory::Explosion:
    case EAudioCategory::Hit: return EAudioBus::SFX;
    case EAudioCategory::UI: return EAudioBus::UI;
    case EAudioCategory::Ambience: return EAudioBus::Ambience;
    case EAudioCategory::Voice: return EAudioBus::Voice;
    default: return EAudioBus::Master;
    }
}

FVoiceLimiter::FVoiceLimiter() = default;

void FVoiceLimiter::SetLimits(const FVoiceLimits& InLimits)
{
    Limits = InLimits;
    Limits.Total = FMath::Max(1, Limits.Total);
    for (int32& Limit : Limits.PerCategory)
    {
        Limit = FMath::Max(0, Limit);
    }
}

int32 FVoiceLimiter::GetCategoryActive(EAudioCategory Category) const
{
    int32 Count = 0;
    for (const FVoice& Voice : Active)
    {
        Count += Voice.Category == Category ? 1 : 0;
    }
    return Count;
}

int32 FVoiceLimiter::GetVirtualCount() const
{
    return Virtual.Num();
}

float FVoiceLimiter::GetDropRate() const
{
    return Requests > 0 ? static_cast<float>(Dropped) / static_cast<float>(Requests) : 0.0f;
}

float FVoiceLimiter::GetHardDropRate() const
{
    return Requests > 0 ? static_cast<float>(GetHardDropCount()) / static_cast<float>(Requests) : 0.0f;
}

int32 FVoiceLimiter::FindLowestPriorityInCategory(EAudioCategory Category) const
{
    int32 BestIndex = INDEX_NONE;
    for (int32 Index = 0; Index < Active.Num(); ++Index)
    {
        if (Active[Index].Category != Category)
        {
            continue;
        }
        if (BestIndex == INDEX_NONE || Active[Index].Priority < Active[BestIndex].Priority)
        {
            BestIndex = Index;
        }
    }
    return BestIndex;
}

int32 FVoiceLimiter::FindLowestPriorityOverall() const
{
    int32 BestIndex = INDEX_NONE;
    for (int32 Index = 0; Index < Active.Num(); ++Index)
    {
        if (BestIndex == INDEX_NONE || Active[Index].Priority < Active[BestIndex].Priority)
        {
            BestIndex = Index;
        }
    }
    return BestIndex;
}

int32 FVoiceLimiter::Request(EAudioCategory Category, float Priority, double NowSeconds)
{
    ++Requests;
    const int32 CategoryIndex = static_cast<int32>(Category);
    if (Limits.PerCategory[CategoryIndex] <= 0)
    {
        // A zero cap means the category is intentionally disabled.
        ++Dropped;
        return INDEX_NONE;
    }

    const bool bCategoryFull = GetCategoryActive(Category) >= Limits.PerCategory[CategoryIndex];
    if (bCategoryFull)
    {
        // Higher priority preempts the weakest active voice in the same category.
        const int32 Weakest = FindLowestPriorityInCategory(Category);
        if (Weakest != INDEX_NONE && Priority > Active[Weakest].Priority)
        {
            Active.RemoveAt(Weakest);
            ++Dropped;
            ++Preempted;
        }
        else
        {
            ++Dropped;
            ++Virtualized;
            Virtual.Add({Category, Priority, NowSeconds});
            return INDEX_NONE;
        }
    }

    if (Active.Num() >= Limits.Total)
    {
        const int32 Weakest = FindLowestPriorityOverall();
        if (Weakest != INDEX_NONE && Priority > Active[Weakest].Priority)
        {
            Active.RemoveAt(Weakest);
            ++Dropped;
            ++Preempted;
        }
        else
        {
            ++Dropped;
            ++Virtualized;
            Virtual.Add({Category, Priority, NowSeconds});
            return INDEX_NONE;
        }
    }

    const FVoice Voice{NextId++, Category, Priority, NowSeconds};
    Active.Add(Voice);
    return Voice.Id;
}

void FVoiceLimiter::Release(int32 VoiceId)
{
    Active.RemoveAll([VoiceId](const FVoice& Voice)
    {
        return Voice.Id == VoiceId;
    });
}

void FVoiceLimiter::Update(double NowSeconds, float MaxVirtualSeconds, float MaxActiveSeconds)
{
    Virtual.RemoveAll([NowSeconds, MaxVirtualSeconds](const FVirtualVoice& Voice)
    {
        return NowSeconds - Voice.StartedAt > MaxVirtualSeconds;
    });
    Active.RemoveAll([NowSeconds, MaxActiveSeconds](const FVoice& Voice)
    {
        return MaxActiveSeconds > 0.0f && NowSeconds - Voice.StartedAt > MaxActiveSeconds;
    });
}

FCombatMixer::FCombatMixer() = default;

void FCombatMixer::SetBaseGain(EAudioBus Bus, float Gain)
{
    const int32 Index = static_cast<int32>(Bus);
    BaseGain[Index] = FMath::Clamp(Gain, 0.0f, 4.0f);
    CurrentGain[Index] = BaseGain[Index];
}

float FCombatMixer::GetBaseGain(EAudioBus Bus) const
{
    return BaseGain[static_cast<int32>(Bus)];
}

void FCombatMixer::Update(float CombatIntensity01)
{
    CombatIntensity = FMath::Clamp(CombatIntensity01, 0.0f, 1.0f);
    SfxCompression = 0.2f + 0.6f * CombatIntensity;
    for (int32 Index = 0; Index < static_cast<int32>(EAudioBus::Count); ++Index)
    {
        CurrentGain[Index] = BaseGain[Index];
    }
    // Music and ambience step back so weapon/hit transients stay legible at high intensity.
    CurrentGain[static_cast<int32>(EAudioBus::Music)] = BaseGain[static_cast<int32>(EAudioBus::Music)] *
        (1.0f - 0.5f * CombatIntensity);
    CurrentGain[static_cast<int32>(EAudioBus::Ambience)] = BaseGain[static_cast<int32>(EAudioBus::Ambience)] *
        (1.0f - 0.3f * CombatIntensity);
    CurrentGain[static_cast<int32>(EAudioBus::SFX)] = BaseGain[static_cast<int32>(EAudioBus::SFX)] *
        (1.0f + 0.1f * CombatIntensity);
}

float FCombatMixer::GetBusGain(EAudioBus Bus) const
{
    return CurrentGain[static_cast<int32>(Bus)];
}

float FCombatMixer::GetMusicDuckDb() const
{
    const float Base = FMath::Max(0.0001f, BaseGain[static_cast<int32>(EAudioBus::Music)]);
    const float Current = FMath::Max(0.0001f, CurrentGain[static_cast<int32>(EAudioBus::Music)]);
    return 20.0f * FMath::LogX(10.0f, Current / Base);
}
}
