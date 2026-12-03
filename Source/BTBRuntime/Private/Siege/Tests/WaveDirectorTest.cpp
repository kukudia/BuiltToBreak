// Covers wave scheduling: spawn delay/interval, elite and swarm selection, active budget, resolutions,
// stranded retirement and the disabled-fleet stalemate.
#include "Siege/WaveDirector.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Siege;

namespace
{
FSiegeMatchSettings MakeMatchSettings()
{
    FSiegeMatchSettings Settings;
    Settings.InitialCoins = 3000;
    Settings.FirstWaveSize = 2;
    Settings.WaveGrowth = 1;
    Settings.MaximumWaveSize = 48;
    Settings.KillReward = 120;
    Settings.CompletionReward = 350;
    Settings.EliteEveryNWaves = 5;
    Settings.EliteRewardMultiplier = 2;
    Settings.SwarmEveryNWaves = 3;
    Settings.SwarmSizeMultiplier = 2;
    return Settings;
}

FWaveDirectorSettings MakeDirectorSettings()
{
    FWaveDirectorSettings Settings;
    Settings.WaveSpawnDelaySeconds = 5.0f;
    Settings.SpawnIntervalSeconds = 3.0f;
    Settings.MaximumActiveEnemies = 6;
    Settings.AttackRadiusM = 130.0f;
    Settings.SpawnSeed = 14741;
    Settings.StrandedCockpitSeconds = 12.0f;
    Settings.StalemateGraceSeconds = 5.0f;
    return Settings;
}

TArray<FSiegeShipOption> MakeOptions()
{
    TArray<FSiegeShipOption> Options;
    FSiegeShipOption Light;
    Light.DisplayName = TEXT("Finch");
    Light.BlockCount = 10;
    Light.Price = 500;
    Options.Add(Light);

    FSiegeShipOption Heavy;
    Heavy.DisplayName = TEXT("Heavy");
    Heavy.BlockCount = 40;
    Heavy.Price = 2000;
    Options.Add(Heavy);
    return Options;
}

FAttackerSnapshot LiveSnapshot(const FString& Id)
{
    FAttackerSnapshot Snapshot;
    Snapshot.Id = Id;
    Snapshot.UnitId = Id;
    Snapshot.bAlive = true;
    return Snapshot;
}

TArray<FAttackerSnapshot> SnapshotList(const TMap<FString, FAttackerSnapshot>& Snapshots)
{
    TArray<FAttackerSnapshot> List;
    Snapshots.GenerateValueArray(List);
    return List;
}

// Drains the current wave so the next BeginNextWave is legal.
bool FinishWave(FSiegeMatch& Match)
{
    const int32 Wave = Match.GetWave();
    const int32 Pending = Match.GetPendingAttackers();
    for (int32 Index = 0; Index < Pending; ++Index)
    {
        const FString Id = FString::Printf(TEXT("w%d-%d"), Wave, Index);
        if (!Match.RegisterAttacker(Id, 64))
        {
            return false;
        }
    }

    for (int32 Index = 0; Index < Pending; ++Index)
    {
        const FString Id = FString::Printf(TEXT("w%d-%d"), Wave, Index);
        if (!Match.ResolveAttacker(Id, false))
        {
            return false;
        }
    }

    return true;
}

bool AdvanceToWave(FSiegeMatch& Match, int32 TargetWave)
{
    // Clears every wave before the target so the caller's BeginNextWave enters exactly TargetWave.
    while (Match.GetWave() < TargetWave - 1)
    {
        if (!Match.BeginNextWave() || !FinishWave(Match))
        {
            return false;
        }
    }

    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegeWaveDirectorTest, "BTB.Siege.WaveDirector",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegeWaveDirectorTest::RunTest(const FString& Parameters)
{
    const FSiegeMatchSettings Settings = MakeMatchSettings();
    const FWaveDirectorSettings DirectorSettings = MakeDirectorSettings();
    const TArray<FSiegeShipOption> Options = MakeOptions();
    TArray<FAttackerSnapshot> NoSnapshots;

    // Spawn delay, interval, active budget and resolution ordering.
    {
        FSiegeMatch Match(Settings);
        Match.BeginNextWave();
        FWaveDirector Director(DirectorSettings);
        Director.BeginWave(0.0, Match.GetWave());
        TMap<FString, FAttackerSnapshot> Live;

        FWaveFrame Frame = Director.Tick(0.0, Match, Options, INDEX_NONE, true, NoSnapshots);
        TestTrue(TEXT("Nothing spawns before the wave delay"), Frame.Spawns.IsEmpty());

        Frame = Director.Tick(5.0, Match, Options, INDEX_NONE, true, NoSnapshots);
        TestEqual(TEXT("The delay produces one spawn request"), Frame.Spawns.Num(), 1);
        if (Frame.Spawns.Num() == 1)
        {
            const FAttackerSpawnRequest& Request = Frame.Spawns[0];
            TestTrue(TEXT("The request selects a known blueprint"),
                Request.OptionIndex >= 0 && Request.OptionIndex < Options.Num());
            TestTrue(TEXT("The request keeps the ring radius"), FMath::IsNearlyEqual(Request.RadiusM, 130.0f));
            TestTrue(TEXT("The angle stays inside one turn"), Request.AngleRad >= 0.0f && Request.AngleRad < 2.0f * UE_PI);
            TestFalse(TEXT("Wave one is not an elite request"), Request.bEliteWave);
            TestFalse(TEXT("Wave one is not a swarm request"), Request.bSwarmWave);
        }

        TestTrue(TEXT("The registered spawn consumes the quota"),
            Director.RegisterSpawned(TEXT("e1"), TEXT("Raider 1"), true, Match));
        Live.Add(TEXT("e1"), LiveSnapshot(TEXT("e1")));
        TestEqual(TEXT("One attacker is active"), Match.GetActiveAttackers(), 1);
        TestEqual(TEXT("The director tracks the attacker"), Director.GetActiveAttackerCount(), 1);

        Frame = Director.Tick(5.1, Match, Options, INDEX_NONE, true, SnapshotList(Live));
        TestTrue(TEXT("The interval blocks an immediate second spawn"), Frame.Spawns.IsEmpty());

        Frame = Director.Tick(8.0, Match, Options, INDEX_NONE, true, SnapshotList(Live));
        TestEqual(TEXT("The next interval spawns the second attacker"), Frame.Spawns.Num(), 1);
        TestTrue(TEXT("The second spawn registers"), Director.RegisterSpawned(TEXT("e2"), TEXT("Raider 2"), true, Match));
        Live.Add(TEXT("e2"), LiveSnapshot(TEXT("e2")));

        Frame = Director.Tick(11.0, Match, Options, INDEX_NONE, true, SnapshotList(Live));
        TestTrue(TEXT("No spawn beyond the wave quota"), Frame.Spawns.IsEmpty());

        // The defeated attacker carries its kill reward and attribution.
        FAttackerSnapshot& Defeated = Live.FindChecked(TEXT("e1"));
        Defeated.bAlive = false;
        Defeated.bDefeated = true;
        Defeated.Killer = TEXT("PlayerOne");
        Defeated.bPlayerCredit = true;
        Frame = Director.Tick(11.1, Match, Options, INDEX_NONE, true, SnapshotList(Live));
        TestEqual(TEXT("A defeat resolves one attacker"), Frame.Resolutions.Num(), 1);
        if (Frame.Resolutions.Num() == 1)
        {
            TestTrue(TEXT("The resolution names the hull"), Frame.Resolutions[0].DisplayName == TEXT("Raider 1"));
            TestTrue(TEXT("The resolution keeps the killer"), Frame.Resolutions[0].Killer == TEXT("PlayerOne"));
            TestTrue(TEXT("The player receives credit"), Frame.Resolutions[0].bPlayerCredit);
            TestEqual(TEXT("The kill reward comes from the match"), Frame.Resolutions[0].Reward, 120);
        }
        TestEqual(TEXT("The kill pays immediately without settlement"), Match.GetCoins(), static_cast<int64>(3120));
        Live.Remove(TEXT("e1"));

        // A unit that disappears without a defeat settles the wave without a reward or banner.
        Live.Remove(TEXT("e2"));
        const int64 CoinsBefore = Match.GetCoins();
        Frame = Director.Tick(11.2, Match, Options, INDEX_NONE, true, NoSnapshots);
        TestTrue(TEXT("A removed attacker publishes no kill banner"), Frame.Resolutions.IsEmpty());
        TestEqual(TEXT("A removed attacker counts no defeat"), Match.GetDefeatedAttackers(), 1);
        TestEqual(TEXT("The removal only pays the cleared wave"), Match.GetCoins(), CoinsBefore + 350);
        TestEqual(TEXT("The wave is empty"), Director.GetActiveAttackerCount(), 0);
        TestTrue(TEXT("The cleared wave leaves battle"), Match.GetPhase() == EPhase::Intermission);
    }

    // Stranded retirement: a bare cockpit without thrusters or weapons leaves after the authored window.
    {
        FSiegeMatch Match(Settings);
        Match.BeginNextWave();
        FWaveDirectorSettings Slow = DirectorSettings;
        Slow.WaveSpawnDelaySeconds = 1000.0f;
        FWaveDirector Director(Slow);
        Director.BeginWave(0.0, Match.GetWave());
        TestTrue(TEXT("The stranded attacker registers"),
            Director.RegisterSpawned(TEXT("bare"), TEXT("Bare"), true, Match));

        FAttackerSnapshot Bare = LiveSnapshot(TEXT("bare"));
        Bare.bBareHull = true;
        TArray<FAttackerSnapshot> Snapshots{Bare};

        FWaveFrame Frame = Director.Tick(0.0, Match, Options, INDEX_NONE, true, Snapshots);
        TestTrue(TEXT("The stranded window starts without retiring"), Frame.Resolutions.IsEmpty());
        Frame = Director.Tick(6.0, Match, Options, INDEX_NONE, true, Snapshots);
        TestTrue(TEXT("Half the window does not retire the hull"), Frame.Resolutions.IsEmpty());
        Frame = Director.Tick(12.4, Match, Options, INDEX_NONE, true, Snapshots);
        TestEqual(TEXT("The expired window retires the hull"), Frame.Resolutions.Num(), 1);
        if (Frame.Resolutions.Num() == 1)
        {
            TestTrue(TEXT("The retirement is flagged as stranded"), Frame.Resolutions[0].bStranded);
            TestEqual(TEXT("A stranded hull pays nothing"), Frame.Resolutions[0].Reward, 0);
        }
        TestEqual(TEXT("The stranded hull frees the wave"), Director.GetActiveAttackerCount(), 0);
        TestEqual(TEXT("Retirement pays no coins"), Match.GetCoins(), static_cast<int64>(3000));
    }

    // A hull outside the playable bounds retires immediately, regardless of the bare-hull window.
    {
        FSiegeMatch Match(Settings);
        Match.BeginNextWave();
        FWaveDirector Director(DirectorSettings);
        Director.BeginWave(0.0, Match.GetWave());
        Director.RegisterSpawned(TEXT("escapee"), TEXT("Escapee"), true, Match);
        FAttackerSnapshot Escaped = LiveSnapshot(TEXT("escapee"));
        Escaped.bBeyondRecovery = true;
        TArray<FAttackerSnapshot> Snapshots{Escaped};
        const FWaveFrame Frame = Director.Tick(0.1, Match, Options, INDEX_NONE, true, Snapshots);
        TestEqual(TEXT("A hull beyond recovery retires at once"), Frame.Resolutions.Num(), 1);
        TestEqual(TEXT("The removal frees the director"), Director.GetActiveAttackerCount(), 0);
    }

    // Elite waves pick the heaviest blueprint and ignore the player's selection.
    {
        FSiegeMatch Match(Settings);
        TestTrue(TEXT("The scenario reaches the elite wave"), AdvanceToWave(Match, 5));
        TestTrue(TEXT("Wave five starts"), Match.BeginNextWave());
        FWaveDirectorSettings Immediate = DirectorSettings;
        Immediate.WaveSpawnDelaySeconds = 0.0f;
        FWaveDirector Director(Immediate);
        Director.BeginWave(0.0, Match.GetWave());
        const FWaveFrame Frame = Director.Tick(0.0, Match, Options, 0, true, NoSnapshots);
        TestEqual(TEXT("The elite wave spawns"), Frame.Spawns.Num(), 1);
        if (Frame.Spawns.Num() == 1)
        {
            TestTrue(TEXT("The request is elite"), Frame.Spawns[0].bEliteWave);
            TestEqual(TEXT("The heaviest blueprint is selected"), Frame.Spawns[0].OptionIndex, 1);
        }
    }

    // Swarm waves shorten the spawn interval to the authored scale.
    {
        FSiegeMatch Match(Settings);
        TestTrue(TEXT("The scenario reaches the swarm wave"), AdvanceToWave(Match, 3));
        TestTrue(TEXT("Wave three starts"), Match.BeginNextWave());
        FWaveDirectorSettings Immediate = DirectorSettings;
        Immediate.WaveSpawnDelaySeconds = 0.0f;
        Immediate.SwarmSpawnIntervalScale = 0.65f;
        FWaveDirector Director(Immediate);
        Director.BeginWave(0.0, Match.GetWave());
        TMap<FString, FAttackerSnapshot> Live;

        FWaveFrame Frame = Director.Tick(0.0, Match, Options, 0, true, NoSnapshots);
        TestEqual(TEXT("The swarm wave spawns immediately"), Frame.Spawns.Num(), 1);
        TestTrue(TEXT("The swarm request is flagged"), Frame.Spawns[0].bSwarmWave);
        TestTrue(TEXT("The scaled interval is used"), FMath::IsNearlyEqual(Director.GetNextSpawnTime(), 1.95, 1e-4));
        TestTrue(TEXT("The first swarm attacker registers"), Director.RegisterSpawned(TEXT("s1"), TEXT("Swarm 1"), true, Match));
        Live.Add(TEXT("s1"), LiveSnapshot(TEXT("s1")));

        TestTrue(TEXT("The scaled interval is used"), FMath::IsNearlyEqual(Director.GetNextSpawnTime(), 1.95, 1e-4));
        Frame = Director.Tick(1.9, Match, Options, 0, true, SnapshotList(Live));
        TestTrue(TEXT("The scaled interval is not shortcut"), Frame.Spawns.IsEmpty());
        Frame = Director.Tick(1.96, Match, Options, 0, true, SnapshotList(Live));
        TestEqual(TEXT("The scaled interval elapses"), Frame.Spawns.Num(), 1);
    }

    // The active budget caps concurrent attackers even when the wave quota remains.
    {
        FSiegeMatch Match(Settings);
        TestTrue(TEXT("The scenario reaches a six-attacker wave"), AdvanceToWave(Match, 5));
        TestTrue(TEXT("Wave five starts"), Match.BeginNextWave());
        FWaveDirectorSettings Capped = DirectorSettings;
        Capped.WaveSpawnDelaySeconds = 0.0f;
        Capped.MaximumActiveEnemies = 2;
        FWaveDirector Director(Capped);
        Director.BeginWave(0.0, Match.GetWave());
        TMap<FString, FAttackerSnapshot> Live;

        FWaveFrame Frame = Director.Tick(0.0, Match, Options, 0, true, NoSnapshots);
        TestEqual(TEXT("The first slot spawns"), Frame.Spawns.Num(), 1);
        Director.RegisterSpawned(TEXT("c1"), TEXT("Cap 1"), true, Match);
        Live.Add(TEXT("c1"), LiveSnapshot(TEXT("c1")));
        Frame = Director.Tick(3.0, Match, Options, 0, true, SnapshotList(Live));
        TestEqual(TEXT("The second slot spawns"), Frame.Spawns.Num(), 1);
        Director.RegisterSpawned(TEXT("c2"), TEXT("Cap 2"), true, Match);
        Live.Add(TEXT("c2"), LiveSnapshot(TEXT("c2")));
        Frame = Director.Tick(6.0, Match, Options, 0, true, SnapshotList(Live));
        TestTrue(TEXT("The active budget blocks a third spawn"), Frame.Spawns.IsEmpty());

        FAttackerSnapshot& Removed = Live.FindChecked(TEXT("c1"));
        Removed.bDefeated = true;
        Removed.bAlive = false;
        Frame = Director.Tick(6.1, Match, Options, 0, true, SnapshotList(Live));
        TestEqual(TEXT("The defeated attacker is released"), Frame.Resolutions.Num(), 1);
        TestEqual(TEXT("The freed slot is reused in the same tick"), Frame.Spawns.Num(), 1);
    }

    // Stalemate: every attacker and ally incapable for the grace window releases the wave without rewards.
    {
        FSiegeMatchSettings SmallWaves = Settings;
        SmallWaves.FirstWaveSize = 3;
        FSiegeMatch Match(SmallWaves);
        Match.BeginNextWave();
        FWaveDirector Director(DirectorSettings);
        Director.BeginWave(0.0, Match.GetWave());
        TArray<FAttackerSnapshot> Snapshots;
        for (int32 Index = 0; Index < 3; ++Index)
        {
            const FString Id = FString::Printf(TEXT("stalled%d"), Index);
            Director.RegisterSpawned(Id, Id, true, Match);
            Snapshots.Add(LiveSnapshot(Id));
        }

        TestFalse(TEXT("The first check only starts the grace window"),
            Director.CheckStalemate(1.0, Match, Snapshots, false, 5.0f));
        TestTrue(TEXT("The window is running"), Director.GetDisabledSince() >= 0.0);
        TestFalse(TEXT("The grace window is not over"), Director.CheckStalemate(3.0, Match, Snapshots, false, 5.0f));
        TestTrue(TEXT("The expired window releases the wave"),
            Director.CheckStalemate(6.0, Match, Snapshots, false, 5.0f));
        TestEqual(TEXT("The released wave has no attackers"), Director.GetActiveAttackerCount(), 0);
        TestTrue(TEXT("Releasing the wave completes it"), Match.GetPhase() == EPhase::Intermission);
        TestEqual(TEXT("No kill reward is paid"), Match.GetCoins(), static_cast<int64>(3350));
    }

    // A capable ally resets the window while it is running.
    {
        FSiegeMatch Match(Settings);
        Match.BeginNextWave();
        FWaveDirector Director(DirectorSettings);
        Director.BeginWave(0.0, Match.GetWave());
        Director.RegisterSpawned(TEXT("idle"), TEXT("Idle"), true, Match);
        TArray<FAttackerSnapshot> Snapshots{LiveSnapshot(TEXT("idle"))};
        Director.CheckStalemate(1.0, Match, Snapshots, false, 5.0f);
        TestFalse(TEXT("A capable ally cancels the window"),
            Director.CheckStalemate(2.0, Match, Snapshots, true, 5.0f));
        TestTrue(TEXT("The window is cleared"), Director.GetDisabledSince() < 0.0);
        TestFalse(TEXT("The window restarts after the ally fails"),
            Director.CheckStalemate(2.5, Match, Snapshots, false, 5.0f));
        TestTrue(TEXT("The restarted window is tracked"), Director.GetDisabledSince() >= 2.5);
    }

    // Stop clears local bookkeeping without resolving the match.
    {
        FSiegeMatch Match(Settings);
        Match.BeginNextWave();
        FWaveDirector Director(DirectorSettings);
        Director.BeginWave(0.0, Match.GetWave());
        Director.RegisterSpawned(TEXT("left"), TEXT("Left"), true, Match);
        Director.Stop();
        TestEqual(TEXT("Stop clears the director"), Director.GetActiveAttackerCount(), 0);
        TestEqual(TEXT("Stop keeps the match registration"), Match.GetActiveAttackers(), 1);
        TestFalse(TEXT("Stopped waves do not schedule"), Director.HasWaveStarted());
    }

    return true;
}
#endif
