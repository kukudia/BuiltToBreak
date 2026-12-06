// Shared inter-wave salvage sweep. The source runs a scan band across the siege area during refit,
// recycling enemy wreck groups with a per-scan budget while preserving friendly hulls, buildings and the
// fragment display period. This class owns only the rule; the world layer supplies candidates and FX.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Salvage
{
struct FInterwaveSweepSettings
{
    double SweepSeconds = 4.0;
    double ScanIntervalSeconds = 0.25;
    int32 GroupsPerScan = 6;
    // Matches the shared fragment display period; nothing is recycled before it elapses.
    double MinimumFragmentLifetimeSeconds = 10.0;
};

struct FInterwaveCandidate
{
    FString Id;
    FVector LocationCm = FVector::ZeroVector;
    // Enemy hulls without a live cockpit, a building or any friendly module remaining.
    bool bEnemyWreck = false;
    // Friendly hulls, buildings and live cockpits are reported but never recycled.
    bool bProtected = false;
    // Number of modules the group would recycle; zero means there is nothing to take.
    int32 ModuleCount = 0;
    // Fragment display time left; the source skips a group that still owes its minimum lifetime.
    double RemainingLifetimeSeconds = 0.0;
};

struct FInterwaveSweepFrame
{
    // Groups the world must convert and retire this tick, in scan order.
    TArray<FString> RetireIds;
    TArray<int32> RetireModuleCounts;
    int32 RetiredGroups = 0;
    int32 RetiredModules = 0;
    int32 PendingGroups = 0;
    float Progress = 0.0f;
    double BandYCm = 0.0;
    bool bActive = false;
    bool bComplete = false;
};

class BTBRUNTIME_API FInterwaveSweep
{
public:
    // A completed wave unlocks one sweep; repeating the same or an earlier wave is ignored.
    void Begin(int32 CompletedWave, double TimeSeconds, const FBox& AreaCm);
    // Retires up to GroupsPerScan groups per scan interval; the sweep stays active until the band has
    // crossed the area and no eligible group remains.
    FInterwaveSweepFrame Tick(double TimeSeconds, TConstArrayView<FInterwaveCandidate> Candidates);
    void Stop();

    bool IsActive() const { return bActive; }
    bool IsComplete() const { return bComplete; }
    // While active, other wreck-retirement timers defer to the sweep instead of racing it.
    bool OwnsRetirement() const { return bActive; }
    int32 GetWave() const { return Wave; }
    int32 GetRetiredGroups() const { return RetiredGroups; }
    int32 GetRetiredModules() const { return RetiredModules; }
    int32 GetPendingGroups() const { return PendingGroups; }
    float GetProgress() const { return Progress; }
    double GetBandYCm() const { return BandYCm; }
    const FInterwaveSweepSettings& GetSettings() const { return Settings; }
    FInterwaveSweepSettings& GetSettings() { return Settings; }

private:
    FInterwaveSweepSettings Settings;
    FBox Area = FBox(ForceInit);
    TMap<FString, double> FirstSeenAt;
    int32 Wave = 0;
    double StartedAt = 0.0;
    double NextScanAt = 0.0;
    int32 RetiredGroups = 0;
    int32 RetiredModules = 0;
    int32 PendingGroups = 0;
    float Progress = 0.0f;
    double BandYCm = 0.0;
    bool bActive = false;
    bool bComplete = false;
};
}
