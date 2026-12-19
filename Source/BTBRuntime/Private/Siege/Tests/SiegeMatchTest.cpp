// Covers the siege match rules: wave sizing, elite/swarm selection, spawn quotas, reward timing and settlement.
#include "Siege/SiegeMatch.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Siege;

namespace
{
FSiegeMatchSettings MakeSettings()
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

// Depletes one wave's quota so the next BeginNextWave is legal again. The first attacker is defeated to exercise
// the kill path; any further attackers leave without a reward.
bool FinishMatchWave(FSiegeMatch& Match)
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
        if (!Match.ResolveAttacker(Id, Index == 0))
        {
            return false;
        }
    }

    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegeMatchTest, "BTB.Siege.Match",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegeMatchTest::RunTest(const FString& Parameters)
{
    const FSiegeMatchSettings Settings = MakeSettings();

    FString Error;
    TestTrue(TEXT("Default settings validate"), ValidateSiegeMatchSettings(Settings, Error));

    FSiegeMatchSettings Invalid = Settings;
    Invalid.FirstWaveSize = 0;
    TestFalse(TEXT("A zero wave size is rejected"), ValidateSiegeMatchSettings(Invalid, Error));
    TestTrue(TEXT("The rejection explains the wave contract"),
        Error.Contains(TEXT("positive bounded wave size")));

    Invalid = Settings;
    Invalid.MaximumWaveSize = 1;
    TestFalse(TEXT("A maximum below the first wave is rejected"), ValidateSiegeMatchSettings(Invalid, Error));

    // Initial state.
    FSiegeMatch Match(Settings);
    TestTrue(TEXT("A new match starts in deployment"), Match.GetPhase() == EPhase::Deployment);
    TestEqual(TEXT("Starting coins"), Match.GetCoins(), static_cast<int64>(3000));
    TestEqual(TEXT("No wave yet"), Match.GetWave(), 0);
    TestTrue(TEXT("Refit is available in deployment"), Match.CanRefit());
    TestTrue(TEXT("The first wave holds two attackers"), Match.GetNextWaveSize() == 2);
    TestTrue(TEXT("Elite waves are five waves away"), Match.GetEliteInWaves() == 5);
    TestFalse(TEXT("Wave one is not elite"), Match.IsNextWaveElite());
    TestFalse(TEXT("Wave one is not a swarm"), Match.IsNextWaveSwarm());

    // Wave one: quota, duplicate rejection and immediate rewards.
    TestTrue(TEXT("Beginning wave one"), Match.BeginNextWave());
    TestTrue(TEXT("Wave one is a battle"), Match.GetPhase() == EPhase::Battle);
    TestTrue(TEXT("Wave one holds two attackers"), Match.GetPendingAttackers() == 2);
    TestFalse(TEXT("Refit is locked during battle"), Match.CanRefit());
    TestTrue(TEXT("Spawn is allowed inside the budget"), Match.CanSpawn(6));
    TestTrue(TEXT("Registering the first attacker"), Match.RegisterAttacker(TEXT("alpha"), 6));
    TestFalse(TEXT("Duplicate ids are rejected"), Match.RegisterAttacker(TEXT("alpha"), 6));
    TestFalse(TEXT("Whitespace ids are rejected"), Match.RegisterAttacker(TEXT("   "), 6));
    TestTrue(TEXT("Registering the second attacker"), Match.RegisterAttacker(TEXT("beta"), 6));
    TestTrue(TEXT("The quota is consumed"), Match.GetPendingAttackers() == 0);
    TestFalse(TEXT("No spawn beyond the quota"), Match.CanSpawn(6));
    TestFalse(TEXT("A full active budget blocks spawn"), Match.CanSpawn(1));
    TestTrue(TEXT("Two attackers are active"), Match.GetActiveAttackers() == 2);

    TestFalse(TEXT("Resolving an unknown attacker fails"), Match.ResolveAttacker(TEXT("gamma"), true));
    TestTrue(TEXT("The first kill resolves"), Match.ResolveAttacker(TEXT("alpha"), true));
    TestEqual(TEXT("The kill pays the base reward"), Match.GetCoins(), static_cast<int64>(3120));
    TestTrue(TEXT("The kill is counted"), Match.GetDefeatedAttackers() == 1);
    TestFalse(TEXT("A resolved attacker cannot resolve twice"), Match.ResolveAttacker(TEXT("alpha"), true));
    TestTrue(TEXT("The last attacker leaves"), Match.ResolveAttacker(TEXT("beta"), false));
    TestTrue(TEXT("Both attackers are gone"), Match.GetActiveAttackers() == 0);
    TestTrue(TEXT("The cleared wave enters intermission"), Match.GetPhase() == EPhase::Intermission);
    TestEqual(TEXT("The wave completion reward is paid"), Match.GetCoins(), static_cast<int64>(3470));
    TestTrue(TEXT("Refit unlocks between waves"), Match.CanRefit());

    // Weather keeps a cleared wave open.
    FSiegeMatchSettings SingleWave = Settings;
    SingleWave.FirstWaveSize = 1;
    FSiegeMatch Weather(SingleWave);
    Weather.BeginNextWave();
    Weather.RegisterAttacker(TEXT("rain"), 6);
    Weather.SetWaveObjectivePending(true);
    Weather.ResolveAttacker(TEXT("rain"), true);
    Weather.SetWaveObjectivePending(true);
    TestTrue(TEXT("A pending weather objective keeps the battle open"), Weather.GetPhase() == EPhase::Battle);
    TestTrue(TEXT("The objective flag is visible"), Weather.IsWaveObjectivePending());
    TestTrue(TEXT("Weather keeps one enemy slot available until it ends"), Weather.GetPendingAttackers() == 1);
    Weather.SetWaveObjectivePending(false);
    TestEqual(TEXT("The reserved weather slot is released at event end"), Weather.GetPendingAttackers(), 0);
    TestTrue(TEXT("Clearing the objective completes the wave"), Weather.GetPhase() == EPhase::Intermission);

    // Swarm and elite wave selection across waves.
    FSiegeMatch Swarm(Settings);
    for (int32 Wave = 1; Wave <= 3; ++Wave)
    {
        TestTrue(TEXT("The scenario reaches the swarm wave"), Swarm.BeginNextWave());
        if (Wave == 3)
        {
            TestTrue(TEXT("Wave three is a swarm"), Swarm.IsSwarmWave());
            TestFalse(TEXT("A swarm wave is not elite"), Swarm.IsEliteWave());
            TestTrue(TEXT("The swarm doubles the quota"), Swarm.GetPendingAttackers() == 8);
            TestTrue(TEXT("Two waves remain until the elite wave"), Swarm.GetEliteInWaves() == 2);
        }

        TestTrue(TEXT("The scenario clears the wave"), FinishMatchWave(Swarm));
    }

    FSiegeMatch Elite(Settings);
    for (int32 Wave = 1; Wave <= 5; ++Wave)
    {
        TestTrue(TEXT("The scenario reaches the elite wave"), Elite.BeginNextWave());
        if (Wave == 4)
        {
            TestTrue(TEXT("One wave remains until the elite wave"), Elite.GetEliteInWaves() == 1);
            TestTrue(TEXT("Wave five is flagged as the next elite wave"), Elite.IsNextWaveElite());
        }

        if (Wave == 5)
        {
            TestTrue(TEXT("Wave five is elite"), Elite.IsEliteWave());
            TestFalse(TEXT("An elite wave is never also a swarm"), Elite.IsSwarmWave());
            TestTrue(TEXT("Elite waves do not double the quota"), Elite.GetPendingAttackers() == 6);
            TestEqual(TEXT("Elite kills pay double"), Elite.GetKillReward(), 240);
            TestEqual(TEXT("Elite completion pays double"), Elite.GetCompletionReward(), 700);
        }

        TestTrue(TEXT("The scenario clears the wave"), FinishMatchWave(Elite));
    }

    // Return settlement defers income until the fleet is back.
    FSiegeMatch Settlement(SingleWave);
    TestTrue(TEXT("Settlement is enabled before the first wave"), Settlement.EnableReturnSettlement());
    TestTrue(TEXT("Enabling settlement again before the first wave is harmless"), Settlement.EnableReturnSettlement());
    TestTrue(TEXT("The first wave starts"), Settlement.BeginNextWave());
    TestTrue(TEXT("One attacker registers"), Settlement.RegisterAttacker(TEXT("delayed"), 6));
    TestTrue(TEXT("The kill resolves"), Settlement.ResolveAttacker(TEXT("delayed"), true));
    TestEqual(TEXT("Kill income is pending while the fleet is away"), Settlement.GetCoins(), static_cast<int64>(3000));
    TestTrue(TEXT("The cleared wave waits for the return"), Settlement.GetPhase() == EPhase::Returning);
    TestEqual(TEXT("Kill and completion income are both pending"), Settlement.GetPendingCoins(), static_cast<int64>(470));
    TestTrue(TEXT("Completing the return settles once"), Settlement.CompleteReturn());
    TestEqual(TEXT("Settled coins include the wave income"), Settlement.GetCoins(), static_cast<int64>(3470));
    TestTrue(TEXT("No pending coins remain"), Settlement.GetPendingCoins() == 0);
    TestTrue(TEXT("The match returns to intermission"), Settlement.GetPhase() == EPhase::Intermission);
    TestFalse(TEXT("A completed return cannot settle twice"), Settlement.CompleteReturn());

    // Bonuses are limited to the wave window.
    FSiegeMatch Bonus(Settings);
    TestFalse(TEXT("Deployment refuses bonuses"), Bonus.GrantBonus(50));
    Bonus.BeginNextWave();
    TestTrue(TEXT("Battle accepts a combo bonus"), Bonus.GrantBonus(50));
    TestEqual(TEXT("The combo pays immediately without settlement"), Bonus.GetCoins(), static_cast<int64>(3050));
    TestFalse(TEXT("Zero-value bonuses are ignored"), Bonus.GrantBonus(0));
    Bonus.LoseBase();
    TestFalse(TEXT("Defeat refuses further bonuses"), Bonus.GrantBonus(50));
    TestTrue(TEXT("Defeat is terminal for waves"), Bonus.GetPhase() == EPhase::Defeat);
    TestFalse(TEXT("A defeated base cannot start a wave"), Bonus.BeginNextWave());

    // Spending and trade-ins.
    FSiegeMatch Wallet(Settings);
    TestFalse(TEXT("Negative prices are rejected"), Wallet.TrySpend(-1));
    TestFalse(TEXT("Unaffordable prices are rejected"), Wallet.TrySpend(3001));
    TestTrue(TEXT("Affordable prices are paid"), Wallet.TrySpend(500));
    TestEqual(TEXT("The balance reflects the purchase"), Wallet.GetCoins(), static_cast<int64>(2500));
    TestTrue(TEXT("A trade-in below the balance is allowed"), Wallet.TryExchange(800, 300));
    TestEqual(TEXT("The trade-in applies the credit and price"), Wallet.GetCoins(), static_cast<int64>(2000));
    TestFalse(TEXT("A trade-in cannot accept a negative credit"), Wallet.TryExchange(800, -1));
    TestFalse(TEXT("Overflowing credits are rejected"),
        Wallet.TryExchange(1, TNumericLimits<int64>::Max()));

    // Losing the base clears the wave state.
    FSiegeMatch Lost(Settings);
    Lost.BeginNextWave();
    Lost.RegisterAttacker(TEXT("doomed"), 6);
    Lost.LoseBase();
    TestTrue(TEXT("Losing clears defenders"), Lost.GetActiveAttackers() == 0);
    TestTrue(TEXT("Losing clears the quota"), Lost.GetPendingAttackers() == 0);
    TestTrue(TEXT("Losing clears pending income"), Lost.GetPendingCoins() == 0);
    TestFalse(TEXT("A lost base cannot begin a wave"), Lost.BeginNextWave());
    TestFalse(TEXT("A lost base rejects spends"), Lost.TrySpend(1));
    TestTrue(TEXT("The wave preview stays readable"), Lost.GetNextWaveSize() >= 1);
    return true;
}
#endif
