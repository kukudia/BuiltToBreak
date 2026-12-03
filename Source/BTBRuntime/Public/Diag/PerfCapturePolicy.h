// Pure P2 PerfCapture policy: rolling frame-time window, P95/spike trigger, dedupe and cooldown.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Diag
{
struct BTBRUNTIME_API FPerfCaptureSettings
{
    float P95ThresholdMs = 16.67f;
    float SingleFrameThresholdMs = 25.0f;
    int32 WindowFrames = 300;
    int32 MinSamples = 120;
    float CooldownSeconds = 10.0f;
};

class BTBRUNTIME_API FPerfCapturePolicy
{
public:
    explicit FPerfCapturePolicy(const FPerfCaptureSettings& InSettings = FPerfCaptureSettings())
        : Settings(InSettings)
    {
    }

    void AddFrame(double FrameMs);
    bool ShouldCapture(double NowSeconds) const;
    void MarkCaptured(double NowSeconds);

    int32 GetSampleCount() const { return Samples.Num(); }
    double GetP95Ms() const;
    double GetWorstMs() const { return WorstMs; }
    int32 GetCaptureCount() const { return CaptureCount; }
    const FPerfCaptureSettings& GetSettings() const { return Settings; }
    void Reset();

private:
    FPerfCaptureSettings Settings;
    TArray<double> Samples;
    double WorstMs = 0.0;
    double NextCaptureSeconds = 0.0;
    int32 CaptureCount = 0;
};
}
