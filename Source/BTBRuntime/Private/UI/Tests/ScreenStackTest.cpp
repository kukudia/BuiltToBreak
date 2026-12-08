// Covers push/pop/replace and duplicate suppression for the UI router.
#include "UI/ScreenStack.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::UI;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBScreenStackTest, "BTB.UI.ScreenStack",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBScreenStackTest::RunTest(const FString& Parameters)
{
    FScreenStack Stack;
    TestEqual(TEXT("A new stack is empty"), Stack.Num(), 0);
    TestTrue(TEXT("No top screen on an empty stack"), Stack.GetTop().IsNone());
    TestFalse(TEXT("Pop on an empty stack fails"), Stack.Pop());

    TestTrue(TEXT("Push main menu"), Stack.Push(TEXT("MainMenu")));
    TestTrue(TEXT("Push gameplay"), Stack.Push(TEXT("Gameplay")));
    TestEqual(TEXT("Two screens are stacked"), Stack.Num(), 2);
    TestEqual(TEXT("The top screen is gameplay"), Stack.GetTop(), FName(TEXT("Gameplay")));
    TestTrue(TEXT("The stack contains both"), Stack.Contains(TEXT("MainMenu")) && Stack.Contains(TEXT("Gameplay")));

    TestTrue(TEXT("Pushing an existing screen moves it to the top"), Stack.Push(TEXT("MainMenu")));
    TestEqual(TEXT("Duplicates are not stacked"), Stack.Num(), 2);
    TestEqual(TEXT("The existing screen is now on top"), Stack.GetTop(), FName(TEXT("MainMenu")));

    TestTrue(TEXT("Replace swaps the top"), Stack.Replace(TEXT("Pause")));
    TestEqual(TEXT("Replace keeps the depth"), Stack.Num(), 2);
    TestEqual(TEXT("The top is the replacement"), Stack.GetTop(), FName(TEXT("Pause")));

    TestTrue(TEXT("Pop removes the top"), Stack.Pop());
    TestEqual(TEXT("The underlying screen returns"), Stack.GetTop(), FName(TEXT("Gameplay")));
    TestTrue(TEXT("Pop removes the last screen"), Stack.Pop());
    TestFalse(TEXT("An empty stack reports nothing"), Stack.Contains(TEXT("Gameplay")));

    TestFalse(TEXT("Pushing none is rejected"), Stack.Push(NAME_None));
    TestFalse(TEXT("Replacing with none is rejected"), Stack.Replace(NAME_None));

    Stack.Push(TEXT("MainMenu"));
    Stack.Reset();
    TestEqual(TEXT("Reset clears the stack"), Stack.Num(), 0);
    return true;
}
#endif
