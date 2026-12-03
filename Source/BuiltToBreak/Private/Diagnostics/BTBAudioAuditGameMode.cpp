// Sustained combat SFX load and the P3 audio budget report.
#include "Diagnostics/BTBAudioAuditGameMode.h"

#include "BTBAudioSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

ABTBAudioAuditGameMode::ABTBAudioAuditGameMode()
{
    DefaultPawnClass = nullptr;
    HUDClass = nullptr;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ABTBAudioAuditGameMode::StartPlay()
{
    Super::StartPlay();
    Audio = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBTBAudioSubsystem>() : nullptr;
    if (!Audio)
    {
        Finish();
        return;
    }

    FParse::Value(FCommandLine::Get(), TEXT("AudioDuration="), DurationSeconds);
    OutputPath = FPaths::ProjectSavedDir() / TEXT("BTBAudio/audio-audit.json");
    FString Override;
    if (FParse::Value(FCommandLine::Get(), TEXT("AudioReport="), Override) && !Override.IsEmpty())
    {
        OutputPath = FPaths::ConvertRelativePathToFull(Override);
    }
    Audio->SetAuditEnabled(true);
    Audio->SetCombatIntensity(0.8f);
    StartSeconds = GetWorld()->GetTimeSeconds();
    bRunning = true;
}

void ABTBAudioAuditGameMode::Emit(float& Carry, float Rate, float DeltaSeconds, int32 Sfx, float Volume)
{
    Carry += Rate * DeltaSeconds;
    const int32 Count = FMath::FloorToInt(Carry);
    Carry -= Count;
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
        const float Radius = FMath::FRandRange(400.0f, 3000.0f);
        const FVector Location(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius,
            FMath::FRandRange(100.0f, 1500.0f));
        Audio->PlaySfx(static_cast<BTB::Audio::EBTBSfx>(Sfx), Location, false, Volume);
        ++Emitted;
    }
}

void ABTBAudioAuditGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bRunning || !Audio)
    {
        return;
    }
    if (GetWorld()->GetTimeSeconds() - StartSeconds >= DurationSeconds)
    {
        Finish();
        return;
    }

    Emit(FireCarry, FirePerSecond, DeltaSeconds, static_cast<int32>(BTB::Audio::EBTBSfx::Fire), 0.5f);
    Emit(HitCarry, HitPerSecond, DeltaSeconds, static_cast<int32>(BTB::Audio::EBTBSfx::Hit), 0.6f);
    Emit(ExplosionCarry, ExplosionPerSecond, DeltaSeconds, static_cast<int32>(BTB::Audio::EBTBSfx::Explosion), 0.8f);
}

void ABTBAudioAuditGameMode::Finish()
{
    if (!bRunning && OutputPath.IsEmpty())
    {
        return;
    }
    bRunning = false;

    const BTB::Audio::FVoiceLimiter* Limiter = Audio ? &Audio->GetVoiceLimiter() : nullptr;
    const int32 Requests = Limiter ? Limiter->GetRequestCount() : 0;
    const int32 HardDrops = Limiter ? Limiter->GetHardDropCount() : 0;
    const double HardDropRate = Limiter ? Limiter->GetHardDropRate() : 0.0;
    const double MaxMs = Audio ? Audio->GetAuditMaxMs() : 0.0;
    const double AverageMs = Audio && Audio->GetAuditCallCount() > 0
        ? Audio->GetAuditTotalMs() / Audio->GetAuditCallCount()
        : 0.0;
    const bool bPassed = Audio && Requests > 0 && Audio->GetPeakActiveVoices() > 0 &&
        Audio->GetPeakActiveVoices() <= 64 && HardDropRate < 0.05 && MaxMs <= 1.5;

    TSharedPtr<FJsonObject> Report = MakeShared<FJsonObject>();
    Report->SetNumberField(TEXT("schemaVersion"), 1);
    Report->SetStringField(TEXT("tool"), TEXT("BTBAudioAudit"));
    Report->SetBoolField(TEXT("passed"), bPassed);
    Report->SetNumberField(TEXT("durationSeconds"), GetWorld() ? GetWorld()->GetTimeSeconds() - StartSeconds : 0.0);
    Report->SetNumberField(TEXT("emitted"), Emitted);
    Report->SetNumberField(TEXT("requests"), Requests);
    Report->SetNumberField(TEXT("peakActiveVoices"), Audio ? Audio->GetPeakActiveVoices() : 0);
    Report->SetNumberField(TEXT("peakVirtualVoices"), Audio ? Audio->GetPeakVirtualVoices() : 0);
    Report->SetNumberField(TEXT("virtualized"), Limiter ? Limiter->GetVirtualizedCount() : 0);
    Report->SetNumberField(TEXT("preempted"), Limiter ? Limiter->GetPreemptedCount() : 0);
    Report->SetNumberField(TEXT("hardDrops"), HardDrops);
    Report->SetNumberField(TEXT("hardDropRate"), HardDropRate);
    Report->SetNumberField(TEXT("culled"), Audio ? Audio->GetCulledCount() : 0);
    Report->SetNumberField(TEXT("gameThreadCalls"), Audio ? Audio->GetAuditCallCount() : 0);
    Report->SetNumberField(TEXT("gameThreadAverageMs"), AverageMs);
    Report->SetNumberField(TEXT("gameThreadMaxMs"), MaxMs);
    Report->SetNumberField(TEXT("audioThreadBudgetMs"), 1.5);
    Report->SetStringField(TEXT("audioThreadNote"),
        TEXT("Audio render-thread time is owned by the engine mixer; this run bounds the game-thread SFX submission path."));

    FString Json;
    const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
    FJsonSerializer::Serialize(Report.ToSharedRef(), Writer);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputPath), true);
    const bool bSaved = FFileHelper::SaveStringToFile(Json, *OutputPath);
    UE_LOG(LogTemp, Display, TEXT("BTBAudioAudit: %s | %s | peak=%d hardDrop=%.3f%% max=%.3fms"),
        bPassed && bSaved ? TEXT("PASS") : TEXT("FAIL"), *OutputPath,
        Audio ? Audio->GetPeakActiveVoices() : 0, HardDropRate * 100.0, MaxMs);
    FPlatformMisc::RequestExitWithStatus(false, bPassed && bSaved ? 0 : 1);
}
