// Game-instance screen routing used by menus and the HUD. The stack itself is pure and tested.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UI/ScreenStack.h"
#include "BTBScreenRouter.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FBTBRouteChanged, FName);

UCLASS()
class BUILTTOBREAK_API UBTBRouterSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    bool PushScreen(FName Screen);
    bool PopScreen();
    bool ReplaceScreen(FName Screen);
    FName GetTopScreen() const { return Stack.GetTop(); }
    int32 GetStackDepth() const { return Stack.Num(); }
    bool IsScreenActive(FName Screen) const { return Stack.GetTop() == Screen; }
    const TArray<FName>& GetScreenStack() const { return Stack.GetScreens(); }

    FBTBRouteChanged OnRouteChanged;

private:
    void BroadcastRoute() { OnRouteChanged.Broadcast(Stack.GetTop()); }

    BTB::UI::FScreenStack Stack;
};
