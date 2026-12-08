// Implements the weather schedule and the deterministic spawn requests it publishes.
#include "Weather/WeatherDirector.h"

namespace BTB::Weather
{
namespace
{
constexpr double TwoPi = 2.0 * PI;
// Unity travels along (16, 0, 9); the axis permutation maps that to (9, 16, 0) in UE.
constexpr double MeteorDriftDirectionX = 9.0;
constexpr double MeteorDriftDirectionY = 16.0;

FVector NormalizedHorizontalDrift()
{
    const double Length = FMath::Sqrt(MeteorDriftDirectionX * MeteorDriftDirectionX +
        MeteorDriftDirectionY * MeteorDriftDirectionY);
    return FVector(MeteorDriftDirectionX / Length, MeteorDriftDirectionY / Length, 0.0);
}
}

void FWeatherDirector::StartExploration(double NowSeconds, int32 Seed)
{
    Clear();
    Random.Initialize(Seed);
    bHasStream = true;
    NextExplorationWave = NowSeconds;
}

void FWeatherDirector::EnsureStream()
{
    if (!bHasStream)
    {
        // Unity falls back to an unseeded System.Random; keep the same behaviour without claiming determinism.
        Random.Initialize(FMath::Rand());
        bHasStream = true;
    }
}

bool FWeatherDirector::BeginWave(double NowSeconds)
{
    if (HasEvent())
    {
        return false;
    }
    EnsureStream();
    const float Chance = FMath::Clamp(Settings.EventChance, 0.0f, 1.0f);
    if (Random.FRand() >= Chance)
    {
        return false;
    }

    return BeginEvent(Random.RandHelper(2) == 0 ? EWeatherEvent::MeteorShower : EWeatherEvent::Tornado, NowSeconds);
}

bool FWeatherDirector::BeginEvent(EWeatherEvent Event, double NowSeconds)
{
    if (HasEvent() || Event == EWeatherEvent::None)
    {
        return false;
    }

    EnsureStream();
    Current = Event;
    const double Warning = FMath::Max(0.0f, Settings.WarningSeconds);
    StartsAt = NowSeconds + Warning;
    const double Duration = Current == EWeatherEvent::MeteorShower
        ? FMath::Max(1.0f, Settings.MeteorDurationSeconds)
        : FMath::Max(1.0f, Settings.TornadoDurationSeconds);
    EndsAt = StartsAt + Duration;
    NextMeteorAt = StartsAt;
    bTornadoSpawned = false;
    return true;
}

FWeatherFrame FWeatherDirector::TickExploration(double NowSeconds, const FVector& FocusCm)
{
    if (NowSeconds >= NextExplorationWave)
    {
        NextExplorationWave = NowSeconds + FMath::Max(1.0f, Settings.ExplorationWaveIntervalSeconds);
        BeginWave(NowSeconds);
    }
    return Tick(NowSeconds, FocusCm);
}

FWeatherFrame FWeatherDirector::Tick(double NowSeconds, const FVector& FocusCm)
{
    FWeatherFrame Frame;
    if (!HasEvent())
    {
        return Frame;
    }

    if (NowSeconds < StartsAt)
    {
        Frame.WarningSeconds = FMath::Max(0, FMath::CeilToInt(StartsAt - NowSeconds));
        return Frame;
    }
    if (NowSeconds >= EndsAt)
    {
        Finish();
        return Frame;
    }

    Frame.WarningSeconds = 0;
    if (Current == EWeatherEvent::Tornado)
    {
        if (!bTornadoSpawned)
        {
            FTornadoSpawn& Tornado = Frame.Tornado.Emplace();
            Tornado.FocusCm = FocusCm;
            Tornado.PhaseRad = static_cast<float>(Random.FRand() * TwoPi);
            bTornadoSpawned = true;
        }
        return Frame;
    }

    // A meteor needs enough remaining time to cross the sky before the event ends.
    if (NowSeconds >= NextMeteorAt && EndsAt - NowSeconds > Settings.MeteorFlightSeconds)
    {
        NextMeteorAt = NowSeconds + FMath::Max(0.2f, Settings.MeteorIntervalSeconds);
        const double Angle = Random.FRand() * TwoPi;
        const double Radius = FMath::Sqrt(Random.FRand()) * FMath::Max(0.0f, Settings.MeteorRadiusCm);
        const FVector Target = FocusCm + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0);
        const FVector HorizontalVelocity = NormalizedHorizontalDrift() * Settings.MeteorHorizontalSpeedCmPerSec;
        const FVector Drift = HorizontalVelocity * Settings.MeteorFlightSeconds;

        FMeteorSpawn& Meteor = Frame.Meteors.AddDefaulted_GetRef();
        Meteor.TargetCm = Target;
        Meteor.LaunchCm = Target - Drift + FVector(0.0, 0.0, Settings.MeteorLaunchHeightCm);
        Meteor.VelocityCmPerSec = HorizontalVelocity +
            FVector(0.0, 0.0, -Settings.MeteorLaunchHeightCm / FMath::Max(0.1f, Settings.MeteorFlightSeconds));
        Meteor.AngularVelocityRadPerSec = FVector(2.0, 2.0, 2.0);
        Meteor.Scale = FMath::Lerp(Settings.MeteorMinScale, Settings.MeteorMaxScale,
            static_cast<float>(Random.FRand()));
        Meteor.MassKg = Meteor.Scale * Settings.MeteorMassPerScaleKg;
    }
    return Frame;
}

void FWeatherDirector::Clear()
{
    NextExplorationWave = TNumericLimits<double>::Max();
    bHasStream = false;
    Finish();
}

void FWeatherDirector::Finish()
{
    Current = EWeatherEvent::None;
    bTornadoSpawned = false;
    StartsAt = 0.0;
    EndsAt = 0.0;
    NextMeteorAt = 0.0;
}
}
