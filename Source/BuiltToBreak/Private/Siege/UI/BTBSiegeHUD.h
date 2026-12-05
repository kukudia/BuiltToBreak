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
    void DrawSpectatorPanel(const class ABTBSiegeStage& Stage);
    void DrawSiegeDefeat(const class ABTBSiegeStage& Stage, bool bCanReturnToMenu);
    void DrawWaveClear(const class ABTBSiegeStage& Stage);
    void DrawLootBeacons(TConstArrayView<TObjectPtr<class ABTBLootDrop>> Drops, float PanelRight, float PanelBottom);
    void DrawCommandButton(FName Name, const FString& Label, const FVector2D& Position, float Width,
        bool bEnabled, const FString& Detail = FString());
};
