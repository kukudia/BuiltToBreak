// Finite procedural wave used for runtime-synthesized one-shots. No audio assets are imported.
#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "BTBSynthWave.generated.h"

UCLASS()
class BTBAUDIO_API UBTBSynthWave : public USoundWaveProcedural
{
    GENERATED_BODY()

public:
    UBTBSynthWave(const FObjectInitializer& ObjectInitializer);

    // Initialize once on the game thread, before publishing to the mixer.
    void SetSamples(const TArray<int16>& InSamples, int32 InSampleRate);

    virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
    TArray<int16> Pcm;
    int32 ReadOffset = 0;
};
