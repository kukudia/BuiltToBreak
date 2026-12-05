// Shared world-side weather actor lifetime and warning text for exploration and siege.
#pragma once

#include "CoreMinimal.h"

class ABTBMeteor;
class ABTBTornado;
namespace BTB::Weather
{
class FWeatherDirector;
struct FWeatherFrame;

class BUILTTOBREAK_API FWeatherPresentation
{
public:
    void Apply(AActor& Owner, const FWeatherDirector& Director, const FWeatherFrame& Frame);
    void Clear();

    const FString& GetBanner() const { return Banner; }
    int32 GetWarningSeconds() const { return WarningSeconds; }
    int32 GetMeteorCount() const;
    int32 GetTotalMeteors() const { return TotalMeteors; }
    ABTBMeteor* GetLastMeteor() const;
    ABTBTornado* GetTornado() const;

private:
    void RetireEvent(bool bDestroyRemnants);

    TArray<TWeakObjectPtr<ABTBMeteor>> Meteors;
    TWeakObjectPtr<ABTBTornado> Tornado;
    FString Banner;
    int32 WarningSeconds = INDEX_NONE;
    int32 TotalMeteors = 0;
};
}
