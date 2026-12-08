#include "Diag/PerfCapturePolicy.h"

namespace BTB::Diag
{
void FPerfCapturePolicy::AddFrame(double FrameMs)
{
    if (!FMath::IsFinite(FrameMs) || FrameMs <= 0.0)
    {
        return;
    }
    Samples.Add(FrameMs);
    WorstMs = FMath::Max(WorstMs, FrameMs);
    const int32 Window = FMath::Max(1, Settings.WindowFrames);
    if (Samples.Num() > Window)
    {
        Samples.RemoveAt(0, Samples.Num() - Window, EAllowShrinking::No);
    }
}

double FPerfCapturePolicy::GetP95Ms() const
{
    if (Samples.IsEmpty())
    {
        return 0.0;
    }
    TArray<double> Sorted = Samples;
    Sorted.Sort();
    const int32 Index = FMath::Clamp(FMath::CeilToInt(Sorted.Num() * 0.95) - 1, 0, Sorted.Num() - 1);
    return Sorted[Index];
}

bool FPerfCapturePolicy::ShouldCapture(double NowSeconds) const
{
    if (Samples.Num() < FMath::Max(1, Settings.MinSamples))
    {
        return false;
    }
    if (NowSeconds < NextCaptureSeconds)
    {
        return false;
    }
    return GetP95Ms() > Settings.P95ThresholdMs || Samples.Last() > Settings.SingleFrameThresholdMs;
}

void FPerfCapturePolicy::MarkCaptured(double NowSeconds)
{
    ++CaptureCount;
    NextCaptureSeconds = NowSeconds + FMath::Max(0.0f, Settings.CooldownSeconds);
}

void FPerfCapturePolicy::Reset()
{
    Samples.Reset();
    WorstMs = 0.0;
    NextCaptureSeconds = 0.0;
    CaptureCount = 0;
}
}
