// Checks the bounded kill-notice queue used by the production Exploration and Siege HUD.
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/BTBCombatHudState.h"

#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBCombatHudStateTest, "BTB.UI.CombatHudState",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBCombatHudStateTest::RunTest(const FString& Parameters)
{
    FBTBPlayerKillNotices Notices;
    for (int32 Index = 0; Index < 6; ++Index)
    {
        Notices.Publish(FString::Printf(TEXT("PATROL %d"), Index), TEXT("DESTROYED"));
    }

    TestEqual(TEXT("Every credited kill is counted once"), Notices.GetCount(), 6);
    Notices.Advance(10.0);
    TestEqual(TEXT("The first notice appears immediately"), Notices.GetCurrent().Title, FString(TEXT("PATROL 0")));
    TestEqual(TEXT("Queued notices shorten the display window"), Notices.GetDuration(), 1.15);

    Notices.Advance(11.14);
    TestEqual(TEXT("An active notice remains until its deadline"), Notices.GetCurrent().Title, FString(TEXT("PATROL 0")));
    Notices.Advance(11.16);
    TestEqual(TEXT("The next kill is shown in order"), Notices.GetCurrent().Title, FString(TEXT("PATROL 1")));
    TestEqual(TEXT("The detail is retained"), Notices.GetCurrent().Detail, FString(TEXT("DESTROYED")));

    Notices.Advance(20.0);
    Notices.Advance(22.9);
    TestEqual(TEXT("The fourth queued notice is displayed before the combined entry"), Notices.GetCurrent().Title,
        FString(TEXT("PATROL 3")));
    Notices.Advance(24.1);
    TestEqual(TEXT("Overflow is combined after four queued notices"), Notices.GetCurrent().Title,
        FString(TEXT("2 ADDITIONAL TARGETS")));
    TestEqual(TEXT("The final notice receives the full display time"), Notices.GetDuration(), 2.8);
    return true;
}

#endif
