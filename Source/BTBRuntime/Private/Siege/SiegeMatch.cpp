// Implements the siege match rules without touching fleets, spawning or UI.
#include "Siege/SiegeMatch.h"

namespace BTB::Siege
{
bool ValidateSiegeMatchSettings(const FSiegeMatchSettings& Settings, FString& OutError)
{
    if (Settings.InitialCoins < 0 || Settings.FirstWaveSize < 1 || Settings.WaveGrowth < 0 ||
        Settings.MaximumWaveSize < Settings.FirstWaveSize || Settings.KillReward < 0 ||
        Settings.CompletionReward < 0)
    {
        OutError = TEXT("Siege economy and wave settings must be nonnegative, with a positive bounded wave size.");
        return false;
    }

    OutError.Reset();
    return true;
}

FSiegeMatch::FSiegeMatch(const FSiegeMatchSettings& InSettings)
    : Settings(InSettings)
{
    // Authoring is expected to validate first; clamping keeps a malformed asset from producing undefined quotas.
    Settings.InitialCoins = FMath::Max(0, Settings.InitialCoins);
    Settings.FirstWaveSize = FMath::Max(1, Settings.FirstWaveSize);
    Settings.WaveGrowth = FMath::Max(0, Settings.WaveGrowth);
    Settings.MaximumWaveSize = FMath::Max(Settings.FirstWaveSize, Settings.MaximumWaveSize);
    Settings.KillReward = FMath::Max(0, Settings.KillReward);
    Settings.CompletionReward = FMath::Max(0, Settings.CompletionReward);
    Settings.EliteEveryNWaves = FMath::Max(0, Settings.EliteEveryNWaves);
    Settings.EliteRewardMultiplier = FMath::Max(1, Settings.EliteRewardMultiplier);
    Settings.SwarmEveryNWaves = FMath::Max(0, Settings.SwarmEveryNWaves);
    Settings.SwarmSizeMultiplier = FMath::Max(1, Settings.SwarmSizeMultiplier);

    Coins = Settings.InitialCoins;
}

bool FSiegeMatch::IsEliteWave() const
{
    return Settings.EliteEveryNWaves > 0 && Wave > 0 && Wave % Settings.EliteEveryNWaves == 0;
}

int32 FSiegeMatch::GetEliteInWaves() const
{
    if (Settings.EliteEveryNWaves <= 0 || IsEliteWave())
    {
        return 0;
    }

    return Settings.EliteEveryNWaves - Wave % Settings.EliteEveryNWaves;
}

bool FSiegeMatch::IsSwarmWave() const
{
    return Settings.SwarmEveryNWaves > 0 && Wave > 0 && Wave % Settings.SwarmEveryNWaves == 0 && !IsEliteWave();
}

bool FSiegeMatch::IsNextWaveElite() const
{
    return Settings.EliteEveryNWaves > 0 && (Wave + 1) % Settings.EliteEveryNWaves == 0;
}

bool FSiegeMatch::IsNextWaveSwarm() const
{
    return Settings.SwarmEveryNWaves > 0 && (Wave + 1) % Settings.SwarmEveryNWaves == 0 && !IsNextWaveElite();
}

int32 FSiegeMatch::GetNextWaveSize() const
{
    const int64 BaseSize = static_cast<int64>(Settings.FirstWaveSize) + static_cast<int64>(Wave) * Settings.WaveGrowth;
    const int64 ScaledSize = IsNextWaveSwarm() ? BaseSize * Settings.SwarmSizeMultiplier : BaseSize;
    return static_cast<int32>(FMath::Min<int64>(Settings.MaximumWaveSize, ScaledSize));
}

int32 FSiegeMatch::GetKillReward() const
{
    return IsEliteWave() ? Settings.KillReward * Settings.EliteRewardMultiplier : Settings.KillReward;
}

int32 FSiegeMatch::GetCompletionReward() const
{
    return IsEliteWave() ? Settings.CompletionReward * Settings.EliteRewardMultiplier : Settings.CompletionReward;
}

bool FSiegeMatch::BeginNextWave()
{
    if (!CanRefit() || Wave == TNumericLimits<int32>::Max())
    {
        return false;
    }

    ++Wave;
    bWaveObjectivePending = false;
    const int64 BaseSize = static_cast<int64>(Settings.FirstWaveSize) + static_cast<int64>(Wave - 1) * Settings.WaveGrowth;
    // The swarm multiplier applies only when the wave is not also an elite wave, matching the source's
    // "elite wins" rule so the two multipliers never stack.
    const bool bSwarmMultiplier = Settings.SwarmEveryNWaves > 0 && Wave % Settings.SwarmEveryNWaves == 0 &&
        (Settings.EliteEveryNWaves <= 0 || Wave % Settings.EliteEveryNWaves != 0);
    const int64 ScaledSize = bSwarmMultiplier ? BaseSize * Settings.SwarmSizeMultiplier : BaseSize;
    PendingAttackers = static_cast<int32>(FMath::Min<int64>(Settings.MaximumWaveSize, ScaledSize));
    Phase = EPhase::Battle;
    return true;
}

bool FSiegeMatch::CanSpawn(int32 MaximumActiveEnemies) const
{
    return Phase == EPhase::Battle && PendingAttackers > 0 && MaximumActiveEnemies > 0 &&
        Attackers.Num() < MaximumActiveEnemies;
}

bool FSiegeMatch::RegisterAttacker(const FString& Id, int32 MaximumActiveEnemies)
{
    const FString Trimmed = Id.TrimStartAndEnd();
    if (Trimmed.IsEmpty() || !CanSpawn(MaximumActiveEnemies) || Attackers.Contains(Trimmed))
    {
        return false;
    }

    Attackers.Add(Trimmed);
    --PendingAttackers;
    return true;
}

bool FSiegeMatch::ResolveAttacker(const FString& Id, bool bDefeated)
{
    if (Phase != EPhase::Battle || Id.IsEmpty())
    {
        return false;
    }

    const FString Trimmed = Id.TrimStartAndEnd();
    if (!Attackers.Remove(Trimmed))
    {
        return false;
    }

    if (bDefeated)
    {
        AddReward(GetKillReward());
        ++DefeatedAttackers;
    }

    TryCompleteWave();
    return true;
}

void FSiegeMatch::SetWaveObjectivePending(bool bPending)
{
    if (Phase != EPhase::Battle)
    {
        return;
    }

    if (!bPending && bWeatherSpawnReserve)
    {
        PendingAttackers = 0;
        bWeatherSpawnReserve = false;
    }
    bWaveObjectivePending = bPending;
    // A weather objective occupies the rest of the wave. Keep one slot available so the
    // director cannot exhaust the quota while the tornado or meteor shower is still active.
    if (bPending && PendingAttackers == 0)
    {
        PendingAttackers = 1;
        bWeatherSpawnReserve = true;
    }
    TryCompleteWave();
}

void FSiegeMatch::TryCompleteWave()
{
    if (PendingAttackers == 0 && Attackers.IsEmpty() && !bWaveObjectivePending)
    {
        AddReward(GetCompletionReward());
        Phase = bReturnSettlement ? EPhase::Returning : EPhase::Intermission;
    }
}

void FSiegeMatch::AddReward(int64 Amount)
{
    if (bReturnSettlement && Phase != EPhase::Intermission)
    {
        PendingCoins += Amount;
    }
    else
    {
        Coins += Amount;
    }
}

bool FSiegeMatch::GrantBonus(int32 CoinsToAdd)
{
    if ((Phase != EPhase::Battle && Phase != EPhase::Intermission && Phase != EPhase::Returning) || CoinsToAdd <= 0)
    {
        return false;
    }

    AddReward(CoinsToAdd);
    return true;
}

bool FSiegeMatch::EnableReturnSettlement()
{
    if (Phase != EPhase::Deployment || Wave != 0)
    {
        return false;
    }

    bReturnSettlement = true;
    return true;
}

bool FSiegeMatch::CompleteReturn()
{
    if (Phase != EPhase::Returning)
    {
        return false;
    }

    Coins += PendingCoins;
    PendingCoins = 0;
    Phase = EPhase::Intermission;
    return true;
}

bool FSiegeMatch::CanAfford(int64 Price) const
{
    return CanRefit() && Price >= 0 && Coins >= Price;
}

bool FSiegeMatch::TrySpend(int64 Price)
{
    if (!CanAfford(Price))
    {
        return false;
    }

    Coins -= Price;
    return true;
}

bool FSiegeMatch::CanExchange(int64 Price, int64 Credit) const
{
    return CanRefit() && Price >= 0 && Credit >= 0 && Credit <= TNumericLimits<int64>::Max() - Coins &&
        Coins + Credit >= Price;
}

bool FSiegeMatch::TryExchange(int64 Price, int64 Credit)
{
    if (!CanExchange(Price, Credit))
    {
        return false;
    }

    Coins += Credit - Price;
    return true;
}

void FSiegeMatch::LoseBase()
{
    Phase = EPhase::Defeat;
    bWaveObjectivePending = false;
    PendingAttackers = 0;
    PendingCoins = 0;
    Attackers.Reset();
}
}
