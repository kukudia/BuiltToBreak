// P2 UI routing contract: a screen stack independent from widgets and Slate.
#pragma once

#include "CoreMinimal.h"

namespace BTB::UI
{
class BTBRUNTIME_API FScreenStack
{
public:
    bool Push(FName Screen);
    bool Pop();
    bool Replace(FName Screen);
    bool Contains(FName Screen) const { return Screens.Contains(Screen); }
    FName GetTop() const { return Screens.IsEmpty() ? NAME_None : Screens.Last(); }
    int32 Num() const { return Screens.Num(); }
    const TArray<FName>& GetScreens() const { return Screens; }
    void Reset();

private:
    TArray<FName> Screens;
};
}
