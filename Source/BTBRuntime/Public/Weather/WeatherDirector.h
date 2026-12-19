// Ports Unity's WeatherEventDirector scheduling: wave roll, warning lead time, and meteor/tornado triggers.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Weather
{
enum class EWeatherEvent : uint8
{
    None = 0,
    MeteorShower,
    Tornado,
};

// Source constants in meters are converted to UE centimeters where the value is a distance or speed.
struct FWeatherSettings
{
    float EventChance = 0.4f;
    float ExplorationWaveIntervalSeconds = 90.0f;
    float MeteorDurationSeconds = 40.0f;
    float TornadoDurationSeconds = 60.0f;
    float WarningSeconds = 15.0f;
    float MeteorFlightSeconds = 1.7f;
    float MeteorRadiusCm = 4200.0f;
    float MeteorIntervalSeconds = 0.3f;
    float MeteorHorizontalSpeedCmPerSec = 3600.0f;
    float MeteorLaunchHeightCm = 8500.0f;
    float MeteorMinScale = 1.6f;
    float MeteorMaxScale = 3.8f;
    float MeteorMassPerScaleKg = 65.0f;
    float MeteorLifetimeSeconds = 7.0f;
};

// One meteor the world side should instantiate. The launch point is offset so the drift still crosses TargetCm.
struct FMeteorSpawn
{
    FVector LaunchCm = FVector::ZeroVector;
    FVector VelocityCmPerSec = FVector::ZeroVector;
    FVector AngularVelocityRadPerSec = FVector::ZeroVector;
    FVector TargetCm = FVector::ZeroVector;
    float Scale = 1.0f;
    float MassKg = 0.0f;
};

struct FTornadoSpawn
{
    FVector FocusCm = FVector::ZeroVector;
    float PhaseRad = 0.0f;
    FVector PathCenterCm = FVector::ZeroVector;
    FVector2D PathRadiusCm = FVector2D(0.0f, 0.0f);
};

// Requests produced by one advance. WarningSeconds is the banner countdown: 15..1 before the event, 0 while active,
// and INDEX_NONE when no banner should be shown.
struct FWeatherFrame
{
    TArray<FMeteorSpawn> Meteors;
    TOptional<FTornadoSpawn> Tornado;
    int32 WarningSeconds = INDEX_NONE;
};

// The director owns no actors: it advances time, rolls the event and publishes spawn requests.
class BTBRUNTIME_API FWeatherDirector
{
public:
    // Seeds the stream and schedules an exploration wave for NowSeconds, matching StartExploration.
    void StartExploration(double NowSeconds, int32 Seed);
    // Advances the exploration schedule, then the active event.
    FWeatherFrame TickExploration(double NowSeconds, const FVector& FocusCm);
    // Rolls a new event when none is active. Returns true when one started.
    bool BeginWave(double NowSeconds);
    // Forces a specific event for authored scenarios and tests; the same warning/duration/lifetime rules apply.
    bool BeginEvent(EWeatherEvent Event, double NowSeconds);
    FWeatherFrame Tick(double NowSeconds, const FVector& FocusCm);
    void Clear();

    bool HasEvent() const { return Current != EWeatherEvent::None; }
    EWeatherEvent GetCurrentEvent() const { return Current; }
    double GetStartsAt() const { return StartsAt; }
    double GetEndsAt() const { return EndsAt; }
    double GetNextMeteorAt() const { return NextMeteorAt; }
    double GetNextExplorationWave() const { return NextExplorationWave; }
    bool HasSeededStream() const { return bHasStream; }

    FWeatherSettings& GetMutableSettings() { return Settings; }
    const FWeatherSettings& GetSettings() const { return Settings; }

private:
    void Finish();
    void EnsureStream();

    FWeatherSettings Settings;
    FRandomStream Random;
    bool bHasStream = false;
    EWeatherEvent Current = EWeatherEvent::None;
    double StartsAt = 0.0;
    double EndsAt = 0.0;
    double NextMeteorAt = 0.0;
    double NextExplorationWave = TNumericLimits<double>::Max();
    bool bTornadoSpawned = false;
};
}
