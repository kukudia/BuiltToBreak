// GameInstance playback and live bus gains. SetScene drives persistent layers, PlaySfx handles events.
#pragma once

#include "Audio/AudioMix.h"
#include "BTBAudioTypes.h"
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "BTBAudioSubsystem.generated.h"

class UAudioComponent;
class USoundAttenuation;


UCLASS()
class BTBAUDIO_API UBTBAudioSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    // FTickableGameObject
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickable() const override { return !IsTemplate(); }
    virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }

    // Location is ignored for 2D events. Returns false when the voice limiter dropped the request.
    bool PlaySfx(BTB::Audio::EBTBSfx Sfx, const FVector& Location = FVector::ZeroVector, bool b2D = false,
        float Volume = 1.0f);
    void SetScene(BTB::Audio::EScene Scene, float SpeedCmPerSec = -1.0f);
    static void Notify(const UObject* Context, BTB::Audio::EBTBSfx Sfx);
    void SetCombatIntensity(float Intensity);
    float GetCombatIntensity() const { return Mixer.GetCombatIntensity(); }
    void SetBusGain(BTB::Audio::EAudioBus Bus, float Gain);

    int32 GetActiveVoiceCount() const { return Limiter.GetActiveCount(); }
    int32 GetDroppedVoiceCount() const { return Limiter.GetDroppedCount(); }
    int32 GetVirtualVoiceCount() const { return Limiter.GetVirtualCount(); }
    const BTB::Audio::FVoiceLimiter& GetVoiceLimiter() const { return Limiter; }
    const BTB::Audio::FCombatMixer& GetMixer() const { return Mixer; }

    // P3 audit counters. Disabled by default so normal play pays no extra timing cost.
    void SetAuditEnabled(bool bEnabled);
    bool IsAuditEnabled() const { return bAuditEnabled; }
    int32 GetPeakActiveVoices() const { return PeakActiveVoices; }
    int32 GetPeakVirtualVoices() const { return PeakVirtualVoices; }
    int32 GetCulledCount() const { return CulledCount; }
    int32 GetAuditCallCount() const { return AuditCalls; }
    double GetAuditTotalMs() const { return AuditTotalMs; }
    double GetAuditMaxMs() const { return AuditMaxMs; }
    void ResetAudit();

private:
    struct FPlayback
    {
        int32 VoiceId = INDEX_NONE;
        BTB::Audio::EBTBSfx Sound;
        float Volume;
        TWeakObjectPtr<UAudioComponent> Component;
    };

    void ApplyBusGains();
    float GainFor(BTB::Audio::EBTBSfx Sound, float Volume) const;
    double NowSeconds() const;
    void RecordAudit(double StartSeconds);
    void StopAll();

    BTB::Audio::FVoiceLimiter Limiter;
    BTB::Audio::FCombatMixer Mixer;
    UPROPERTY() TArray<TObjectPtr<USoundWave>> Waves;
    TWeakObjectPtr<UWorld> SceneWorld;
    TOptional<BTB::Audio::EScene> CurrentScene;
    double LastCargoTime = -1.0;
    UPROPERTY() TObjectPtr<USoundAttenuation> Attenuation;
    UPROPERTY() TObjectPtr<USoundAttenuation> FireRange;
    UPROPERTY() TObjectPtr<USoundAttenuation> BlastRange;
    TArray<FPlayback> Playbacks;
    int32 PlayedCount = 0;
    bool bAuditEnabled = false;
    int32 PeakActiveVoices = 0;
    int32 PeakVirtualVoices = 0;
    int32 CulledCount = 0;
    int32 AuditCalls = 0;
    double AuditTotalMs = 0.0;
    double AuditMaxMs = 0.0;
};
