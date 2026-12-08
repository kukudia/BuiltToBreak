// Ports Unity's SiegeWaveDirector: fixed-seed spawn scheduling, elite/swarm selection, stranded retirement and
// the disabled-fleet stalemate. The world layer spawns actors and reports their state; this core never touches them.
#pragma once

#include "CoreMinimal.h"
#include "Siege/SiegeMatch.h"

namespace BTB::Siege
{
// Unity SiegeSettings/SiegeFlightSettings values that shape scheduling. Distances are meters; the caller converts
// the reported radius to UE centimeters when placing a spawn.
struct FWaveDirectorSettings
{
    float WaveSpawnDelaySeconds = 5.0f;
    float SpawnIntervalSeconds = 3.0f;
    // Clamped to [0.2, 1] like the source so a swarm wave cannot spawn faster than 20% of the normal interval.
    float SwarmSpawnIntervalScale = 0.65f;
    int32 MaximumActiveEnemies = 6;
    float AttackRadiusM = 130.0f;
    int32 SpawnSeed = 14741;
    // A bare cockpit that cannot move or shoot retires after this long without paying a kill reward. 0 disables.
    float StrandedCockpitSeconds = 12.0f;
    // SiegeFlightSettings.disabledGrace: time with no capable enemy or ally before the wave is released.
    float StalemateGraceSeconds = 5.0f;
};

// One spawn the world may perform. The world owns the actual identity and must call RegisterSpawned afterwards.
struct FAttackerSpawnRequest
{
    int32 OptionIndex = INDEX_NONE;
    bool bEliteWave = false;
    bool bSwarmWave = false;
    float AngleRad = 0.0f;
    float RadiusM = 0.0f;
};

// A live attacker as the world sees it. A missing entry means the unit was removed, which resolves without reward.
struct FAttackerSnapshot
{
    FString Id;
    // Stable owner unit id; stranded tracking restarts when the cockpit is re-parented to another unit.
    FString UnitId;
    bool bAlive = false;
    bool bDefeated = false;
    // Filled by the world from the cockpit's last damage source so the kill feed keeps Unity's attribution.
    FString Killer;
    bool bPlayerCredit = false;
    // True only for an enemy cockpit that is the unit's only block and has no thrusters or combat capability.
    bool bBareHull = false;
    // Set by the world when the unit is outside the playable bounds; treated like a stranded retirement.
    bool bBeyondRecovery = false;
    bool bCanAct = false;
    FVector PositionCm = FVector::ZeroVector;
};

// Facts published for a resolved attacker. Defeated attackers carry the reward and player credit; retired hulls
// keep the reward at zero.
struct FAttackerResolution
{
    FString Id;
    FString DisplayName;
    FString Killer;
    int32 Reward = 0;
    bool bPlayerCredit = false;
    bool bStranded = false;
};

struct FWaveFrame
{
    TArray<FAttackerSpawnRequest> Spawns;
    TArray<FAttackerResolution> Resolutions;
};

// Tracks one attacker's stranded window. Ported from Unity SiegeStrandedCockpit.
struct FStrandedRetirement
{
    void Reset();
    // Advances the 2 Hz scan and reports whether the hull should leave. TimeoutSeconds <= 0 disables retirement.
    bool ShouldRetire(double TimeSeconds, const FAttackerSnapshot& Snapshot, float TimeoutSeconds);

private:
    bool bHadHull = false;
    double NextScanAt = 0.0;
    double StrandedSince = -1.0;
    FVector AnchorCm = FVector::ZeroVector;
    FString OwnerUnitId;

public:
    void SetHadHull(bool bInHadHull) { bHadHull = bInHadHull; }
    bool HadHull() const { return bHadHull; }
    double GetStrandedSince() const { return StrandedSince; }
};

class BTBRUNTIME_API FWaveDirector
{
public:
    explicit FWaveDirector(const FWaveDirectorSettings& InSettings = {});

    // Starts the wave spawn delay and capability checks. Unity calls this with the match's current wave number on
    // wave start and whenever a new wave appears during a tick.
    void BeginWave(double TimeSeconds, int32 WaveNumber);

    // World-side registration after a successful spawn. Returns false when the match rejects the attacker (quota or
    // active budget), in which case the world must destroy the unit and keep the interval.
    bool RegisterSpawned(const FString& Id, const FString& DisplayName, bool bHadHull, FSiegeMatch& Match);

    // Resolves defeated/removed attackers, retires stranded hulls, then schedules at most one spawn. The snapshot
    // list must cover every live attacker; anything missing counts as removed.
    FWaveFrame Tick(double TimeSeconds, FSiegeMatch& Match, TConstArrayView<FSiegeShipOption> Options,
        int32 SelectedOption, bool bBaseUnitPresent, TConstArrayView<FAttackerSnapshot> Snapshots);

    // Releases the wave when every attacker and ally is incapable. Returns true when the attackers were cleared.
    // Unity keeps the wave alive while any attacker or defender still has a working thruster or weapon.
    bool CheckStalemate(double TimeSeconds, FSiegeMatch& Match, TConstArrayView<FAttackerSnapshot> Snapshots,
        bool bAnyAllyCanAct, float GraceSeconds);

    // Drops the local attacker bookkeeping without resolving the match; used when the scene tears down.
    void Stop();

    const FWaveDirectorSettings& GetSettings() const { return Settings; }
    void SetSettings(const FWaveDirectorSettings& InSettings) { Settings = InSettings; }
    int32 GetActiveAttackerCount() const { return Attackers.Num(); }
    double GetNextSpawnTime() const { return NextSpawnAt; }
    int32 GetScheduledWave() const { return ScheduledWave; }
    bool HasWaveStarted() const { return bWaveStarted; }
    double GetDisabledSince() const { return DisabledSince; }

private:
    struct FAttackerState
    {
        FString Id;
        FString DisplayName;
        FStrandedRetirement Stranded;
    };

    int32 PickOptionIndex(const FSiegeMatch& Match, TConstArrayView<FSiegeShipOption> Options,
        int32 SelectedOption);
    const FAttackerSnapshot* FindSnapshot(const FString& Id, TConstArrayView<FAttackerSnapshot> Snapshots) const;

    FWaveDirectorSettings Settings;
    FRandomStream Random;
    TArray<FAttackerState> Attackers;
    double NextSpawnAt = 0.0;
    int32 ScheduledWave = 0;
    double DisabledSince = -1.0;
    double NextCapabilityCheck = 0.0;
    bool bWaveStarted = false;
};
}
