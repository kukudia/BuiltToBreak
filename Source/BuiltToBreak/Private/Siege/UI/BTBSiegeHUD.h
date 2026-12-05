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
    bool AreToolsOpen() const { return bPropulsionOpen || bDiagnosticsOpen; }
    void TogglePropulsion();
    void ToggleDiagnostics();
    void CloseTools();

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
    void DrawThreatMarkers(const class ABTBSiegeStage& Stage, TConstArrayView<const ABTBVehicle*> VisibleNameplates,
        TConstArrayView<FBox2D> Reserved);
    FBox2D DrawCombatFeed(const class ABTBSiegeStage& Stage);
    void DrawPropulsion(const class ABTBSiegeStage& Stage, const FVector2D& Origin);
    void DrawToolButtons(const class ABTBSiegeStage& Stage);
    void DrawDiagnostics(const FVector2D& Origin, float Width);
    void DrawDiagnosticOverlays(const class ABTBSiegeStage& Stage);
    void DrawDiagnosticPartStatus(const ABTBVehicle& Ship, TConstArrayView<BTB::Power::FPowerNode> Nodes,
        TConstArrayView<BTB::Power::FPowerNodeState> States, const FVector& CameraLocation);
    UPROPERTY(Transient)
    TObjectPtr<class UBTBPartStatusIcons> PartStatusIcons;
    bool bTriedLoadingPartStatusIcons = false;
    enum class EDiagnostic : uint8
    {
        PowerCoverage,
        PowerConnections,
        ConnectionStatus,
        Durability,
        PowerStatus,
        FlightRoutes,
        Count
    };
    enum class EDiagnosticTeam : uint8 { All, Friendly, Hostile };
    bool IsDiagnosticEnabled(EDiagnostic Flag) const { return DiagnosticFlags[static_cast<int32>(Flag)]; }
    bool bPropulsionOpen = false;
    bool bDiagnosticsOpen = false;
    bool DiagnosticFlags[static_cast<int32>(EDiagnostic::Count)] = {};
    EDiagnosticTeam DiagnosticTeam = EDiagnosticTeam::All;
    int32 PropulsionTab = 2;
    int32 PropulsionPage = 0;
    double NextPropulsionSample = 0.0;
    TWeakObjectPtr<const ABTBVehicle> PropulsionOwner;
    TArray<FBTBThrusterReading> ThrusterReadings;
    TArray<FNameplate> Nameplates;
    struct FThreatDistance
    {
        int32 Meters = 0;
        double RefreshAt = 0.0;
    };
    TMap<TWeakObjectPtr<const ABTBVehicle>, FThreatDistance> ThreatDistanceSamples;
    TWeakObjectPtr<const class ABTBSiegeStage> NameplateStage;
    double NextNameplateSample = 0.0;
    void DrawSpectatorPanel(const class ABTBSiegeStage& Stage);
    void DrawHangarMarkers(const class ABTBSiegeStage& Stage, float PanelRight, float PanelBottom);
    void DrawSiegeDefeat(const class ABTBSiegeStage& Stage, bool bCanReturnToMenu);
    void DrawWaveClear(const class ABTBSiegeStage& Stage);
    void DrawPlayerKillNotice(const class ABTBSiegeStage& Stage);
    void DrawLootBeacons(TConstArrayView<TObjectPtr<class ABTBLootDrop>> Drops, float PanelRight, float PanelBottom);
    void DrawCommandButton(FName Name, const FString& Label, const FVector2D& Position, float Width,
        bool bEnabled, const FString& Detail = FString());
};
