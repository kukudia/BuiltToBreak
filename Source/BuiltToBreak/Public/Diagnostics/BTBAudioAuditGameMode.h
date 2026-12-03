// P3 audio audit: drives a sustained combat SFX rate, then reports voice peaks and limiter behavior.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BTBAudioAuditGameMode.generated.h"

class UBTBAudioSubsystem;

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBAudioAuditGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ABTBAudioAuditGameMode();
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY(EditAnywhere, Category = "Audio Audit")
    float DurationSeconds = 60.0f;

    UPROPERTY(EditAnywhere, Category = "Audio Audit")
    float FirePerSecond = 160.0f;

    UPROPERTY(EditAnywhere, Category = "Audio Audit")
    float HitPerSecond = 160.0f;

    UPROPERTY(EditAnywhere, Category = "Audio Audit")
    float ExplosionPerSecond = 4.0f;

private:
    void Emit(float& Carry, float Rate, float DeltaSeconds, int32 Sfx, float Volume);
    void Finish();
    bool FindAudioThread();
    double GetAudioThreadCpuSeconds() const;

    UPROPERTY()
    TObjectPtr<UBTBAudioSubsystem> Audio;

    FString OutputPath;
    bool bRunning = false;
    double StartSeconds = 0.0;
    float FireCarry = 0.0f;
    float HitCarry = 0.0f;
    float ExplosionCarry = 0.0f;
    int32 Emitted = 0;
    FString AudioThreadName;
    uint32 AudioThreadId = 0;
    void* AudioThreadHandle = nullptr;
    double AudioThreadCpuStartSeconds = -1.0;
    int32 AudioSampleRate = 0;
    int32 AudioBufferFrames = 0;
};
