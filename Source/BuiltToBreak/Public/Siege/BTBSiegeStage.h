// Coordinates a siege match using the level’s authored core and hangars.
#pragma once

#include "Combat/TurretTargetSelector.h"
#include "CoreMinimal.h"
#include "Assembly/ShipAssembly.h"
#include "Bots/CollectionMission.h"
#include "GameFramework/Actor.h"
#include "Salvage/Cargo.h"
#include "Salvage/WreckSalvage.h"
#include "Siege/HangarRules.h"
#include "Siege/PhaseClock.h"
#include "Salvage/InterwaveSweep.h"
#include "Siege/SiegeMatch.h"
#include "Siege/WaveDirector.h"
#include "Weather/WeatherDirector.h"
#include "Weather/WeatherPresentation.h"
#include "UI/BTBCombatHudState.h"
#include "Sim/TurretFire.h"
#include "BTBSiegeStage.generated.h"

class UBTBSalvageSession;
class ABTBLootDrop;
class ABTBVehicle;
class ABTBRepairBot;
class ABTBSiegeHangar;
class ABTBStructureActor;
class ABTBDesignPreview;
class ABTBSiegeIsland;
class ABTBFragment;

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBSiegeStage : public AActor
{
    GENERATED_BODY()

public:
    ABTBSiegeStage();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    // Loads defender bounds and discovers the authored base. Repeated calls return the first result.
    bool InitializeStage(FString& OutError);
    bool IsStageReady() const { return bInitializedOk; }

    // Attempts one defender deployment. INDEX_NONE picks the first usable bay; a failed attempt spends nothing.
    bool DeployDefender(int32 RequestedSlot, FString& OutError);
    // Deploy-time design choice: select any existing defender design that fits the bay.
    int32 GetDefenderOptionCount() const { return DefenderOptions.Num(); }
    FString GetDefenderOptionName(int32 Index) const;
    FString GetDefenderOptionPath(int32 Index) const;
    int32 GetDefenderOptionBlockCount(int32 Index) const;
    int32 GetDefenderOptionPrice(int32 Index) const;
    bool DefenderOptionFits(int32 Slot, int32 Index) const;
    int32 GetHangarDesignIndex(int32 Slot) const;
    bool SetHangarDesign(int32 Slot, int32 Index, FString& OutStatus);
    bool ChooseHangarDesign(int32 Index, FString& OutStatus);
    bool CanChangeHangarDesign(int32 Slot) const;
    bool BeginWave(FString& OutError);
    int64 GetBaseRepairQuote() const;
    bool NeedsGroundRepair() const;
    int32 DamageTerrainSphere(const FVector& OriginCm, double RadiusCm, double Energy);
    void DamageBaseSphere(const FVector& OriginCm, double RadiusCm, double Damage,
        const FDesignExplosionDefinition* Explosion = nullptr);
    bool RepairBase(FString& OutStatus);
    int64 GetDefenderRepairQuote(int32 Slot) const;
    bool RepairDefender(int32 Slot, FString& OutStatus);

    // Test/host entry: damages the base through the same path attackers use. Defeat is latched.
    void ApplyBaseDamage(float Amount);
    // Test entry: destroys every live attacker through the normal weapon-damage path. Returns the hit count.
    int32 DestroyAttackers();

    const BTB::Siege::FSiegeMatch& GetMatch() const { return Match; }
    const BTB::Siege::FWaveDirector& GetWaveDirector() const { return Waves; }
    // Host/test read: the finite island generated for this deployment and its playable boundary.
    const ABTBSiegeIsland* GetIsland() const { return Island.Get(); }
    int32 GetHangarCount() const { return Bays.Num(); }
    int32 FindSceneHangar(const AActor* HitActor) const;
    bool TryGetHangarMarker(int32 Slot, FVector& OutLocation, bool& bOccupied) const;
    const FString& GetBaseDisplayName() const { return BaseDisplayName; }
    void SetDefenderDisplayName(FString Name) { DefenderDisplayName = MoveTemp(Name); }
    int32 GetDefenderPrice() const;
    int32 GetDefenderHitCount() const { return DefenderHitCount; }
    int32 GetCockpitBurstCount() const { return CockpitBurstCount; }
    int32 GetReleasedWreckCount() const { return ReleasedWreckCount; }
    int32 GetUsableHangarCount() const;
    int32 GetDeployedCount() const;
    int32 GetLaunchedCount() const;
    int32 GetDockedCount() const;
    // A defender is pilotable once its launch route reaches the approach point (RouteLeg 2).
    bool IsDefenderPilotable(const ABTBVehicle* Ship) const;
    bool HasPilotableDefender() const;
    int32 GetAttackerCount() const { return Attackers.Num(); }
    int32 GetAliveAttackerCount() const;
    // Inter-wave salvage sweep: counts for the HUD and the formal-entry acceptance test.
    bool IsSweepActive() const { return Sweep.IsActive(); }
    bool IsSweepComplete() const { return Sweep.IsComplete(); }
    int32 GetSweepRetiredGroups() const { return Sweep.GetRetiredGroups(); }
    int32 GetSweepRetiredModules() const { return Sweep.GetRetiredModules(); }
    int32 GetSweepPendingGroups() const { return Sweep.GetPendingGroups(); }
    float GetSweepProgress() const { return Sweep.GetProgress(); }
    void CycleSpectatorTarget(APlayerController& Controller);
    void ToggleFreeSpectator(APlayerController& Controller);
    void MoveFreeSpectator(const FVector& LocalMove, const FVector2D& LookDelta, float DeltaSeconds);
    bool IsFreeSpectator() const { return FreeSpectatorCamera.IsValid(); }
    const ABTBVehicle* GetSpectatorShip() const { return SpectatorShip.Get(); }
    FString GetSpectatorShipName() const;
    void GatherNameplateTargets(TArray<FBTBNameplateTarget>& OutTargets) const;
    void GatherStructureNameplateTargets(TArray<FBTBStructureNameplateTarget>& OutTargets) const;
    bool TryGetServiceWaypoint(const ABTBVehicle& Ship, FVector& OutLocation) const;
    TConstArrayView<FBTBCombatNotice> GetCombatNotices() const { return CombatNotices; }
    int32 GetPlayerKillCount() const { return PlayerKillNotices.GetCount(); }
    const FBTBPlayerKillNotices& GetPlayerKillNotices() const { return PlayerKillNotices; }
    const TCHAR* GetSpectatorControlLabel() const;
    ABTBVehicle* GetPilotedShip() const;
    void RegisterHullClick(APlayerController& Controller, ABTBVehicle* Ship, double RealTimeSeconds);
    bool PreviewHangarDesign(int32 Slot, FString& OutStatus);
    bool ConfirmHangarPreview(FString& OutStatus);
    TOptional<int64> GetUndeployRefund(int32 Slot) const;
    bool UndeployDefender(int32 Slot, FString& OutStatus);
    void CancelHangarPreview();
    int32 GetPreviewHangar() const { return PreviewHangar; }
    bool HasSelectedHangarPreview() const;
    bool IsReplacementPreview() const;
    int32 GetAttackerOptionCount() const { return AttackerOptions.Num(); }
    const BTB::Siege::FPhaseClock& GetPhaseClock() const { return Clock; }
    int32 GetSpawnedAttackerTotal() const { return SpawnSerial; }
    float GetBaseHealth() const;
    float GetBaseMaxHealth() const;
    bool IsBaseAlive() const { return GetBaseHealth() > 0.0f; }
    int32 GetReturnSettlements() const { return ReturnSettlements; }
    double GetWaveClearAge() const;
    const FString& GetWeatherBanner() const { return WeatherView.GetBanner(); }
    const FString& GetStatus() const { return Status; }
    const TArray<FString>& GetMilestones() const { return Milestones; }
    double GetElapsedSeconds() const;

    // Salvage is opt-in so the existing siege smoke keeps its exact economy and timing.
    void SetSalvageEnabled(bool bEnabled) { bEnableSalvage = bEnabled; }
    bool IsSalvageEnabled() const { return bEnableSalvage; }
    // Debug/fixture switch for ship-vs-ship turret fire. The base pressure shot is unaffected.
    void SetShipCombatEnabled(bool bEnabled) { bShipCombatEnabled = bEnabled; }
    void SetDefenderShipAIEnabled(bool bEnabled) { bDefenderShipAIEnabled = bEnabled; }
    bool IsDefenderShipAIEnabled() const { return bDefenderShipAIEnabled; }
    bool IsShipCombatEnabled() const { return bShipCombatEnabled; }
    // Fixture-only last-resort dock assist for the short siege smoke's scripted wave clear.
    void SetRecoveryDockAssistEnabled(bool bEnabled) { bRecoveryDockAssist = bEnabled; }
    bool IsRecoveryDockAssistEnabled() const { return bRecoveryDockAssist; }
    // Smoke-only placement: seat every waiting defender on its launch station so the short economy /
    // CLEAR fixture does not depend on the heavy hull's powered-guidance launch time. Regular play
    // (and PIE launch tests) still fly the full hangar corridor.
    void ForceLaunchForSmoke();
    void SetReturnDesignPath(const FString& Path) { ReturnDesignPath.FilePath = Path; }
    const FString& GetReturnCargoFailure() const { return ReturnCargoFailure; }
    const FString& GetReturnCargoDetail() const { return ReturnCargoDetail; }
    bool WasReturnCargoSaved() const { return bReturnCargoSaved; }
    // Writes the live player holds into ReturnDesignPath. A missing/damaged/locked file fails without
    // destroying the session. Returns false when no path is configured or the write failed.
    bool SaveReturnCargoNow(bool bSurvived);

    int32 GetSalvageHoldCount() const;
    int32 GetSalvageBotCount() const;
    int32 GetSalvageDropCount() const;
    TConstArrayView<TObjectPtr<ABTBLootDrop>> GetLootDrops() const;
    int32 GetSalvageStoredSpecialCount() const;
    int32 GetSalvageStoredCoinCount() const;
    int32 GetSalvageDeliveries() const;
    FVector GetSalvageDefenderLocation() const;
    // True when every drone has no mission and is docked. The return waits for salvage so a wave cannot settle
    // before collected cargo is written back.
    bool AreSalvageBotsIdle() const;
    // Test/smoke helper: moves the current attackers into salvage range without changing their damage path.
    void TeleportAttackersForSalvageTest(const FVector& Center, float RadiusCm, float HeightCm);
    // Test/smoke helper: moves every live defender without changing its guidance or damage state.
    void TeleportDefendersForTest(const FVector& Location);
#if WITH_DEV_AUTOMATION_TESTS
    // Recovery route fixture readouts: berth, approach, entrance direction and route state per bay.
    FVector GetBayDockForTest(int32 Slot) const;
    FVector GetBayApproachForTest(int32 Slot) const;
    FVector GetBayOutwardForTest(int32 Slot) const;
    bool IsBayRoofEntranceForTest(int32 Slot) const;
    int32 GetBayRouteLegForTest(int32 Slot) const;
    double GetBayCruiseZForTest(int32 Slot) const;
    double GetBayHangarRoofZForTest(int32 Slot) const;
    int32 GetBayRecoveryPlanCountForTest(int32 Slot) const;
    TArray<FVector> GetBayRouteForTest(int32 Slot) const;
    ABTBVehicle* GetBayDefenderForTest(int32 Slot) const;
    bool TeleportDefenderForTest(int32 Slot, const FVector& Location);
#endif
    // Test/smoke helper: places one authored packet through the normal drop/claim/deliver path.
    void SpawnSalvageDropForTest(const FVector& Position, bool bSpecialPart);

    // Authored tuning; the smoke shortens the delays before InitializeStage.
    UPROPERTY(EditAnywhere, Category = "Siege")
    FFilePath DefenderDesignFile;

    // Set on arenas prepared for a data driven base. Legacy arena previews can leave it blank.
    UPROPERTY(EditAnywhere, Category = "Siege|Base")
    FFilePath BaseDesignFile;

    UPROPERTY(EditAnywhere, Category = "Siege|Base")
    TSubclassOf<ABTBRepairBot> BaseRepairBotClass;

    UPROPERTY(EditAnywhere, Category = "Siege|Economy", meta = (ClampMin = "0"))
    int32 StartingCoins = 6000;

    UPROPERTY(EditAnywhere, Category = "Siege|Economy", meta = (ClampMin = "0"))
    float BaseRepairCoinsPerHealth = 0.03f;

    UPROPERTY(EditAnywhere, Category = "Siege|Island")
    int32 IslandSeed = 160611;

    UPROPERTY(EditAnywhere, Category = "Siege|Island", meta = (ClampMin = "9600"))
    float IslandMinimumWidthCm = 19200.0f;

    UPROPERTY(EditAnywhere, Category = "Siege|Island", meta = (ClampMin = "1600"))
    float IslandEdgeMarginCm = 3200.0f;

    UPROPERTY(EditAnywhere, Category = "Siege|Island", meta = (ClampMin = "100"))
    float IslandCellSizeCm = 200.0f;

    UPROPERTY(EditAnywhere, Category = "Siege|Island", meta = (ClampMin = "800"))
    float IslandDepthCm = 4000.0f;

    // Sources ends the battle when the base core drops this far below the island surface.
    UPROPERTY(EditAnywhere, Category = "Siege|Island", meta = (ClampMin = "1000"))
    float IslandVoidDistanceCm = 8000.0f;

    // Shared fragment display period before the inter-wave sweep may recycle a wreck. Tests shorten it.
    UPROPERTY(EditAnywhere, Category = "Siege|Salvage", meta = (ClampMin = "0"))
    float SweepMinimumFragmentLifetimeSeconds = 10.0f;

    // Enemy debris is held at least this long so a late refit still gets its scan.
    UPROPERTY(EditAnywhere, Category = "Siege|Salvage", meta = (ClampMin = "0"))
    float SweepWreckHoldSeconds = 120.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    int32 DeploymentCoinsPerBlock = 5;

    // Only smoke tests shorten the authored wave timing.
    void SetWaveTimingForTest(float Delay, float Interval)
    {
        WaveSpawnDelayOverride = Delay;
        SpawnIntervalOverride = Interval;
    }

    UPROPERTY(EditAnywhere, Category = "Siege")
    float ServiceSpeedCmPerSec = 2200.0f;

    UPROPERTY(EditAnywhere, Category = "Siege|Recovery", meta = (ClampMin = "1"))
    float RecoveryTimeoutSeconds = 120.0f;

    UPROPERTY(EditAnywhere, Category = "Siege|Recovery", meta = (ClampMin = "0.1"))
    float RecoveryDisabledGraceSeconds = 5.0f;

    UPROPERTY(EditAnywhere, Category = "Siege|Recovery", meta = (ClampMin = "1"))
    float RecoveryMaxSpeedCmPerSec = 1200.0f;

    UPROPERTY(EditAnywhere, Category = "Siege|Recovery", meta = (ClampMin = "1"))
    float RecoveryMaxAccelerationCmPerSecSquared = 1200.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    bool bAutoAdvanceWaves = true;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float AutoAdvanceSeconds = 2.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float BaseMaxHealth = 50000.0f;

    UPROPERTY(EditAnywhere, Category = "Siege|Weather", meta = (ClampMin = "0", ClampMax = "1"))
    float WaveWeatherChance = 0.4f;

#if WITH_DEV_AUTOMATION_TESTS
    void ConfigureWeatherForTest(BTB::Weather::EWeatherEvent Event, float WarningSeconds, float DurationSeconds);
#endif

    UPROPERTY(EditAnywhere, Category = "Siege")
    float BaseWeaponDamage = 600.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float BaseWeaponIntervalSeconds = 2.0f;

    // Temporary tuning knob: >1 makes attackers press the core less often. Turret combat stays.
    UPROPERTY(EditAnywhere, Category = "Siege", meta = (ClampMin = "1"))
    float AttackerBaseAttackIntervalScale = 2.5f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float AttackerFireRangeCm = 9000.0f;
    // Attackers hold this world altitude. It clears the whole base skyline so their 70 m standoff ring
    // cannot hover in front of the front hangar doors or collide with launch/return columns; larger
    // V4 bases would otherwise place the ring inside their footprint at the old 14 m spawn height.
    float AttackerCruiseHeightCm = 1400.0f;

    // Salvage is opt-in so the existing siege smoke keeps its exact economy and timing.
    UPROPERTY(EditAnywhere, Category = "Siege")
    bool bShipCombatEnabled = true;
    bool bDefenderShipAIEnabled = true;

    UPROPERTY(EditAnywhere, Category = "Siege")
    bool bRecoveryDockAssist = false;

    UPROPERTY(EditAnywhere, Category = "Salvage")
    bool bEnableSalvage = false;

    // Optional named design that receives surviving cargo. Empty keeps cargo in memory only.
    UPROPERTY(EditAnywhere, Category = "Salvage")
    FFilePath ReturnDesignPath;

    UPROPERTY(EditAnywhere, Category = "Salvage")
    float SalvageAttractRangeCm = 10000.0f;

    UPROPERTY(EditAnywhere, Category = "Salvage")
    int32 SalvageMaximumDrops = 256;

    UPROPERTY(EditAnywhere, Category = "Salvage")
    float SalvageReturnGraceSeconds = 3.0f;

    // Negative keeps the source 8% chance. The smoke sets zero so only its authored packets are in play.
    UPROPERTY(EditAnywhere, Category = "Salvage")
    float SalvageSpecialPartChanceOverride = -1.0f;

private:
    struct FHangarBay
    {
        BTB::Siege::FHangarPlacement Placement;
        TWeakObjectPtr<ABTBSiegeHangar> Hangar;
        TWeakObjectPtr<ABTBVehicle> Defender;
        int32 DesignIndex = 0;
        int32 DeployedDesignIndex = 0;
        int64 PurchasePrice = 0;
        FTransform Dock = FTransform::Identity;
        FVector Approach = FVector::ZeroVector;
        // Planned 3D return waypoints from the current position to Approach (RouteLeg 4 follows them).
        TArray<FVector> RecoveryRoute;
        FVector RecoveryProgressAnchor = FVector::ZeroVector;
        double RecoveryProgressSeconds = 0.0;
        double RecoveryReplanAt = 0.0;
        double RecoveryCruiseZ = 0.0;
        int32 RecoveryWaypoint = 0;
        int32 RecoveryCruiseLayer = 0;
        int32 RecoveryPlanCount = 0;
        int32 RouteLeg = 0;
        double RecoveryElapsedSeconds = 0.0;
        double RecoveryDisabledSeconds = 0.0;
        bool bLaunchedThisWave = false;
        TArray<double> NextTurretSearchAt;
        TWeakObjectPtr<ABTBVehicle> PursuitTarget;
        TArray<TWeakObjectPtr<ABTBVehicle>> TurretTargets;
        TArray<BTB::Combat::FTurretTargetSelector> TurretSelectors;
    };

    struct FSiegeAttacker
    {
        FString Id;
        ABTBVehicle* Vehicle = nullptr;
        FString Killer;
        bool bPlayerCredit = false;
        double NextShotAt = 0.0;
        TArray<double> NextTurretSearchAt;
        TArray<TWeakObjectPtr<ABTBVehicle>> TurretTargets;
        TArray<BTB::Combat::FTurretTargetSelector> TurretSelectors;
    };
    TArray<FBTBCombatNotice> CombatNotices;
    void PublishCombatNotice(const BTB::Siege::FAttackerResolution& Resolution);
    FBTBPlayerKillNotices PlayerKillNotices;

    struct FDefenderOption
    {
        FString Path;
        FString Name;
        FBox Bounds;
        TArray<BTB::Assembly::FPartBox> PartBoxes;

        FDefenderOption(FString InPath, FString InName, const BTB::Assembly::FShipBody& Body);
    };

    void LoadDefenderOptions(const BTB::Design::FDesignCatalog& Catalog);
    bool LoadAttackerOptions(const class UBTBSiegeWaveProfile& Profile,
        const BTB::Design::FDesignCatalog& Catalog, FString& OutError);
    bool ReadBaseLayout(const BTB::Design::FDesignCatalog& Catalog, FString& OutError);
    bool DeployBaseDesign(const BTB::Design::FDesignCatalog& Catalog, FString& OutError);
    FVector GetBaseFocus() const;
    void InitializeSalvage(ABTBVehicle* Defender);
    void SpawnWreckLoot(ABTBVehicle* Attacker);
    void UpdateDefenderAI(float DeltaSeconds);
    void UpdateDefenderShipAI();
    bool UpdateHangarRoutes(float DeltaSeconds, bool bReturningToBase);
    bool IsDefenderDocked(const FHangarBay& Bay) const;
    FString RepairFleetBetweenWaves();
    static FVector GetServiceWaypoint(const FHangarBay& Bay, bool bReturning);
    bool AdvanceHangarFlight(FHangarBay& Bay, float DeltaSeconds, bool bReturning);
    // Builds and stores a swept 3D return route from the ship's current position to Bay.Approach.
    bool PlanReturnRoute(FHangarBay& Bay, double Now, bool bReplan);
    // Legacy straight-line cruise kept as a last resort when no swept route can be proven.
    void BuildFallbackReturnRoute(FHangarBay& Bay, ABTBVehicle& Defender, double Now);
    void BuildRecoveryTraffic(const FHangarBay& Bay, TArray<FBox>& OutHullBoxes, TArray<FBox>& OutReserved) const;
    FVector GetBayEntranceOutward(const FHangarBay& Bay) const;
    static void ClearRecoveryRoute(FHangarBay& Bay);
    void TickRecoveryClock(float DeltaSeconds);
    void UpdateAttackerAI(float DeltaSeconds);
    void BuildSnapshots(TArray<BTB::Siege::FAttackerSnapshot>& Out) const;
    ABTBVehicle* SpawnShip(const FString& DesignPath, const FVector& Location, const FRotator& Rotation,
        FString& OutError);
    bool SpawnAttacker(const BTB::Siege::FAttackerSpawnRequest& Request);
    void DestroyAttackerAt(int32 Index);
    void FinalizeDestroyedShip(ABTBVehicle& Vehicle);
    void PlayShotFeedback(const FVector& Start, const FVector& End, ABTBVehicle* Shooter = nullptr,
        const FHitResult* Hit = nullptr);
    BTB::Combat::FTurretFire DefenderFire;
    struct FDefenderCombatMount
    {
        FHangarBay* Bay;
        int32 MountIndex;
        bool bSearch = false;
    };

    TArray<FDefenderCombatMount> DefenderCombatMounts;
    int32 NextDefenderSearchMount = 0;
    void ResolveDefeat(const TCHAR* Reason);
    void HoldViewIfFocusLost();
    void ReleasePilot(bool bKeepFocus);
    bool StartFreeCameraAtCurrentView(APlayerController& Controller);
    FTransform GetDeploymentTransform(int32 Slot) const;
    bool IsDeploymentClear(int32 Slot, const AActor* OutgoingShip, FString& OutError) const;
    bool CanReplaceDefender(const FHangarBay& Bay) const;
    void RemoveDockedDefender(FHangarBay& Bay);
    int64 GetDefenderTradeIn(const FHangarBay& Bay) const;
    void TickWeather(double Now);
    // Feeds enemy debris into the inter-wave sweep and retires whatever it reports.
    void TickInterwaveSweep(double Now);
    void ClearWeather();
    bool ApplySiegeImpact(const FHitResult& Hit, float Damage, const FVector& Impulse);
    void MarkMilestone(const FString& Text);
    double NowSeconds() const;

    TWeakObjectPtr<AActor> CoreActor;
    TWeakObjectPtr<ABTBVehicle> SpectatorShip;
    void ClearHangarPreviewModel();
    TWeakObjectPtr<ABTBDesignPreview> HangarPreview;
    TWeakObjectPtr<ACameraActor> HangarPreviewCamera;
    TWeakObjectPtr<AActor> PrePreviewView;
    int32 PreviewHangar = INDEX_NONE;
    TWeakObjectPtr<ABTBVehicle> PilotedShip;
    TWeakObjectPtr<AActor> SpectatorOverview;
    TWeakObjectPtr<class ACameraActor> FreeSpectatorCamera;
    TWeakObjectPtr<ABTBStructureActor> DeployedBase;
    TWeakObjectPtr<ABTBSiegeIsland> Island;
    int64 BaseReplacementValue = 0;
    int32 BaseReferenceModuleCount = 0;

    UPROPERTY(VisibleAnywhere, Category = "Siege")
    TObjectPtr<UBTBSalvageSession> Salvage;
    BTB::Salvage::FSalvageSettings SalvageSettings;
    FRandomStream SalvageRandom{14741};
    bool bSalvageInitialized = false;
    bool bReturnCargoSaved = false;
    FString ReturnCargoFailure;
    FString ReturnCargoDetail;

    BTB::Siege::FSiegeMatch Match;
    BTB::Siege::FWaveDirector Waves;
    BTB::Weather::FWeatherDirector Weather;
    BTB::Weather::FWeatherPresentation WeatherView;
#if WITH_DEV_AUTOMATION_TESTS
    BTB::Weather::EWeatherEvent ForcedNextWeather = BTB::Weather::EWeatherEvent::None;
#endif
    BTB::Siege::FPhaseClock Clock;
    TArray<BTB::Siege::FSiegeShipOption> AttackerOptions;
    TArray<FHangarBay> Bays;
    TArray<FDefenderOption> DefenderOptions;
    TArray<FSiegeAttacker> Attackers;
    struct FSweepWreck
    {
        TWeakObjectPtr<ABTBFragment> Fragment;
        double CapturedAt = 0.0;
    };
    BTB::Salvage::FInterwaveSweep Sweep;
    TMap<FString, FSweepWreck> SweepWrecks;
    int32 SweepWreckSerial = 0;
    int32 SweepStartedWave = 0;
    BTB::Assembly::FShipBody DefenderBody;
    FString DefenderDisplayName;
    FString BaseDisplayName = TEXT("Meridian Airworks");
    int32 DefenderHitCount = 0;
    int32 CockpitBurstCount = 0;
    int32 ReleasedWreckCount = 0;
    FString Status;
    TArray<FString> Milestones;
    float CoreHealth = 0.0f;
    int32 SpawnSerial = 0;
    int32 ReturnSettlements = 0;
    double StartedAt = 0.0;
    TOptional<float> WaveSpawnDelayOverride;
    TOptional<float> SpawnIntervalOverride;
    float ActiveWaveSpawnDelay = 0.0f;
    double AutoWaveAt = -1.0;
    bool bReturning = false;
    int32 RefitPriorityBay = INDEX_NONE;
    double ReturningStartedAt = -1.0;
    bool bInitialized = false;
    bool bInitializedOk = false;
};
