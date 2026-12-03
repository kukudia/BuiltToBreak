#include "UI/ScreenStack.h"

namespace BTB::UI
{
bool FScreenStack::Push(FName Screen)
{
    if (Screen.IsNone())
    {
        return false;
    }
    // Re-pushing an existing screen keeps a single stack entry, so Back always returns to the last screen.
    Screens.Remove(Screen);
    Screens.Add(Screen);
    return true;
}

bool FScreenStack::Pop()
{
    if (Screens.IsEmpty())
    {
        return false;
    }
    Screens.Pop(EAllowShrinking::No);
    return true;
}

bool FScreenStack::Replace(FName Screen)
{
    if (Screen.IsNone())
    {
        return false;
    }
    if (Screens.IsEmpty())
    {
        Screens.Add(Screen);
    }
    else
    {
        Screens.Last() = Screen;
    }
    return true;
}

void FScreenStack::Reset()
{
    Screens.Reset();
}
}
