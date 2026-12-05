// Draws the siege stage's current state and keyboard actions in the overview.
#pragma once

#include "GameFramework/HUD.h"
#include "Sim/BTBVehicle.h"
#include "BTBSiegeHUD.generated.h"

UCLASS()
class ABTBSiegeHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
    virtual void NotifyHitBoxClick(FName BoxName) override;
    bool IsPropulsionOpen() const { return bPropulsionOpen; }
    void TogglePropulsion() { bPropulsionOpen = !bPropulsionOpen; }

private:
    struct FNameplate
    {
        TWeakObjectPtr<const class ABTBVehicle> Ship;
        FString Title;
        FLinearColor Accent;
        float Health = 0.0f;
        float MaxHealth = 0.0f;
        float Core = 0.0f;
        float MaxCore = 0.0f;
        float Trail = 0.0f;
        double DamageAt = 0.0;
        bool bOccluded = false;
    };
    void DrawNameplates(const class ABTBSiegeStage& Stage, float PanelRight, float PanelBottom);
    float DrawCombatFeed(const class ABTBSiegeStage& Stage);
    void DrawPropulsion(const class ABTBSiegeStage& Stage);
    bool bPropulsionOpen = false;
    int32 PropulsionTab = 2;
    int32 PropulsionPage = 0;
    double NextPropulsionSample = 0.0;
    TWeakObjectPtr<const ABTBVehicle> PropulsionOwner;
    TArray<FBTBThrusterReading> ThrusterReadings;
    TArray<FNameplate> Nameplates;
    TWeakObjectPtr<const class ABTBSiegeStage> NameplateStage;
    double NextNameplateSample = 0.0;
    void DrawSpectatorPanel(const class ABTBSiegeStage& Stage);
    void DrawSiegeDefeat(const class ABTBSiegeStage& Stage, bool bCanReturnToMenu);
    void DrawWaveClear(const class ABTBSiegeStage& Stage);
    void DrawLootBeacons(TConstArrayView<TObjectPtr<class ABTBLootDrop>> Drops, float PanelRight, float PanelBottom);
    void DrawCommandButton(FName Name, const FString& Label, const FVector2D& Position, float Width,
        bool bEnabled, const FString& Detail = FString());
};
