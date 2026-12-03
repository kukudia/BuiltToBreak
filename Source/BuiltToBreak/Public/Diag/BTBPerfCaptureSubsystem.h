// P2 BTBPerfCapture: rolling frame-time policy, automatic Insights trace on P95/spike and a CSV record.
#pragma once

#include "CoreMinimal.h"
#include "Diag/PerfCapturePolicy.h"
#include "Subsystems/WorldSubsystem.h"
#include "BTBPerfCaptureSubsystem.generated.h"

UCLASS()
class BUILTTOBREAK_API UBTBPerfCaptureSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return bActive; }
    virtual TStatId GetStatId() const override;

    void Start(const FString& InDirectory, float P95ThresholdMs = 16.67f);
    void Stop();
    bool IsActive() const { return bActive; }
    int32 GetCaptureCount() const { return Policy.GetCaptureCount(); }
    double GetP95Ms() const { return Policy.GetP95Ms(); }

private:
    void StartCapture();
    void StopCapture();
    void WriteCsv();

    bool bActive = false;
    bool bCapturing = false;
    FString OutputDirectory;
    FString CsvPath;
    double CaptureEndSeconds = 0.0;
    int32 TriggerFrame = INDEX_NONE;
    BTB::Diag::FPerfCapturePolicy Policy;
    TArray<double> FrameMsHistory;
};
