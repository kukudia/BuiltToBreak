// Covers the weather schedule: wave roll, warning lead time, meteor cadence and tornado lifetime.
#include "Weather/WeatherDirector.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Weather;

namespace
{
// The stream is deterministic per engine but not identical to System.Random, so tests discover a seed per type.
int32 FindSeedFor(EWeatherEvent Event)
{
    for (int32 Seed = 0; Seed < 64; ++Seed)
    {
        FWeatherDirector Director;
        Director.GetMutableSettings().EventChance = 1.0f;
        Director.StartExploration(0.0, Seed);
        if (Director.BeginWave(0.0) && Director.GetCurrentEvent() == Event)
        {
            return Seed;
        }
    }
    return INDEX_NONE;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWeatherDirectorTest, "BTB.Weather.Director",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWeatherDirectorTest::RunTest(const FString& Parameters)
{
    const int32 MeteorSeed = FindSeedFor(EWeatherEvent::MeteorShower);
    const int32 TornadoSeed = FindSeedFor(EWeatherEvent::Tornado);
    if (!TestTrue(TEXT("A meteor seed exists"), MeteorSeed != INDEX_NONE) ||
        !TestTrue(TEXT("A tornado seed exists"), TornadoSeed != INDEX_NONE))
    {
        return false;
    }

    // No event rolls when the chance is zero.
    FWeatherDirector Never;
    Never.GetMutableSettings().EventChance = 0.0f;
    Never.StartExploration(0.0, 1);
    TestFalse(TEXT("A zero chance starts nothing"), Never.BeginWave(0.0));
    TestFalse(TEXT("No event is active"), Never.HasEvent());

    // Warning phase, meteor cadence and the end of the event.
    FWeatherDirector Meteor;
    Meteor.GetMutableSettings().EventChance = 1.0f;
    Meteor.StartExploration(0.0, MeteorSeed);
    FWeatherFrame Frame = Meteor.TickExploration(0.0, FVector(1000, 0, 0));
    TestTrue(TEXT("The exploration wave starts immediately"), Meteor.HasEvent());
    TestEqual(TEXT("The warning starts at the source lead time"), Meteor.GetStartsAt(), 15.0, 1e-6);
    TestEqual(TEXT("A meteor shower lasts forty seconds"), Meteor.GetEndsAt(), 55.0, 1e-6);
    TestEqual(TEXT("The warning counts down"), Frame.WarningSeconds, 15);
    TestTrue(TEXT("No meteor spawns during the warning"), Frame.Meteors.IsEmpty());

    Frame = Meteor.Tick(14.2, FVector(1000, 0, 0));
    TestEqual(TEXT("The warning counts the last second"), Frame.WarningSeconds, 1);
    TestTrue(TEXT("The warning still suppresses meteors"), Frame.Meteors.IsEmpty());

    Frame = Meteor.Tick(15.0, FVector(1000, 0, 0));
    TestEqual(TEXT("The active banner has no countdown"), Frame.WarningSeconds, 0);
    TestEqual(TEXT("The first meteor spawns at the start"), Frame.Meteors.Num(), 1);
    if (Frame.Meteors.Num() == 1)
    {
        const FMeteorSpawn& Spawn = Frame.Meteors[0];
        TestTrue(TEXT("The meteor targets the focus radius"),
            FVector::DistSquared2D(Spawn.TargetCm, FVector(1000, 0, 0)) <= FMath::Square(4200.0));
        TestTrue(TEXT("The meteor launches above the target"),
            Spawn.LaunchCm.Z > Spawn.TargetCm.Z + 8000.0);
        TestTrue(TEXT("The meteor falls at the source descent speed"),
            FMath::IsNearlyEqual(Spawn.VelocityCmPerSec.Z, -5000.0f, 0.01f));
        TestTrue(TEXT("The meteor drifts at the source horizontal speed"),
            FMath::IsNearlyEqual(Spawn.VelocityCmPerSec.Size2D(), 3600.0f, 0.01f));
        TestTrue(TEXT("The meteor spins at two radians per second"),
            Spawn.AngularVelocityRadPerSec.Equals(FVector(2, 2, 2), 1e-5));
        TestTrue(TEXT("The meteor scale stays inside the authored range"),
            Spawn.Scale >= 1.6f && Spawn.Scale <= 3.8f);
        TestEqual(TEXT("The meteor mass follows its scale"), Spawn.MassKg, Spawn.Scale * 65.0f, 1e-4f);
    }

    Frame = Meteor.Tick(15.29, FVector(1000, 0, 0));
    TestTrue(TEXT("The meteor interval holds the next spawn"), Frame.Meteors.IsEmpty());
    Frame = Meteor.Tick(15.31, FVector(1000, 0, 0));
    TestEqual(TEXT("The next meteor spawns after the interval"), Frame.Meteors.Num(), 1);
    Frame = Meteor.Tick(54.0, FVector(1000, 0, 0));
    TestTrue(TEXT("No meteor launches when it cannot finish its fall"), Frame.Meteors.IsEmpty());

    Frame = Meteor.Tick(55.0, FVector(1000, 0, 0));
    TestFalse(TEXT("The event ends at its deadline"), Meteor.HasEvent());
    TestEqual(TEXT("The banner clears with the event"), Frame.WarningSeconds, INDEX_NONE);

    // Tornado: one spawn per event, then the authored duration.
    FWeatherDirector Tornado;
    Tornado.GetMutableSettings().EventChance = 1.0f;
    Tornado.StartExploration(0.0, TornadoSeed);
    Tornado.TickExploration(0.0, FVector(0, 0, 0));
    TestEqual(TEXT("A tornado lasts sixty seconds"), Tornado.GetEndsAt(), 75.0, 1e-6);
    Frame = Tornado.Tick(15.0, FVector(500, 0, 0));
    TestTrue(TEXT("The tornado spawns at the start"), Frame.Tornado.IsSet());
    if (Frame.Tornado.IsSet())
    {
        TestTrue(TEXT("The tornado spawns at the focus"), Frame.Tornado->FocusCm.Equals(FVector(500, 0, 0), 1e-3));
        TestTrue(TEXT("The tornado phase is inside one turn"),
            Frame.Tornado->PhaseRad >= 0.0f && Frame.Tornado->PhaseRad <= 2.0f * PI);
    }
    Frame = Tornado.Tick(15.1, FVector(500, 0, 0));
    TestFalse(TEXT("Only one tornado exists per event"), Frame.Tornado.IsSet());
    Tornado.Tick(75.0, FVector(500, 0, 0));
    TestFalse(TEXT("The tornado event ends at its deadline"), Tornado.HasEvent());

    // Authored events bypass the roll but keep the warning and duration contract.
    FWeatherDirector Forced;
    Forced.GetMutableSettings().EventChance = 0.0f;
    Forced.GetMutableSettings().WarningSeconds = 2.0f;
    Forced.GetMutableSettings().TornadoDurationSeconds = 3.0f;
    Forced.StartExploration(0.0, 3);
    TestFalse(TEXT("A forced empty event is rejected"), Forced.BeginEvent(EWeatherEvent::None, 0.0));
    TestTrue(TEXT("A forced tornado starts"), Forced.BeginEvent(EWeatherEvent::Tornado, 0.0));
    TestTrue(TEXT("The forced event is active"), Forced.GetCurrentEvent() == EWeatherEvent::Tornado);
    TestEqual(TEXT("The forced event keeps the warning"), Forced.GetStartsAt(), 2.0, 1e-6);
    TestEqual(TEXT("The forced event keeps its duration"), Forced.GetEndsAt(), 5.0, 1e-6);
    TestFalse(TEXT("A second event cannot overlap"), Forced.BeginEvent(EWeatherEvent::MeteorShower, 1.0));
    Frame = Forced.Tick(2.0, FVector::ZeroVector);
    TestTrue(TEXT("The forced tornado spawns at its start"), Frame.Tornado.IsSet());
    Forced.Tick(5.0, FVector::ZeroVector);
    TestFalse(TEXT("The forced event ends on schedule"), Forced.HasEvent());

    // Exploration scheduling: waves keep their interval even when an event blocks a new roll.
    FWeatherDirector Explore;
    Explore.GetMutableSettings().EventChance = 1.0f;
    Explore.GetMutableSettings().ExplorationWaveIntervalSeconds = 10.0f;
    Explore.StartExploration(0.0, MeteorSeed);
    Explore.TickExploration(0.0, FVector::ZeroVector);
    const double FirstStart = Explore.GetStartsAt();
    Explore.TickExploration(10.0, FVector::ZeroVector);
    TestTrue(TEXT("The next wave is scheduled on the interval"), FMath::IsNearlyEqual(Explore.GetNextExplorationWave(),
        20.0, 1e-6));
    TestEqual(TEXT("An active event blocks a new wave"), Explore.GetStartsAt(), FirstStart, 1e-6);

    Explore.Clear();
    TestFalse(TEXT("Clear removes the event"), Explore.HasEvent());
    TestFalse(TEXT("Clear forgets the stream"), Explore.HasSeededStream());
    TestTrue(TEXT("Clear disables exploration waves"), Explore.GetNextExplorationWave() > 1.0e12);
    return true;
}
#endif
