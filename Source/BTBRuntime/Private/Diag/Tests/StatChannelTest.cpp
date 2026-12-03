// Covers the fixed BTB counter set, its Insights emission, and the deterministic CSV snapshot.
#include "Diag/StatChannel.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include <limits>

using namespace BTB::Diag;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBStatChannelTest, "BTB.Diag.Stats",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBStatChannelTest::RunTest(const FString& Parameters)
{
    FStatChannel::Reset();
    TestEqual(TEXT("Nine counters are published"), FStatChannel::GetCount(), 9);
    TSet<FString> Names;
    for (int32 Index = 0; Index < FStatChannel::GetCount(); ++Index)
    {
        const EStat Stat = static_cast<EStat>(Index);
        const FString Name = FStatChannel::GetName(Stat);
        TestTrue(TEXT("Every counter is namespaced"), Name.StartsWith(TEXT("BTB.")));
        TestFalse(TEXT("Counter names are unique"), Names.Contains(Name));
        Names.Add(Name);
    }
    TestTrue(TEXT("Ship count is an integer counter"), FStatChannel::IsInteger(EStat::Ships));
    TestFalse(TEXT("Dropped milliseconds is a float counter"),
        FStatChannel::IsInteger(EStat::DroppedMilliseconds));

    FStatChannel::SetNumber(EStat::Ships, 40);
    FStatChannel::SetNumber(EStat::ActiveShips, int64(37));
    FStatChannel::SetNumber(EStat::DroppedMilliseconds, 1.5);
    FStatChannel::Add(EStat::Steps, 3.0);
    FStatChannel::Add(EStat::Steps, 4.0);
    TestEqual(TEXT("Integer counters round-trip"), FStatChannel::GetInteger(EStat::Ships), int64(40));
    TestEqual(TEXT("Float counters round-trip"), FStatChannel::GetNumber(EStat::DroppedMilliseconds), 1.5, 1e-6);
    TestEqual(TEXT("Add accumulates"), FStatChannel::GetInteger(EStat::Steps), int64(7));
    TestEqual(TEXT("Unset counters read zero"), FStatChannel::GetInteger(EStat::PowerRebuilds), int64(0));

    FStatChannel::SetNumber(EStat::Ships, std::numeric_limits<double>::infinity());
    TestEqual(TEXT("Non-finite values are ignored"), FStatChannel::GetInteger(EStat::Ships), int64(40));
    FStatChannel::SetNumber(EStat::Count, int64(1));
    TestEqual(TEXT("Out-of-range counters are ignored"), FStatChannel::GetInteger(EStat::Count), int64(0));

    // The CSV is deterministic and stable across the dashboard contract.
    const FString Expected = TEXT("name,type,value\n"
        "BTB.Ships,int,40\n"
        "BTB.Ships.Active,int,37\n"
        "BTB.Ships.Sleeping,int,0\n"
        "BTB.Ships.Static,int,0\n"
        "BTB.Sim.Steps,int,7\n"
        "BTB.Sim.DroppedMilliseconds,float,1.500\n"
        "BTB.Power.Rebuilds,int,0\n"
        "BTB.Flight.HoverUnits,int,0\n"
        "BTB.Assembly.Fragments,int,0\n");
    TestEqual(TEXT("CSV rows follow the counter order"), FStatChannel::ToCsv(), Expected);

    const FString Directory = FPaths::ProjectSavedDir() / TEXT("StatTests") / FGuid::NewGuid().ToString();
    struct FCleanup
    {
        FString Directory;
        ~FCleanup() { IFileManager::Get().DeleteDirectory(*Directory, false, true); }
    } Cleanup{Directory};
    const FString Path = Directory / TEXT("stats.csv");
    FString Error;
    if (!TestTrue(TEXT("CSV writes"), FStatChannel::WriteCsv(Path, Error)))
    {
        AddError(Error);
        return false;
    }
    FString Written;
    if (!TestTrue(TEXT("CSV reads back"), FFileHelper::LoadFileToString(Written, *Path)))
    {
        return false;
    }
    TestEqual(TEXT("Written CSV matches the snapshot"), Written, Expected);

    // Emitting must be safe whether or not the counters channel is enabled.
    FStatChannel::Emit();

    FStatChannel::Reset();
    TestEqual(TEXT("Reset clears integers"), FStatChannel::GetInteger(EStat::Ships), int64(0));
    TestEqual(TEXT("Reset clears floats"), FStatChannel::GetNumber(EStat::DroppedMilliseconds), 0.0, 1e-9);
    return true;
}
#endif
