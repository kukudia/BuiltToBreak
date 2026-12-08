// P2 BTBMemProbe: process/VRAM/object-count sampling to CSV plus a peak summary in the log.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BTBMemProbeSubsystem.generated.h"

UCLASS()
class BUILTTOBREAK_API UBTBMemProbeSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return bActive; }
    virtual TStatId GetStatId() const override;

    void Start(const FString& InCsvPath, float InIntervalSeconds = 1.0f);
    void Stop();
    bool IsActive() const { return bActive; }
    const FString& GetCsvPath() const { return CsvPath; }

private:
    void Sample();
    void WriteCsv();
    TOptional<uint64> QueryVramBytes() const;

    bool bActive = false;
    FString CsvPath;
    float IntervalSeconds = 1.0f;
    double NextSampleSeconds = 0.0;
    double StartSeconds = 0.0;
    TArray<FString> Rows;
    uint64 PeakVramBytes = 0;
    uint64 PeakPhysicalBytes = 0;
    int32 PeakObjectCount = 0;
    int32 SampleCount = 0;
};
