// C01-8: distant wreck fragments return to the pool after staying far for the grace time.
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Sim/BTBFragment.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBFragmentCleanupTest, "BTB.Sim.FragmentCleanup",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBFragmentCleanupTest::RunTest(const FString& Parameters)
{
    float FarSeconds = 0.0f;
    TestFalse(TEXT("A near fragment never accumulates far time"),
        ABTBFragment::AccumulateFarTime(19000.0f, 0.5f, 20000.0f, 10.0f, FarSeconds));
    TestEqual(TEXT("The near check resets the timer"), FarSeconds, 0.0f);
    TestFalse(TEXT("A far fragment waits out the grace time"),
        ABTBFragment::AccumulateFarTime(21000.0f, 9.5f, 20000.0f, 10.0f, FarSeconds));
    TestTrue(TEXT("A far fragment is culled after the grace time"),
        ABTBFragment::AccumulateFarTime(21000.0f, 0.5f, 20000.0f, 10.0f, FarSeconds));
    TestTrue(TEXT("The timer kept counting"), FarSeconds >= 10.0f);
    TestFalse(TEXT("Returning to the player resets the timer"),
        ABTBFragment::AccumulateFarTime(1000.0f, 0.5f, 20000.0f, 10.0f, FarSeconds));
    TestEqual(TEXT("The reset clears the accumulated time"), FarSeconds, 0.0f);
    return true;
}

#endif
