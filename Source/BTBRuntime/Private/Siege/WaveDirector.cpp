// Implements the wave scheduling and attacker bookkeeping without spawning actors.
#include "Siege/WaveDirector.h"

namespace BTB::Siege
{
void FStrandedRetirement::Reset()
{
    bHadHull = false;
    NextScanAt = 0.0;
    StrandedSince = -1.0;
    AnchorCm = FVector::ZeroVector;
    OwnerUnitId.Reset();
}

bool FStrandedRetirement::ShouldRetire(double TimeSeconds, const FAttackerSnapshot& Snapshot, float TimeoutSeconds)
{
    if (!bHadHull || TimeoutSeconds <= 0.0f || TimeSeconds < NextScanAt)
    {
        return false;
    }

    // Source scans twice per second so a cockpit that loses its last thruster does not retire immediately.
    NextScanAt = TimeSeconds + 0.5;
    if (!Snapshot.bAlive || !Snapshot.bBareHull)
    {
        StrandedSince = -1.0;
        OwnerUnitId.Reset();
        return false;
    }

    // A new owner or 2 m of travel starts a fresh window; damage and reassembly never count as retirement.
    const double TravelThresholdSquaredCm = FMath::Square(200.0);
    if (StrandedSince < 0.0 || OwnerUnitId != Snapshot.UnitId ||
        FVector::DistSquared(Snapshot.PositionCm, AnchorCm) >= TravelThresholdSquaredCm)
    {
        OwnerUnitId = Snapshot.UnitId;
        AnchorCm = Snapshot.PositionCm;
        StrandedSince = TimeSeconds;
    }

    return TimeSeconds - StrandedSince >= TimeoutSeconds;
}

FWaveDirector::FWaveDirector(const FWaveDirectorSettings& InSettings)
    : Settings(InSettings)
{
    Random.Initialize(Settings.SpawnSeed);
}

void FWaveDirector::BeginWave(double TimeSeconds, int32 WaveNumber)
{
    DisabledSince = -1.0;
    NextCapabilityCheck = TimeSeconds;
    ScheduledWave = WaveNumber;
    NextSpawnAt = TimeSeconds + FMath::Max(0.0f, Settings.WaveSpawnDelaySeconds);
    bWaveStarted = true;
}

bool FWaveDirector::RegisterSpawned(const FString& Id, const FString& DisplayName, bool bHadHull, FSiegeMatch& Match)
{
    if (!Match.RegisterAttacker(Id, Settings.MaximumActiveEnemies))
    {
        return false;
    }

    FAttackerState& State = Attackers.AddDefaulted_GetRef();
    State.Id = Id.TrimStartAndEnd();
    State.DisplayName = DisplayName;
    State.Stranded.SetHadHull(bHadHull);
    return true;
}

const FAttackerSnapshot* FWaveDirector::FindSnapshot(const FString& Id, TConstArrayView<FAttackerSnapshot> Snapshots) const
{
    for (const FAttackerSnapshot& Snapshot : Snapshots)
    {
        if (Snapshot.Id == Id)
        {
            return &Snapshot;
        }
    }

    return nullptr;
}

FWaveFrame FWaveDirector::Tick(double TimeSeconds, FSiegeMatch& Match, TConstArrayView<FSiegeShipOption> Options,
    int32 SelectedOption, bool bBaseUnitPresent, TConstArrayView<FAttackerSnapshot> Snapshots)
{
    FWaveFrame Frame;
    if (Match.GetPhase() != EPhase::Battle)
    {
        return Frame;
    }

    // The stage may advance the match's wave before the director sees the new number.
    if (!bWaveStarted || ScheduledWave != Match.GetWave())
    {
        BeginWave(TimeSeconds, Match.GetWave());
    }

    // Resolve from the back so removals do not disturb earlier indices. Unity resolves the same way.
    for (int32 Index = Attackers.Num() - 1; Index >= 0; --Index)
    {
        FAttackerState& State = Attackers[Index];
        const FAttackerSnapshot* Snapshot = FindSnapshot(State.Id, Snapshots);
        const bool bDefeated = Snapshot != nullptr && Snapshot->bDefeated;
        const bool bAlive = Snapshot != nullptr && Snapshot->bAlive && !bDefeated;

        if (!bAlive)
        {
            const int32 Reward = bDefeated ? Match.GetKillReward() : 0;
            if (Match.ResolveAttacker(State.Id, bDefeated))
            {
                if (bDefeated)
                {
                    FAttackerResolution& Resolution = Frame.Resolutions.AddDefaulted_GetRef();
                    Resolution.Id = State.Id;
                    Resolution.DisplayName = State.DisplayName;
                    Resolution.Killer = Snapshot->Killer;
                    Resolution.Reward = Reward;
                    Resolution.bPlayerCredit = Snapshot->bPlayerCredit;
                }
            }

            Attackers.RemoveAt(Index);
            continue;
        }

        // BeyondRecovery is checked every tick; the stranded window keeps its own 2 Hz scan.
        const bool bStranded = Snapshot->bBeyondRecovery ||
            State.Stranded.ShouldRetire(TimeSeconds, *Snapshot, Settings.StrandedCockpitSeconds);
        if (bStranded)
        {
            if (Match.ResolveAttacker(State.Id, false))
            {
                // Unity fires no AttackerResolved banner for a stranded hull, but the world still needs the id to
                // destroy the unit and free the wave quota, so the removal is reported with a zero reward.
                FAttackerResolution& Resolution = Frame.Resolutions.AddDefaulted_GetRef();
                Resolution.Id = State.Id;
                Resolution.DisplayName = State.DisplayName;
                Resolution.bStranded = true;
            }

            Attackers.RemoveAt(Index);
        }
    }

    if (TimeSeconds < NextSpawnAt || !Match.CanSpawn(Settings.MaximumActiveEnemies) || Options.IsEmpty() ||
        !bBaseUnitPresent)
    {
        return Frame;
    }

    const float IntervalScale = Match.IsSwarmWave()
        ? FMath::Clamp(Settings.SwarmSpawnIntervalScale, 0.2f, 1.0f)
        : 1.0f;
    // The delay advances even when the world later fails to spawn, so a rejected spawn waits for the next slot
    // instead of retrying every frame.
    NextSpawnAt = TimeSeconds + FMath::Max(0.1, static_cast<double>(Settings.SpawnIntervalSeconds) * IntervalScale);

    FAttackerSpawnRequest& Request = Frame.Spawns.AddDefaulted_GetRef();
    Request.OptionIndex = PickOptionIndex(Match, Options, SelectedOption);
    Request.bEliteWave = Match.IsEliteWave();
    Request.bSwarmWave = Match.IsSwarmWave();
    Request.AngleRad = static_cast<float>(Random.GetFraction() * 2.0 * UE_DOUBLE_PI);
    Request.RadiusM = Settings.AttackRadiusM;
    return Frame;
}

bool FWaveDirector::CheckStalemate(double TimeSeconds, FSiegeMatch& Match, TConstArrayView<FAttackerSnapshot> Snapshots,
    bool bAnyAllyCanAct, float GraceSeconds)
{
    if (Match.GetPhase() != EPhase::Battle || Attackers.IsEmpty() || TimeSeconds < NextCapabilityCheck)
    {
        return false;
    }

    NextCapabilityCheck = TimeSeconds + 0.25;
    bool bAnyCapable = bAnyAllyCanAct;
    if (!bAnyCapable)
    {
        for (const FAttackerState& State : Attackers)
        {
            const FAttackerSnapshot* Snapshot = FindSnapshot(State.Id, Snapshots);
            if (Snapshot != nullptr && Snapshot->bCanAct)
            {
                bAnyCapable = true;
                break;
            }
        }
    }

    if (bAnyCapable)
    {
        DisabledSince = -1.0;
        return false;
    }

    if (DisabledSince < 0.0)
    {
        DisabledSince = TimeSeconds;
        return false;
    }

    if (TimeSeconds - DisabledSince < FMath::Max(0.1f, GraceSeconds))
    {
        return false;
    }

    // Every attacker is released without a reward so a dead-locked wave cannot hold the quota forever.
    for (const FAttackerState& State : Attackers)
    {
        Match.ResolveAttacker(State.Id, false);
    }

    Attackers.Reset();
    DisabledSince = -1.0;
    return true;
}

void FWaveDirector::Stop()
{
    Attackers.Reset();
    DisabledSince = -1.0;
    bWaveStarted = false;
}

int32 FWaveDirector::PickOptionIndex(const FSiegeMatch& Match, TConstArrayView<FSiegeShipOption> Options,
    int32 SelectedOption)
{
    if (Options.IsEmpty())
    {
        return INDEX_NONE;
    }

    // Elite waves always field the heaviest blueprint and keep the wave size; the swarm multiplier is skipped by
    // the match rules when the wave is elite.
    if (Match.IsEliteWave())
    {
        int32 Heaviest = 0;
        for (int32 Index = 1; Index < Options.Num(); ++Index)
        {
            if (Options[Index].BlockCount > Options[Heaviest].BlockCount)
            {
                Heaviest = Index;
            }
        }

        return Heaviest;
    }

    if (SelectedOption >= 0 && SelectedOption < Options.Num())
    {
        return SelectedOption;
    }

    return Random.RandRange(0, Options.Num() - 1);
}
}
