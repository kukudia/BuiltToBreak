// Samples live UObject slots and process memory; flushes bounded batches to CSV.
#include "Diag/BTBMemProbeSubsystem.h"

#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/UObjectArray.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <d3d12.h>
#include <dxgi1_4.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogBTBMemProbe, Log, All);

void UBTBMemProbeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    FString Csv;
    FParse::Value(FCommandLine::Get(), TEXT("BTBMemProbePath="), Csv);
    if (FParse::Param(FCommandLine::Get(), TEXT("BTBMemProbe")))
    {
        // The editor's pre-load empty world is not a measurable target.
        if (GetWorld() && !GetWorld()->GetMapName().Contains(TEXT("Untitled")))
        {
            Start(Csv, 1.0f);
        }
    }
}

void UBTBMemProbeSubsystem::Deinitialize()
{
    Stop();
    Super::Deinitialize();
}

void UBTBMemProbeSubsystem::Start(const FString& InCsvPath, float InIntervalSeconds)
{
    Stop();
    CsvPath = InCsvPath.IsEmpty()
        ? FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("BTBTools/mem.csv"))
        : FPaths::ConvertRelativePathToFull(InCsvPath);
    IntervalSeconds = FMath::Clamp(InIntervalSeconds, 0.05f, 60.0f);
    Rows.Reset();
    Rows.Add(TEXT("timeSeconds,frame,physicalUsedMB,physicalPeakMB,virtualUsedMB,vramMB,objectCount"));
    PeakVramBytes = 0;
    PeakPhysicalBytes = 0;
    PeakObjectCount = 0;
    SampleCount = 0;
    StartSeconds = FPlatformTime::Seconds();
    NextSampleSeconds = StartSeconds;
    bActive = true;
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(CsvPath), true);
    FFileHelper::SaveStringToFile(TEXT(""), *CsvPath);
    WriteCsv();
    UE_LOG(LogBTBMemProbe, Display, TEXT("BTBMemProbe started: %s interval=%.2fs"), *CsvPath, IntervalSeconds);
}

void UBTBMemProbeSubsystem::Stop()
{
    if (!bActive)
    {
        return;
    }
    bActive = false;
    WriteCsv();
    UE_LOG(LogBTBMemProbe, Display,
        TEXT("BTBMemProbe stopped: samples=%d peakPhysicalMB=%.1f peakVramMB=%.1f peakObjects=%d csv=%s"),
        SampleCount, static_cast<double>(PeakPhysicalBytes) / 1'000'000.0,
        static_cast<double>(PeakVramBytes) / 1'000'000.0, PeakObjectCount, *CsvPath);
}

TOptional<uint64> UBTBMemProbeSubsystem::QueryVramBytes() const
{
#if PLATFORM_WINDOWS
    if (!GDynamicRHI || GDynamicRHI->GetInterfaceType() != ERHIInterfaceType::D3D12)
    {
        return {};
    }
    auto* Device = static_cast<ID3D12Device*>(GDynamicRHI->RHIGetNativeDevice());
    TRefCountPtr<IDXGIFactory4> Factory;
    TRefCountPtr<IDXGIAdapter3> Adapter;
    if (!Device || FAILED(CreateDXGIFactory1(IID_PPV_ARGS(Factory.GetInitReference()))) ||
        FAILED(Factory->EnumAdapterByLuid(Device->GetAdapterLuid(), IID_PPV_ARGS(Adapter.GetInitReference()))))
    {
        return {};
    }
    DXGI_QUERY_VIDEO_MEMORY_INFO Info{};
    if (FAILED(Adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &Info)))
    {
        return {};
    }
    return Info.CurrentUsage;
#else
    return {};
#endif
}

void UBTBMemProbeSubsystem::Tick(float DeltaTime)
{
    if (!bActive)
    {
        return;
    }
    const double Now = FPlatformTime::Seconds();
    if (Now < NextSampleSeconds)
    {
        return;
    }
    NextSampleSeconds = Now + IntervalSeconds;
    Sample();
}

void UBTBMemProbeSubsystem::Sample()
{
    const FPlatformMemoryStats Stats = FPlatformMemory::GetStats();
    const int32 ObjectCount = GUObjectArray.GetObjectArrayNumMinusAvailable();
    const TOptional<uint64> Vram = QueryVramBytes();
    const uint64 VramValue = Vram.IsSet() ? Vram.GetValue() : 0;
    PeakPhysicalBytes = FMath::Max<uint64>(PeakPhysicalBytes, Stats.UsedPhysical);
    PeakVramBytes = FMath::Max<uint64>(PeakVramBytes, VramValue);
    PeakObjectCount = FMath::Max(PeakObjectCount, ObjectCount);
    ++SampleCount;
    Rows.Add(FString::Printf(TEXT("%.3f,%llu,%.2f,%.2f,%.2f,%.2f,%d"),
        FPlatformTime::Seconds() - StartSeconds, GFrameCounter,
        static_cast<double>(Stats.UsedPhysical) / 1'000'000.0,
        static_cast<double>(Stats.PeakUsedPhysical) / 1'000'000.0,
        static_cast<double>(Stats.UsedVirtual) / 1'000'000.0,
        static_cast<double>(VramValue) / 1'000'000.0, ObjectCount));
    if (SampleCount % 30 == 0)
    {
        WriteCsv();
    }
}

void UBTBMemProbeSubsystem::WriteCsv()
{
    if (CsvPath.IsEmpty() || Rows.IsEmpty())
    {
        return;
    }
    if (!FFileHelper::SaveStringArrayToFile(Rows, *CsvPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
        &IFileManager::Get(), FILEWRITE_Append))
    {
        UE_LOG(LogBTBMemProbe, Error, TEXT("Memory probe cannot append to %s"), *CsvPath);
        bActive = false;
    }
    Rows.Reset();
}

TStatId UBTBMemProbeSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UBTBMemProbeSubsystem, STATGROUP_Tickables);
}

namespace
{
void StartMemProbe(const TArray<FString>& Args, UWorld* World)
{
    if (!World)
    {
        return;
    }
    if (UBTBMemProbeSubsystem* Probe = World->GetSubsystem<UBTBMemProbeSubsystem>())
    {
        FString Path;
        float Interval = 1.0f;
        if (Args.Num() > 0)
        {
            Path = Args[0];
        }
        if (Args.Num() > 1)
        {
            Interval = FCString::Atof(*Args[1]);
        }
        Probe->Start(Path, Interval);
        UE_LOG(LogBTBMemProbe, Display, TEXT("BTBMemProbe started: %s"), *Probe->GetCsvPath());
    }
}

void StopMemProbe(const TArray<FString>& Args, UWorld* World)
{
    if (World)
    {
        if (UBTBMemProbeSubsystem* Probe = World->GetSubsystem<UBTBMemProbeSubsystem>())
        {
            Probe->Stop();
            UE_LOG(LogBTBMemProbe, Display, TEXT("BTBMemProbe stopped"));
        }
    }
}

FAutoConsoleCommandWithWorldAndArgs GStartMemProbe(
    TEXT("BTB.MemProbe.Start"), TEXT("BTB.MemProbe.Start <path> [intervalSeconds]"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&StartMemProbe));
FAutoConsoleCommandWithWorldAndArgs GStopMemProbe(
    TEXT("BTB.MemProbe.Stop"), TEXT("Stop the BTB memory probe"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&StopMemProbe));
}
