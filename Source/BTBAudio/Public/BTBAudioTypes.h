// SFX identifiers and the deterministic PCM synthesizer shared by runtime audio and automation tests.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Audio
{
enum class EBTBSfx : uint8
{
    Fire = 0,
    Hit,
    Explosion,
    UI,
    Hover,
    // Workshop feedback. Kept after the combat/UI set so existing SFX ids stay stable for saved data
    // and benchmarks.
    BuildPlace,
    BuildDelete,
    BuildRotate,
    BuildError,
    Count,
};

struct BTBAUDIO_API FSynthWave
{
    TArray<int16> Samples;
    int32 SampleRate = 48000;
    float DurationSeconds = 0.0f;
};

// Generates a mono 16-bit wave at 48 kHz. Deterministic for a fixed SFX id.
class BTBAUDIO_API FSynth
{
public:
    static constexpr int32 DefaultSampleRate = 48000;

    static FSynthWave Generate(EBTBSfx Sfx, int32 SampleRate = DefaultSampleRate);
    static const TCHAR* GetName(EBTBSfx Sfx);
    static int32 GetSfxCount() { return static_cast<int32>(EBTBSfx::Count); }
};
}
