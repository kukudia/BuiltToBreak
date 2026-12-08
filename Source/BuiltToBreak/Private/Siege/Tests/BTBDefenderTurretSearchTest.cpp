// Exercises the scheduler used by Meridian, with more due mounts than the frame budget.
#include "Siege/DefenderTurretSearch.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBDefenderTurretSearchTest, "BTB.Siege.DefenderTurretSearch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTBDefenderTurretSearchTest::RunTest(const FString& Parameters)
{
    constexpr int32 MountCount = 160;
    int32 NextMount = 0;
    TBitArray<> Seen(false, MountCount);
    for (int32 Frame = 0; Frame < 10; ++Frame)
    {
        int32 Granted = 0;
        BTB::Siege::GrantDefenderTurretSearches(MountCount, NextMount, [&](int32 Mount)
        {
            TestFalse(TEXT("Even when all mounts stay eligible, no mount repeats before others get a turn"), Seen[Mount]);
            Seen[Mount] = true;
            ++Granted;
            return true;
        });
        TestEqual(TEXT("One frame grants exactly 16 searches under load"), Granted, 16);
    }
    TestEqual(TEXT("160 mounts have all received a turn after ten frames"), Seen.CountSetBits(), MountCount);

    NextMount = 150;
    TArray<int32> Sparse;
    BTB::Siege::GrantDefenderTurretSearches(8, NextMount, [&](int32 Mount)
    {
        if (Mount != 0 && Mount != 7)
        {
            return false;
        }
        Sparse.Add(Mount);
        return true;
    });
    TestTrue(TEXT("After roster shrink, sparse due mounts are both reached across the wrap"),
        Sparse == TArray<int32>{7, 0});
    BTB::Siege::GrantDefenderTurretSearches(0, NextMount, [](int32) { return false; });
    TestEqual(TEXT("An empty roster resets the cursor"), NextMount, 0);
    return true;
}
#endif
