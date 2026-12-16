// Instantiates the weather director's requests in the owning level and retires them at event end.
#include "Weather/WeatherPresentation.h"
#include "BTBAudioSubsystem.h"
#include "Engine/GameInstance.h"

#include "Engine/World.h"
#include "Weather/BTBMeteor.h"
#include "Weather/BTBTornado.h"
#include "Weather/WeatherDirector.h"

#define LOCTEXT_NAMESPACE "BTBWeather"

namespace BTB::Weather
{
void FWeatherPresentation::Apply(AActor& Owner, const FWeatherDirector& Director, const FWeatherFrame& Frame)
{
    if (!Director.HasEvent())
    {
        RetireEvent(false);
        return;
    }

    FActorSpawnParameters Params;
    Params.Owner = &Owner;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    UWorld& World = *Owner.GetWorld();
    Meteors.RemoveAll([](const TWeakObjectPtr<ABTBMeteor>& Meteor) { return !Meteor.IsValid(); });
    for (const FMeteorSpawn& Spawn : Frame.Meteors)
    {
        if (auto* Meteor = World.SpawnActor<ABTBMeteor>(ABTBMeteor::StaticClass(), Spawn.LaunchCm,
            FRotator::ZeroRotator, Params))
        {
            Meteor->Initialize(Spawn, Director.GetSettings().MeteorLifetimeSeconds);
            Meteors.Add(Meteor);
            ++TotalMeteors;
        }
    }
    if (Frame.Tornado.IsSet() && !Tornado.IsValid())
    {
        if (auto* Actor = World.SpawnActor<ABTBTornado>(ABTBTornado::StaticClass(), Frame.Tornado->FocusCm,
            FRotator::ZeroRotator, Params))
        {
            Actor->Initialize(Frame.Tornado.GetValue());
            Tornado = Actor;
        }
    }

    // Canvas reads cached text; localization and formatting only run on a countdown or phase change.
    if (WarningSeconds != Frame.WarningSeconds)
    {
        if (WarningSeconds <= 0 && Frame.WarningSeconds > 0)
        {
            UBTBAudioSubsystem::Notify(&Owner, BTB::Audio::EBTBSfx::Warning);
        }
        WarningSeconds = Frame.WarningSeconds;
        const FText Name = Director.GetCurrentEvent() == EWeatherEvent::Tornado
            ? LOCTEXT("Tornado", "TORNADO") : LOCTEXT("MeteorShower", "METEOR SHOWER");
        FNumberFormattingOptions Options;
        Options.MinimumIntegralDigits = 2;
        Banner = (WarningSeconds > 0
            ? FText::Format(LOCTEXT("Countdown", "{0}  /  IN {1}s"), Name, FText::AsNumber(WarningSeconds, &Options))
            : FText::Format(LOCTEXT("Active", "{0}  /  ACTIVE"), Name)).ToString();
    }
}

void FWeatherPresentation::Clear()
{
    RetireEvent(true);
}

void FWeatherPresentation::RetireEvent(bool bDestroyRemnants)
{
    Meteors.RemoveAll([bDestroyRemnants](const TWeakObjectPtr<ABTBMeteor>& Entry)
    {
        auto* Meteor = Entry.Get();
        if (!Meteor)
        {
            return true;
        }
        if (bDestroyRemnants || !Meteor->HasImpacted())
        {
            Meteor->Destroy();
            return true;
        }
        return false;
    });
    if (auto* Actor = Tornado.Get())
    {
        Actor->Destroy();
    }
    Tornado.Reset();
    Banner.Reset();
    WarningSeconds = INDEX_NONE;
}

int32 FWeatherPresentation::GetMeteorCount() const
{
    int32 Count = 0;
    for (const TWeakObjectPtr<ABTBMeteor>& Entry : Meteors)
    {
        Count += Entry.IsValid() ? 1 : 0;
    }
    return Count;
}

ABTBMeteor* FWeatherPresentation::GetLastMeteor() const
{
    return Meteors.IsEmpty() ? nullptr : Meteors.Last().Get();
}

ABTBTornado* FWeatherPresentation::GetTornado() const
{
    return Tornado.Get();
}
}

#undef LOCTEXT_NAMESPACE
