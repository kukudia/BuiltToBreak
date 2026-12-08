#include "Diag/BTBPerfCaptureSubsystem.h"

#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/TraceAuxiliary.h"

DEFINE_LOG_CATEGORY_STATIC(LogBTBPerfCapture, Log, All);

void UBTBPerfCaptureSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    float Threshold = 16.67f;
    FParse::Value(FCommandLine::Get(), TEXT("BTBPerfCaptureThresholdMs="), Threshold);
    if (FParse::Param(FCommandLine::Get(), TEXT("BTBPerfCapture")))
    {
        if (GetWorld() && !GetWorld()->GetMapName().Contains(TEXT("Untitled")))
        {
            Start(FPaths::ProjectSavedDir() / TEXT("BTBTools/PerfCapture"), Threshold);
        }
    }
}

void UBTBPerfCaptureSubsystem::Deinitialize()
{
    Stop();
    Super::Deinitialize();
}

void UBTBPerfCaptureSubsystem::Start(const FString& InDirectory, float P95ThresholdMs)
{
    OutputDirectory = InDirectory.IsEmpty()
        ? FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("BTBTools/PerfCapture"))
        : FPaths::ConvertRelativePathToFull(InDirectory);
    CsvPath = OutputDirectory / TEXT("perf.csv");
    BTB::Diag::FPerfCaptureSettings Settings;
    Settings.P95ThresholdMs = P95ThresholdMs;
    Settings.WindowFrames = 300;
    Settings.MinSamples = 120;
    Settings.CooldownSeconds = 10.0f;
    Policy = BTB::Diag::FPerfCapturePolicy(Settings);
    FrameMsHistory.Reset();
    bActive = true;
    IFileManager::Get().MakeDirectory(*OutputDirectory, true);
    UE_LOG(LogBTBPerfCapture, Display, TEXT("BTBPerfCapture started: p95>%.2fms or spike>%.2fms -> %s"),
        Settings.P95ThresholdMs, Settings.SingleFrameThresholdMs, *OutputDirectory);
}

void UBTBPerfCaptureSubsystem::Stop()
{
    if (!bActive)
    {
        return;
    }
    if (bCapturing)
    {
        StopCapture();
    }
    bActive = false;
    WriteCsv();
    UE_LOG(LogBTBPerfCapture, Display, TEXT("BTBPerfCapture stopped: frames=%d captures=%d p95=%.3fms csv=%s"),
        FrameMsHistory.Num(), Policy.GetCaptureCount(), Policy.GetP95Ms(), *CsvPath);
}

void UBTBPerfCaptureSubsystem::Tick(float DeltaTime)
{
    if (!bActive)
    {
        return;
    }
    const double FrameMs = static_cast<double>(DeltaTime) * 1000.0;
    Policy.AddFrame(FrameMs);
    FrameMsHistory.Add(FrameMs);
    const double Now = FPlatformTime::Seconds();
    if (bCapturing && Now >= CaptureEndSeconds)
    {
        StopCapture();
    }
    if (!bCapturing && Policy.ShouldCapture(Now))
    {
        StartCapture();
        Policy.MarkCaptured(Now);
    }
}

void UBTBPerfCaptureSubsystem::StartCapture()
{
    const FString Filename = OutputDirectory / FString::Printf(TEXT("capture-%s.utrace"),
        *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
    if (!FTraceAuxiliary::Start(FTraceAuxiliary::EConnectionType::File, *Filename, TEXT("cpu,gpu,counters,frame")))
    {
        UE_LOG(LogBTBPerfCapture, Warning, TEXT("BTBPerfCapture could not start a trace at %s"), *Filename);
        return;
    }
    bCapturing = true;
    CaptureEndSeconds = FPlatformTime::Seconds() + 2.0;
    TriggerFrame = FrameMsHistory.Num() - 1;
    UE_LOG(LogBTBPerfCapture, Display, TEXT("BTBPerfCapture triggered at frame %d: p95=%.3fms worst=%.3fms -> %s"),
        TriggerFrame, Policy.GetP95Ms(), Policy.GetWorstMs(), *Filename);
}

void UBTBPerfCaptureSubsystem::StopCapture()
{
    if (!bCapturing)
    {
        return;
    }
    bCapturing = false;
    FTraceAuxiliary::Stop();
    UE_LOG(LogBTBPerfCapture, Display, TEXT("BTBPerfCapture trace stopped"));
}

void UBTBPerfCaptureSubsystem::WriteCsv()
{
    if (CsvPath.IsEmpty() || FrameMsHistory.IsEmpty())
    {
        return;
    }
    TArray<FString> Lines;
    Lines.Reserve(FrameMsHistory.Num() + 1);
    Lines.Add(TEXT("frame,frameMs,triggerFrame"));
    for (int32 Index = 0; Index < FrameMsHistory.Num(); ++Index)
    {
        Lines.Add(FString::Printf(TEXT("%d,%.4f,%d"), Index, FrameMsHistory[Index],
            Index == TriggerFrame ? 1 : 0));
    }
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(CsvPath), true);
    FFileHelper::SaveStringArrayToFile(Lines, *CsvPath);
}

TStatId UBTBPerfCaptureSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UBTBPerfCaptureSubsystem, STATGROUP_Tickables);
}

namespace
{
void StartPerfCapture(const TArray<FString>& Args, UWorld* World)
{
    if (World)
    {
        if (UBTBPerfCaptureSubsystem* Capture = World->GetSubsystem<UBTBPerfCaptureSubsystem>())
        {
            FString Directory;
            float Threshold = 16.67f;
            if (Args.Num() > 0)
            {
                Directory = Args[0];
            }
            if (Args.Num() > 1)
            {
                Threshold = FCString::Atof(*Args[1]);
            }
            Capture->Start(Directory, Threshold);
        }
    }
}

void StopPerfCapture(const TArray<FString>& Args, UWorld* World)
{
    if (World)
    {
        if (UBTBPerfCaptureSubsystem* Capture = World->GetSubsystem<UBTBPerfCaptureSubsystem>())
        {
            Capture->Stop();
        }
    }
}

FAutoConsoleCommandWithWorldAndArgs GStartPerfCapture(
    TEXT("BTB.PerfCapture.Start"), TEXT("BTB.PerfCapture.Start <dir> [p95ThresholdMs]"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&StartPerfCapture));
FAutoConsoleCommandWithWorldAndArgs GStopPerfCapture(
    TEXT("BTB.PerfCapture.Stop"), TEXT("Stop the BTB perf capture"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&StopPerfCapture));
}
