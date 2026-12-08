#include "BTBAudioTypes.h"

namespace BTB::Audio
{
namespace
{
constexpr float TwoPi = 6.28318530718f;

void AppendTone(TArray<int16>& Out, int32 SampleRate, float StartSeconds, float DurationSeconds, float Frequency,
    float Amplitude, float Decay, float StartFrequency = 0.0f)
{
    const int32 StartSample = FMath::Max(0, FMath::RoundToInt(StartSeconds * SampleRate));
    const int32 SampleCount = FMath::Max(0, FMath::RoundToInt(DurationSeconds * SampleRate));
    if (Out.Num() < StartSample + SampleCount)
    {
        Out.SetNumZeroed(StartSample + SampleCount);
    }
    float Phase = 0.0f;
    const float EndFrequency = Frequency;
    const float BeginFrequency = StartFrequency > 0.0f ? StartFrequency : Frequency;
    for (int32 Index = 0; Index < SampleCount; ++Index)
    {
        const float T = static_cast<float>(Index) / SampleRate;
        const float Envelope = FMath::Exp(-Decay * T);
        const float CurrentFrequency = FMath::Lerp(BeginFrequency, EndFrequency,
            static_cast<float>(Index) / FMath::Max(1, SampleCount - 1));
        Phase += TwoPi * CurrentFrequency / SampleRate;
        const float Value = FMath::Sin(Phase) * Amplitude * Envelope;
        const int32 SampleIndex = StartSample + Index;
        const float Mixed = static_cast<float>(Out[SampleIndex]) / 32767.0f + Value;
        Out[SampleIndex] = static_cast<int16>(FMath::Clamp(Mixed, -1.0f, 1.0f) * 32767.0f);
    }
}

void AppendNoise(TArray<int16>& Out, int32 SampleRate, float StartSeconds, float DurationSeconds, float Amplitude,
    float Decay, FRandomStream& Random, bool bLowPass, float Smoothing)
{
    const int32 StartSample = FMath::Max(0, FMath::RoundToInt(StartSeconds * SampleRate));
    const int32 SampleCount = FMath::Max(0, FMath::RoundToInt(DurationSeconds * SampleRate));
    if (Out.Num() < StartSample + SampleCount)
    {
        Out.SetNumZeroed(StartSample + SampleCount);
    }
    float Filtered = 0.0f;
    for (int32 Index = 0; Index < SampleCount; ++Index)
    {
        const float T = static_cast<float>(Index) / SampleRate;
        const float Envelope = FMath::Exp(-Decay * T);
        float Noise = Random.FRandRange(-1.0f, 1.0f);
        if (bLowPass)
        {
            Filtered = FMath::Lerp(Filtered, Noise, Smoothing);
            Noise = Filtered;
        }
        const int32 SampleIndex = StartSample + Index;
        const float Mixed = static_cast<float>(Out[SampleIndex]) / 32767.0f + Noise * Amplitude * Envelope;
        Out[SampleIndex] = static_cast<int16>(FMath::Clamp(Mixed, -1.0f, 1.0f) * 32767.0f);
    }
}
}

const TCHAR* FSynth::GetName(EBTBSfx Sfx)
{
    switch (Sfx)
    {
    case EBTBSfx::Fire: return TEXT("Fire");
    case EBTBSfx::Hit: return TEXT("Hit");
    case EBTBSfx::Explosion: return TEXT("Explosion");
    case EBTBSfx::UI: return TEXT("UI");
    case EBTBSfx::Hover: return TEXT("Hover");
    case EBTBSfx::BuildPlace: return TEXT("BuildPlace");
    case EBTBSfx::BuildDelete: return TEXT("BuildDelete");
    case EBTBSfx::BuildRotate: return TEXT("BuildRotate");
    case EBTBSfx::BuildError: return TEXT("BuildError");
    default: return TEXT("Unknown");
    }
}

FSynthWave FSynth::Generate(EBTBSfx Sfx, int32 SampleRate)
{
    FSynthWave Result;
    Result.SampleRate = FMath::Clamp(SampleRate, 8000, 192000);
    FRandomStream Random(static_cast<int32>(Sfx) * 7919 + 4721);

    switch (Sfx)
    {
    case EBTBSfx::Fire:
        Result.Samples.SetNumZeroed(static_cast<int32>(0.22f * Result.SampleRate));
        AppendTone(Result.Samples, Result.SampleRate, 0.0f, 0.22f, 260.0f, 0.55f, 14.0f, 1100.0f);
        AppendNoise(Result.Samples, Result.SampleRate, 0.0f, 0.18f, 0.35f, 24.0f, Random, false, 1.0f);
        break;
    case EBTBSfx::Hit:
        Result.Samples.SetNumZeroed(static_cast<int32>(0.14f * Result.SampleRate));
        AppendNoise(Result.Samples, Result.SampleRate, 0.0f, 0.14f, 0.8f, 30.0f, Random, false, 1.0f);
        AppendTone(Result.Samples, Result.SampleRate, 0.0f, 0.08f, 420.0f, 0.25f, 30.0f, 700.0f);
        break;
    case EBTBSfx::Explosion:
        Result.Samples.SetNumZeroed(static_cast<int32>(0.9f * Result.SampleRate));
        AppendNoise(Result.Samples, Result.SampleRate, 0.0f, 0.9f, 0.9f, 3.5f, Random, true, 0.08f);
        AppendTone(Result.Samples, Result.SampleRate, 0.0f, 0.6f, 60.0f, 0.5f, 4.0f, 110.0f);
        break;
    case EBTBSfx::UI:
        Result.Samples.SetNumZeroed(static_cast<int32>(0.12f * Result.SampleRate));
        AppendTone(Result.Samples, Result.SampleRate, 0.0f, 0.07f, 880.0f, 0.35f, 18.0f);
        AppendTone(Result.Samples, Result.SampleRate, 0.05f, 0.07f, 1320.0f, 0.3f, 18.0f);
        break;
    case EBTBSfx::Hover:
        Result.Samples.SetNumZeroed(static_cast<int32>(0.45f * Result.SampleRate));
        AppendTone(Result.Samples, Result.SampleRate, 0.0f, 0.45f, 120.0f, 0.25f, 4.0f);
        AppendTone(Result.Samples, Result.SampleRate, 0.0f, 0.45f, 240.0f, 0.12f, 5.0f);
        break;
    case EBTBSfx::BuildPlace:
        // Short rising click: a metal module seating into the grid.
        Result.Samples.SetNumZeroed(static_cast<int32>(0.20f * Result.SampleRate));
        AppendTone(Result.Samples, Result.SampleRate, 0.0f, 0.06f, 640.0f, 0.42f, 22.0f, 320.0f);
        AppendTone(Result.Samples, Result.SampleRate, 0.05f, 0.14f, 480.0f, 0.32f, 14.0f, 720.0f);
        AppendNoise(Result.Samples, Result.SampleRate, 0.0f, 0.05f, 0.22f, 40.0f, Random, false, 1.0f);
        break;
    case EBTBSfx::BuildDelete:
        // Falling tone plus a short grind: the module releases from the grid.
        Result.Samples.SetNumZeroed(static_cast<int32>(0.18f * Result.SampleRate));
        AppendTone(Result.Samples, Result.SampleRate, 0.0f, 0.18f, 180.0f, 0.34f, 12.0f, 520.0f);
        AppendNoise(Result.Samples, Result.SampleRate, 0.0f, 0.12f, 0.26f, 24.0f, Random, true, 0.35f);
        break;
    case EBTBSfx::BuildRotate:
        // Two crisp ticks 90 degrees apart.
        Result.Samples.SetNumZeroed(static_cast<int32>(0.16f * Result.SampleRate));
        AppendTone(Result.Samples, Result.SampleRate, 0.0f, 0.04f, 720.0f, 0.30f, 30.0f);
        AppendTone(Result.Samples, Result.SampleRate, 0.06f, 0.05f, 960.0f, 0.26f, 26.0f);
        break;
    case EBTBSfx::BuildError:
        // Dull refusal buzz, deliberately lower than every confirmation sound.
        Result.Samples.SetNumZeroed(static_cast<int32>(0.22f * Result.SampleRate));
        AppendTone(Result.Samples, Result.SampleRate, 0.0f, 0.22f, 110.0f, 0.34f, 9.0f);
        AppendTone(Result.Samples, Result.SampleRate, 0.0f, 0.22f, 165.0f, 0.12f, 9.0f);
        break;
    default:
        break;
    }

    Result.DurationSeconds = Result.SampleRate > 0
        ? static_cast<float>(Result.Samples.Num()) / Result.SampleRate
        : 0.0f;
    return Result;
}
}
