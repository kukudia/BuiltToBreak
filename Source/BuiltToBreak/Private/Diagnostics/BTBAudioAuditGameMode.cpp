// Sustained combat SFX load and the P3 audio budget report.
#include "Diagnostics/BTBAudioAuditGameMode.h"

#include "BTBAudioSubsystem.h"
#include "AudioDevice.h"
#include "AudioDeviceManager.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "HAL/ThreadManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <tlhelp32.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

ABTBAudioAuditGameMode::ABTBAudioAuditGameMode()
{
    DefaultPawnClass = nullptr;
    HUDClass = nullptr;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

namespace
{
#if PLATFORM_WINDOWS
double FileTimeSeconds(const FILETIME& Time)
{
    ULARGE_INTEGER Value;
    Value.LowPart = Time.dwLowDateTime;
    Value.HighPart = Time.dwHighDateTime;
    return static_cast<double>(Value.QuadPart) / 10000000.0;
}
#endif
}

bool ABTBAudioAuditGameMode::FindAudioThread()
{
    if (AudioThreadHandle)
    {
        return true;
    }
#if PLATFORM_WINDOWS
    const DWORD ProcessId = ::GetCurrentProcessId();
    int32 BestScore = -1;
    HANDLE Snapshot = ::CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (Snapshot == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    THREADENTRY32 Entry;
    Entry.dwSize = sizeof(THREADENTRY32);
    for (BOOL bValid = ::Thread32First(Snapshot, &Entry); bValid; bValid = ::Thread32Next(Snapshot, &Entry))
    {
        if (Entry.th32OwnerProcessID != ProcessId)
        {
            continue;
        }
        HANDLE Handle = ::OpenThread(THREAD_QUERY_INFORMATION | THREAD_QUERY_LIMITED_INFORMATION, 0,
            Entry.th32ThreadID);
        if (!Handle)
        {
            continue;
        }
        PWSTR Description = nullptr;
        FString Name;
        if (SUCCEEDED(::GetThreadDescription(Handle, &Description)) && Description)
        {
            Name = Description;
            ::LocalFree(Description);
        }
        const bool bAudioName = (Name.Contains(TEXT("Audio")) || Name.Contains(TEXT("Mixer")) ||
            Name.Contains(TEXT("Wasapi"))) && !Name.Contains(TEXT("AsyncWriter"));
        if (bAudioName)
        {
            UE_LOG(LogTemp, Verbose, TEXT("BTBAudioAudit: candidate thread %u %s"), Entry.th32ThreadID, *Name);
            int32 Score = 2;
            if (Name.Contains(TEXT("AudioMixerRenderThread")))
            {
                Score = 5;
            }
            else if (Name.Contains(TEXT("AudioDeviceThread")))
            {
                Score = 4;
            }
            else if (Name.Contains(TEXT("ServiceWatcher")) || Name.Contains(TEXT("Null")))
            {
                Score = 0;
            }
            if (Score > BestScore)
            {
                if (AudioThreadHandle)
                {
                    ::CloseHandle(static_cast<HANDLE>(AudioThreadHandle));
                }
                BestScore = Score;
                AudioThreadId = Entry.th32ThreadID;
                AudioThreadName = Name;
                AudioThreadHandle = Handle;
                continue;
            }
        }
        ::CloseHandle(Handle);
    }
    ::CloseHandle(Snapshot);
#else
    FThreadManager::Get().ForEachThread([this](uint32 ThreadId, FRunnableThread* Thread)
    {
        if (AudioThreadHandle || !Thread)
        {
            return;
        }
        const FString& Name = Thread->GetThreadName();
        if (Name.Contains(TEXT("Audio")))
        {
            AudioThreadId = ThreadId;
            AudioThreadName = Name;
        }
    });
#endif
    if (!AudioThreadHandle)
    {
        return false;
    }

    if (FAudioDevice* Device = FAudioDevice::GetAudioDeviceManager()->GetMainAudioDeviceRaw())
    {
        AudioSampleRate = FMath::RoundToInt(Device->GetSampleRate());
        AudioBufferFrames = Device->GetBufferLength();
    }
    AudioThreadCpuStartSeconds = GetAudioThreadCpuSeconds();
    UE_LOG(LogTemp, Display, TEXT("BTBAudioAudit: audio thread '%s' id=%u cpu=%.3fs"),
        *AudioThreadName, AudioThreadId, AudioThreadCpuStartSeconds);
    return true;
}

double ABTBAudioAuditGameMode::GetAudioThreadCpuSeconds() const
{
#if PLATFORM_WINDOWS
    if (!AudioThreadHandle)
    {
        return -1.0;
    }
    FILETIME Creation;
    FILETIME Exit;
    FILETIME Kernel;
    FILETIME User;
    if (!::GetThreadTimes(static_cast<HANDLE>(AudioThreadHandle), &Creation, &Exit, &Kernel, &User))
    {
        return -1.0;
    }
    return FileTimeSeconds(Kernel) + FileTimeSeconds(User);
#else
    return -1.0;
#endif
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
    FindAudioThread();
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
    if (!AudioThreadHandle)
    {
        FindAudioThread();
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
    const double Elapsed = GetWorld() ? GetWorld()->GetTimeSeconds() - StartSeconds : 0.0;
    const double EndCpu = GetAudioThreadCpuSeconds();
    const double CpuSeconds = AudioThreadCpuStartSeconds >= 0.0 && EndCpu >= 0.0
        ? EndCpu - AudioThreadCpuStartSeconds
        : -1.0;
    const int32 BufferFrames = FMath::Max(1, AudioBufferFrames);
    const int32 Callbacks = AudioSampleRate > 0
        ? FMath::RoundToInt(Elapsed * static_cast<double>(AudioSampleRate) / static_cast<double>(BufferFrames))
        : 0;
    const double MsPerCallback = CpuSeconds >= 0.0 && Callbacks > 0
        ? CpuSeconds * 1000.0 / static_cast<double>(Callbacks)
        : -1.0;
    const bool bThreadMeasured = MsPerCallback >= 0.0;
    const bool bPassed = Audio && Requests > 0 && Audio->GetPeakActiveVoices() > 0 &&
        Audio->GetPeakActiveVoices() <= 64 && HardDropRate < 0.05 && MaxMs <= 1.5 &&
        bThreadMeasured && MsPerCallback <= 1.5;

    TSharedPtr<FJsonObject> Report = MakeShared<FJsonObject>();
    Report->SetNumberField(TEXT("schemaVersion"), 1);
    Report->SetStringField(TEXT("tool"), TEXT("BTBAudioAudit"));
    Report->SetBoolField(TEXT("passed"), bPassed);
    Report->SetNumberField(TEXT("durationSeconds"), Elapsed);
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
    Report->SetStringField(TEXT("audioThreadName"), AudioThreadName);
    Report->SetNumberField(TEXT("audioThreadId"), AudioThreadId);
    Report->SetNumberField(TEXT("audioThreadCpuSeconds"), CpuSeconds);
    Report->SetNumberField(TEXT("audioCallbacks"), Callbacks);
    Report->SetNumberField(TEXT("audioThreadMsPerCallback"), MsPerCallback);
    Report->SetBoolField(TEXT("audioThreadMeasured"), bThreadMeasured);
    Report->SetNumberField(TEXT("audioSampleRate"), AudioSampleRate);
    Report->SetNumberField(TEXT("audioBufferFrames"), AudioBufferFrames);
    Report->SetStringField(TEXT("audioThreadNote"),
        TEXT("Sampled from the OS audio-thread CPU time and the mixer callback rate (sample rate / buffer frames)."));

    FString Json;
    const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
    FJsonSerializer::Serialize(Report.ToSharedRef(), Writer);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputPath), true);
    const bool bSaved = FFileHelper::SaveStringToFile(Json, *OutputPath);
    UE_LOG(LogTemp, Display, TEXT("BTBAudioAudit: %s | %s | peak=%d hardDrop=%.3f%% submit=%.3fms audio=%.3fms"),
        bPassed && bSaved ? TEXT("PASS") : TEXT("FAIL"), *OutputPath,
        Audio ? Audio->GetPeakActiveVoices() : 0, HardDropRate * 100.0, MaxMs, MsPerCallback);
    if (AudioThreadHandle)
    {
#if PLATFORM_WINDOWS
        ::CloseHandle(static_cast<HANDLE>(AudioThreadHandle));
#endif
        AudioThreadHandle = nullptr;
    }
    FPlatformMisc::RequestExitWithStatus(false, bPassed && bSaved ? 0 : 1);
}
