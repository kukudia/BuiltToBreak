// Draws the formal Exploration and Siege overlays from the active game mode.
#pragma once

#include "GameFramework/HUD.h"
#include "Sim/BTBVehicle.h"
#include "UI/BTBCombatHudState.h"
#include "BTBSiegeHUD.generated.h"

enum class EBTBPartStatus : uint8;

UCLASS()
class ABTBSiegeHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
    virtual void NotifyHitBoxClick(FName BoxName) override;
    // A consumed HUD press stays consumed through view/hitbox changes, until its release.
    bool UpdateScenePointerBlocked(bool bDown, bool bJustPressed);
    bool IsPropulsionOpen() const { return bPropulsionOpen; }
    bool IsDiagnosticsOpen() const { return bDiagnosticsOpen; }
    bool AreToolsOpen() const { return bPropulsionOpen || bDiagnosticsOpen; }
    // The hover set AHUD derives from the same viewport-relative mouse position that dispatches clicks.
    bool IsHitBoxHovered(FName InName) const { return HitBoxesOver.Contains(InName); }
    void TogglePropulsion();
    void ToggleDiagnostics();
    void CloseTools();
    void ToggleExplorationStatus() { ToggleDiagnostics(); }

private:
    bool bPointerConsumed = false;
    struct FNameplate
    {
        TWeakObjectPtr<const AActor> Actor;
        TOptional<EBTBStructureMarker> StructureMarker;
        FString Title;
        FLinearColor Accent;
        float Health = 0.0f;
        float MaxHealth = 0.0f;
        float Core = 0.0f;
        float MaxCore = 0.0f;
        float Trail = 0.0f;
        double DamageAt = 0.0;
        double NextOcclusionAt = 0.0;
        FVector Anchor = FVector::ZeroVector;
        float Alpha = 0.0f;
        bool bTracked = true;
        bool bOccluded = false;
    };
    void DrawNameplates(const class ABTBSiegeStage* Siege, const class ABTBWorldStage* Exploration,
        float PanelRight, float PanelBottom);
    void DrawThreatMarkers(const class ABTBSiegeStage& Stage, TConstArrayView<const ABTBVehicle*> VisibleNameplates,
        TConstArrayView<FBox2D> Reserved);
    FBox2D DrawCombatFeed(TConstArrayView<FBTBCombatNotice> Notices, float Top);
    void DrawPropulsion(const ABTBVehicle* Ship, const FString& OwnerLabel, const FVector2D& Origin);
    bool HandlePropulsionClick(FName BoxName);
    bool HandleDiagnosticsClick(FName BoxName);
    void DrawToolButtons(const class ABTBSiegeStage& Stage);
    void DrawDiagnostics(const FVector2D& Origin, float Width);
    void DrawDiagnosticOverlays(const class ABTBSiegeStage& Stage);
    void DrawExplorationDiagnostics(const ABTBVehicle& Ship);
    void DrawDiagnosticPartStatus(const ABTBVehicle& Ship, TConstArrayView<BTB::Power::FPowerNode> Nodes,
        TConstArrayView<BTB::Power::FPowerNodeState> States, const FVector& CameraLocation, bool bShowAll = false);
    void DrawStructurePartStatus(const ABTBSiegeStage* Siege, const ABTBWorldStage* Exploration, const FVector& Eye);
    void DrawPartStatusAt(int32 Index, const FVector& Position, const FVector& Eye, const FCollisionQueryParams& Query,
        TConstArrayView<EBTBPartStatus> Statuses, TMap<int32, float>& PartAlpha);
    TMap<TWeakObjectPtr<const AActor>, TMap<int32, float>> PartStatusVisibility;
    UPROPERTY(Transient)
    TObjectPtr<class UBTBPartStatusIcons> PartStatusIcons;
    // Runtime-cached Noto Sans SC Bold used by the wave-clear banner so the large glyphs stay crisp.
    UPROPERTY(Transient)
    TObjectPtr<class UFont> WaveClearFont;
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
    bool bStructurePage = false;
    bool bStructureLocked = false;
    TWeakObjectPtr<AActor> StructureTarget;
    FVector StructureFocus = FVector::ZeroVector;
    FVector2D StructureOrigin = FVector2D::ZeroVector;
    FString StructureStats;
    void InspectStructure(const AActor* Fallback);
    void DrawStructurePage(const FVector2D& Origin);
    bool HandleStructureClick(FName Name);
    bool DiagnosticFlags[static_cast<int32>(EDiagnostic::Count)] = {};
    EDiagnosticTeam DiagnosticTeam = EDiagnosticTeam::All;
    int32 PropulsionTab = 0;
    int32 PropulsionPage = 0;
    int32 PreviewDesignPage = 0;
    int32 LastPreviewHangar = INDEX_NONE;
    void ResetShipPicker(const ABTBSiegeStage& Stage, int32 Slot);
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
    TWeakObjectPtr<const AActor> NameplateStage;
    double NextNameplateSample = 0.0;
    void DrawSpectatorPanel(const class ABTBSiegeStage& Stage);
    void DrawBattleBar(const class ABTBSiegeStage& Stage);
    void DrawDeployDesignList(const class ABTBSiegeStage& Stage, float Top);
    void DrawShipActionsCard(const class ABTBSiegeStage& Stage);
    void DrawHangarMarkers(const class ABTBSiegeStage& Stage, float PanelRight, float PanelBottom);
    void DrawDurabilityRow(const TCHAR* Label, float Current, float Maximum, float Top);
    void DrawSiegeDefeat(const class ABTBSiegeStage& Stage, bool bCanReturnToMenu);
    void DrawWaveClear(const class ABTBSiegeStage& Stage);
    void DrawPlayerKillNotice(const FBTBPlayerKillNotices& Notices);
    void DrawLootBeacons(TConstArrayView<TObjectPtr<class ABTBLootDrop>> Drops, float PanelRight, float PanelBottom);
    void DrawCommandButton(FName Name, const FString& Label, const FVector2D& Position, float Width,
        bool bEnabled, const FString& Detail = FString(),
        FLinearColor Fill = FLinearColor(0.055f, 0.24f, 0.33f, 0.98f), int32 Priority = 0);
};
