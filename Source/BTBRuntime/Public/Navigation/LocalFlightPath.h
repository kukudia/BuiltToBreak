// Finds bounded routes for a hull whose flight controller changes height before moving horizontally.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Nav
{
struct FLocalFlightSettings
{
    double CellCm = 600.0;
    double RadiusCm = 9600.0;
    double MaxClimbCm = 3200.0;
    double MaxDescentCm = 1200.0;
    int32 NodeBudget = 1024;
};

class BTBRUNTIME_API FLocalFlightPath
{
public:
    using FClearSegment = TFunctionRef<bool(const FVector&, const FVector&)>;

    // Every returned leg is safe for the same vertical-then-horizontal sequence used by the pilot.
    static bool IsLegClear(const FVector& From, const FVector& To, FClearSegment Clear);
    static bool Find(const FVector& Start, const FVector& Goal, double CruiseHeightCm,
        const FLocalFlightSettings& Settings, FClearSegment Clear, TArray<FVector>& OutPoints);
};
}
