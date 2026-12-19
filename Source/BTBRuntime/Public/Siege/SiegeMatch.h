// Ports Unity's SiegeMatch: deployment/battle/intermission phases, wave quotas, coins and return settlement.
// The match owns no actors and no scene state; the world layer registers, resolves and spends through it.
#pragma once

#include "CoreMinimal.h"
#include "Siege/PhaseClock.h"

namespace BTB::Siege
{
// Unity SiegeSettings defaults. Enemy and wave numbers are authored in SiegeSettings; this struct keeps the
// values the rules need so the pure core can be tested without a content asset.
struct FSiegeMatchSettings
{
    int32 InitialCoins = 3000;
    int32 FirstWaveSize = 2;
    int32 WaveGrowth = 1;
    int32 MaximumWaveSize = 48;
    int32 KillReward = 120;
    int32 CompletionReward = 350;
    // Zero disables the wave type. Elite waves keep the wave size and pick the heaviest blueprint; swarm waves
    // multiply the quota. When both land on the same wave, elite wins and the swarm multiplier is skipped.
    int32 EliteEveryNWaves = 5;
    int32 EliteRewardMultiplier = 2;
    int32 SwarmEveryNWaves = 3;
    int32 SwarmSizeMultiplier = 2;
};

// One blueprint the player or the wave director may field. BlockCount mirrors Unity's runtime block count and
// drives elite-wave selection; Price is the deployment price quoted by the catalog.
struct FSiegeShipOption
{
    FString DisplayName;
    int32 BlockCount = 0;
    int32 Price = 500;
    FString DesignPath;
};

// Unity throws for malformed authored settings; UE validates at the authoring boundary instead.
BTBRUNTIME_API bool ValidateSiegeMatchSettings(const FSiegeMatchSettings& Settings, FString& OutError);

// Source order is preserved where it matters: a wave completes only when its quota, live attackers and the
// weather objective are all clear, and income only settles once the fleet is back.
class BTBRUNTIME_API FSiegeMatch
{
public:
    explicit FSiegeMatch(const FSiegeMatchSettings& InSettings = {});

    // Deployment/Intermission only. Returns false when a wave cannot start.
    bool BeginNextWave();

    // Spawn gating and registration. Ids are compared case-sensitively, matching Unity's ordinal hash set.
    bool CanSpawn(int32 MaximumActiveEnemies) const;
    bool RegisterAttacker(const FString& Id, int32 MaximumActiveEnemies);
    // Only registered attackers resolve, and only during Battle. A missing or unloaded attacker settles the
    // wave without paying a kill reward.
    bool ResolveAttacker(const FString& Id, bool bDefeated);

    // Weather is an objective of the current wave; a cleared quota waits for it before returning.
    void SetWaveObjectivePending(bool bPending);

    // Combo and flawless bonuses; rejected outside battle/intermission/returning. Negative amounts are ignored.
    bool GrantBonus(int32 Coins);

    // Enables pending-income settlement for a scenario that returns ships after every wave. Only valid before
    // the first wave starts.
    bool EnableReturnSettlement();
    // Called once the return coordinator confirms every ship is docked or lost.
    bool CompleteReturn();

    bool CanAfford(int64 Price) const;
    bool TrySpend(int64 Price);
    // Refit trade-in: the old hull's credit offsets the new price. Overflow-safe and non-mutating on failure.
    bool CanExchange(int64 Price, int64 Credit) const;
    bool TryExchange(int64 Price, int64 Credit);

    void LoseBase();

    EPhase GetPhase() const { return Phase; }
    bool CanRefit() const { return Phase == EPhase::Deployment || Phase == EPhase::Intermission; }
    int64 GetCoins() const { return Coins; }
    int64 GetPendingCoins() const { return PendingCoins; }
    int32 GetWave() const { return Wave; }
    int32 GetPendingAttackers() const { return PendingAttackers; }
    int32 GetActiveAttackers() const { return Attackers.Num(); }
    int32 GetDefeatedAttackers() const { return DefeatedAttackers; }
    bool HasReturnSettlement() const { return bReturnSettlement; }
    bool IsWaveObjectivePending() const { return bWaveObjectivePending; }

    bool IsEliteWave() const;
    bool IsSwarmWave() const;
    bool IsNextWaveElite() const;
    bool IsNextWaveSwarm() const;
    // 0 when elite waves are disabled or the current wave already is one.
    int32 GetEliteInWaves() const;
    // Preview for the deployment UI; includes the swarm multiplier so the next wave is not underestimated.
    int32 GetNextWaveSize() const;
    int32 GetKillReward() const;
    int32 GetCompletionReward() const;

    const FSiegeMatchSettings& GetSettings() const { return Settings; }

private:
    void TryCompleteWave();
    void AddReward(int64 Amount);

    FSiegeMatchSettings Settings;
    TSet<FString> Attackers;
    EPhase Phase = EPhase::Deployment;
    int64 Coins = 0;
    int64 PendingCoins = 0;
    int32 Wave = 0;
    int32 PendingAttackers = 0;
    int32 DefeatedAttackers = 0;
    bool bReturnSettlement = false;
    bool bWaveObjectivePending = false;
    bool bWeatherSpawnReserve = false;
};
}
