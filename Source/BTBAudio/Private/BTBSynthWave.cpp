#include "BTBSynthWave.h"

#include "Sound/SoundGroups.h"

UBTBSynthWave::UBTBSynthWave(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    NumChannels = 1;
    bLooping = false;
    SoundGroup = SOUNDGROUP_Default;
}

void UBTBSynthWave::SetSamples(const TArray<int16>& InSamples, int32 InSampleRate)
{
    Pcm = InSamples;
    ReadOffset = 0;
    NumChannels = 1;
    SetSampleRate(FMath::Clamp(InSampleRate, 8000, 192000));
    Duration = InSampleRate > 0 ? static_cast<float>(Pcm.Num()) / InSampleRate : 0.0f;
    bLooping = false;
    ResetAudio();
}

int32 UBTBSynthWave::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
    const int32 Available = Pcm.Num() - ReadOffset;
    const int32 Generated = FMath::Min(FMath::Max(0, NumSamples), Available);
    const int32 Bytes = Generated * sizeof(int16);
    // UE supplies scratch storage which can be empty on the first callback.
    OutAudio.SetNumUninitialized(Bytes, EAllowShrinking::No);
    if (Bytes > 0)
    {
        FMemory::Memcpy(OutAudio.GetData(), Pcm.GetData() + ReadOffset, Bytes);
        ReadOffset += Generated;
    }
    return Generated;
}
