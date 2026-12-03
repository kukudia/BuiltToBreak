// Ports the P2 audio deliverable: six buses, per-category voice limits/preemption/virtualization, a
// CombatIntensity mix and a 48 kHz SFX synthesizer. Audio never writes simulation state.
#pragma once

#include "Audio/AudioMix.h"
#include "BTBAudioTypes.h"
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "BTBAudioSubsystem.generated.h"

class UAudioComponent;
class USoundAttenuation;
class USoundSubmix;
class UBTBDynamicSubmix;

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
        double EndTimeSeconds = 0.0;
        TWeakObjectPtr<UAudioComponent> Component;
    };

    void EnsureBuses();
    void ApplyBusGains();
    double NowSeconds() const;
    void RecordAudit(double StartSeconds);
    class USoundSubmix* GetSubmixForCategory(BTB::Audio::EAudioCategory Category) const;

    BTB::Audio::FVoiceLimiter Limiter;
    BTB::Audio::FCombatMixer Mixer;
    TArray<BTB::Audio::FSynthWave> SynthWaves;
    UPROPERTY() TObjectPtr<USoundSubmix> MasterSubmix;
    UPROPERTY() TObjectPtr<USoundSubmix> SFXSubmix;
    UPROPERTY() TObjectPtr<USoundSubmix> UISubmix;
    UPROPERTY() TObjectPtr<USoundSubmix> MusicSubmix;
    UPROPERTY() TObjectPtr<USoundSubmix> AmbienceSubmix;
    UPROPERTY() TObjectPtr<USoundSubmix> VoiceSubmix;
    UPROPERTY() TObjectPtr<UBTBDynamicSubmix> DynamicMasterSubmix;
    UPROPERTY() TArray<TObjectPtr<UBTBDynamicSubmix>> DynamicBusSubmixes;
    UPROPERTY() TObjectPtr<USoundAttenuation> Attenuation;
    TArray<FPlayback> Playbacks;
    bool bBusesBuilt = false;
    int32 PlayedCount = 0;
    bool bAuditEnabled = false;
    int32 PeakActiveVoices = 0;
    int32 PeakVirtualVoices = 0;
    int32 CulledCount = 0;
    int32 AuditCalls = 0;
    double AuditTotalMs = 0.0;
    double AuditMaxMs = 0.0;
};
