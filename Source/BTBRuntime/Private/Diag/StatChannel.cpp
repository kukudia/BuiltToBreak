// Keeps one snapshot of the BTB counters and forwards them to the engine counters channel on demand.
#include "Diag/StatChannel.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CountersTrace.h"

namespace BTB::Diag
{
namespace
{
struct FStatDefinition
{
    const TCHAR* Name;
    bool bInteger;
};

constexpr int32 StatCount = static_cast<int32>(EStat::Count);

const FStatDefinition Definitions[StatCount] = {
    {TEXT("BTB.Ships"), true},
    {TEXT("BTB.Ships.Active"), true},
    {TEXT("BTB.Ships.Sleeping"), true},
    {TEXT("BTB.Ships.Static"), true},
    {TEXT("BTB.Sim.Steps"), true},
    {TEXT("BTB.Sim.DroppedMilliseconds"), false},
    {TEXT("BTB.Power.Rebuilds"), true},
    {TEXT("BTB.Flight.HoverUnits"), true},
    {TEXT("BTB.Assembly.Fragments"), true},
};

double CounterValues[StatCount] = {};

bool IsValid(EStat Stat)
{
    return static_cast<int32>(Stat) >= 0 && static_cast<int32>(Stat) < StatCount;
}
}

const TCHAR* FStatChannel::GetName(EStat Stat)
{
    return IsValid(Stat) ? Definitions[static_cast<int32>(Stat)].Name : TEXT("");
}

bool FStatChannel::IsInteger(EStat Stat)
{
    return IsValid(Stat) && Definitions[static_cast<int32>(Stat)].bInteger;
}

int32 FStatChannel::GetCount()
{
    return StatCount;
}

void FStatChannel::SetInteger(EStat Stat, int64 Value)
{
    SetNumber(Stat, static_cast<double>(Value));
}

void FStatChannel::SetNumber(EStat Stat, double Value)
{
    if (IsValid(Stat) && FMath::IsFinite(Value))
    {
        CounterValues[static_cast<int32>(Stat)] = Value;
    }
}

void FStatChannel::Add(EStat Stat, double Delta)
{
    if (IsValid(Stat) && FMath::IsFinite(Delta))
    {
        CounterValues[static_cast<int32>(Stat)] += Delta;
    }
}

int64 FStatChannel::GetInteger(EStat Stat)
{
    return IsValid(Stat) ? static_cast<int64>(CounterValues[static_cast<int32>(Stat)]) : 0;
}

double FStatChannel::GetNumber(EStat Stat)
{
    return IsValid(Stat) ? CounterValues[static_cast<int32>(Stat)] : 0.0;
}

void FStatChannel::Reset()
{
    for (double& Value : CounterValues)
    {
        Value = 0.0;
    }
}

void FStatChannel::Emit()
{
    // The counters channel accepts inline counters keyed by name; one literal per counter keeps the
    // dashboard contract stable even if the enum order changes.
    TRACE_INT_VALUE(TEXT("BTB.Ships"), GetInteger(EStat::Ships));
    TRACE_INT_VALUE(TEXT("BTB.Ships.Active"), GetInteger(EStat::ActiveShips));
    TRACE_INT_VALUE(TEXT("BTB.Ships.Sleeping"), GetInteger(EStat::SleepingShips));
    TRACE_INT_VALUE(TEXT("BTB.Ships.Static"), GetInteger(EStat::StaticShips));
    TRACE_INT_VALUE(TEXT("BTB.Sim.Steps"), GetInteger(EStat::Steps));
    TRACE_FLOAT_VALUE(TEXT("BTB.Sim.DroppedMilliseconds"), GetNumber(EStat::DroppedMilliseconds));
    TRACE_INT_VALUE(TEXT("BTB.Power.Rebuilds"), GetInteger(EStat::PowerRebuilds));
    TRACE_INT_VALUE(TEXT("BTB.Flight.HoverUnits"), GetInteger(EStat::HoverPoweredUnits));
    TRACE_INT_VALUE(TEXT("BTB.Assembly.Fragments"), GetInteger(EStat::Fragments));
}

FString FStatChannel::ToCsv()
{
    FString Csv = TEXT("name,type,value\n");
    for (int32 Index = 0; Index < StatCount; ++Index)
    {
        const FStatDefinition& Definition = Definitions[Index];
        if (Definition.bInteger)
        {
            Csv += FString::Printf(TEXT("%s,int,%lld\n"), Definition.Name, static_cast<int64>(CounterValues[Index]));
        }
        else
        {
            Csv += FString::Printf(TEXT("%s,float,%.3f\n"), Definition.Name, CounterValues[Index]);
        }
    }
    return Csv;
}

bool FStatChannel::WriteCsv(const FString& Path, FString& OutError)
{
    const FString FullPath = FPaths::ConvertRelativePathToFull(Path);
    if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(FullPath), true))
    {
        OutError = FString::Printf(TEXT("Cannot create directory for %s"), *FullPath);
        return false;
    }
    if (!FFileHelper::SaveStringToFile(ToCsv(), *FullPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        OutError = FString::Printf(TEXT("Cannot write %s"), *FullPath);
        return false;
    }
    OutError.Reset();
    return true;
}
}
