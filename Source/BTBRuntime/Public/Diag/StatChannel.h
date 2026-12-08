// Publishes the fixed BTB.* counter set: local snapshot for tests and CSV, plus the Insights counters channel.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Diag
{
// Names are part of the dashboard contract; append new counters at the end of the list.
enum class EStat : uint8
{
    Ships = 0,
    ActiveShips,
    SleepingShips,
    StaticShips,
    Steps,
    DroppedMilliseconds,
    PowerRebuilds,
    HoverPoweredUnits,
    Fragments,
    Count,
};

class BTBRUNTIME_API FStatChannel
{
public:
    static const TCHAR* GetName(EStat Stat);
    static bool IsInteger(EStat Stat);
    static int32 GetCount();

    static void SetInteger(EStat Stat, int64 Value);
    static void SetNumber(EStat Stat, double Value);
    static void Add(EStat Stat, double Delta);
    static int64 GetInteger(EStat Stat);
    static double GetNumber(EStat Stat);
    static void Reset();

    // Emits every counter through TRACE_INT_VALUE / TRACE_FLOAT_VALUE so Insights lists them beside engine counters.
    // Safe to call every frame; the trace layer ignores it when the Counters channel is off.
    static void Emit();

    // Deterministic "name,type,value" rows in enum order, used by tests and saved reports.
    static FString ToCsv();
    static bool WriteCsv(const FString& Path, FString& OutError);
};
}
