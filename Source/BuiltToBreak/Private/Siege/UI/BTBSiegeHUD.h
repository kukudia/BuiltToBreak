// Draws the siege stage's current state and keyboard actions in the overview.
#pragma once

#include "GameFramework/HUD.h"
#include "BTBSiegeHUD.generated.h"

UCLASS()
class ABTBSiegeHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
    virtual void NotifyHitBoxClick(FName BoxName) override;

private:
    void DrawLootBeacons(const class ABTBSiegeStage& Stage, float PanelBottom);
    void DrawCommandButton(FName Name, const FString& Label, const FVector2D& Position, float Width,
        bool bEnabled, const FString& Detail = FString());
};
