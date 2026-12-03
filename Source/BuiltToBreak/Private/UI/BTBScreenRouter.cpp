#include "UI/BTBScreenRouter.h"

void UBTBRouterSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Stack.Reset();
}

void UBTBRouterSubsystem::Deinitialize()
{
    Stack.Reset();
    Super::Deinitialize();
}

bool UBTBRouterSubsystem::PushScreen(FName Screen)
{
    if (!Stack.Push(Screen))
    {
        return false;
    }
    BroadcastRoute();
    return true;
}

bool UBTBRouterSubsystem::PopScreen()
{
    if (!Stack.Pop())
    {
        return false;
    }
    BroadcastRoute();
    return true;
}

bool UBTBRouterSubsystem::ReplaceScreen(FName Screen)
{
    if (!Stack.Replace(Screen))
    {
        return false;
    }
    BroadcastRoute();
    return true;
}
