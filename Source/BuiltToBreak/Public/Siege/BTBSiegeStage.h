// Coordinates a siege match using the level’s authored core and hangars.
#pragma once

#include "CoreMinimal.h"
#include "Assembly/ShipAssembly.h"
#include "Bots/CollectionMission.h"
#include "GameFramework/Actor.h"
#include "Salvage/Cargo.h"
#include "Salvage/WreckSalvage.h"
#include "Siege/HangarRules.h"
#include "Siege/PhaseClock.h"
#include "Siege/SiegeMatch.h"
#include "Siege/WaveDirector.h"
#include "Weather/WeatherDirector.h"
#include "Weather/WeatherPresentation.h"
#include "BTBSiegeStage.generated.h"

class ABTBCollectionBot;
class ABTBLootDrop;
class ABTBVehicle;
class ABTBSiegeHangar;
class ABTBStructureActor;
class ULineBatchComponent;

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
    bool BeginWave(FString& OutError);
    int64 GetBaseRepairQuote() const;
    bool RepairBase(FString& OutStatus);

    // Test/host entry: damages the base through the same path attackers use. Defeat is latched.
    void ApplyBaseDamage(float Amount);
    // Test entry: destroys every live attacker through the normal weapon-damage path. Returns the hit count.
    int32 DestroyAttackers();

    const BTB::Siege::FSiegeMatch& GetMatch() const { return Match; }
    const BTB::Siege::FWaveDirector& GetWaveDirector() const { return Waves; }
    int32 GetHangarCount() const { return Bays.Num(); }
    FString GetHangarLabel(int32 Slot) const;
    FString GetHangarStatus(int32 Slot) const;
    const FString& GetDefenderDisplayName() const { return DefenderDisplayName; }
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
    int32 GetAttackerCount() const { return Attackers.Num(); }
    int32 GetAliveAttackerCount() const;
    int32 GetSpawnedAttackerTotal() const { return SpawnSerial; }
    float GetBaseHealth() const;
    float GetBaseMaxHealth() const;
    bool IsBaseAlive() const { return GetBaseHealth() > 0.0f; }
    int32 GetReturnSettlements() const { return ReturnSettlements; }
    const FString& GetWeatherBanner() const { return WeatherView.GetBanner(); }
    const FString& GetStatus() const { return Status; }
    const TArray<FString>& GetMilestones() const { return Milestones; }
    double GetElapsedSeconds() const;

    // Salvage is opt-in so the existing siege smoke keeps its exact economy and timing.
    void SetSalvageEnabled(bool bEnabled) { bEnableSalvage = bEnabled; }
    bool IsSalvageEnabled() const { return bEnableSalvage; }
    void SetReturnDesignPath(const FString& Path) { ReturnDesignPath.FilePath = Path; }
    const FString& GetReturnCargoFailure() const { return ReturnCargoFailure; }
    const FString& GetReturnCargoDetail() const { return ReturnCargoDetail; }
    bool WasReturnCargoSaved() const { return bReturnCargoSaved; }
    // Writes the live player holds into ReturnDesignPath. A missing/damaged/locked file fails without
    // destroying the session. Returns false when no path is configured or the write failed.
    bool SaveReturnCargoNow(bool bSurvived);

    int32 GetSalvageHoldCount() const { return SalvageHolds.Num(); }
    int32 GetSalvageBotCount() const { return CollectionBots.Num(); }
    int32 GetSalvageDropCount() const;
    TConstArrayView<TObjectPtr<ABTBLootDrop>> GetLootDrops() const { return LootDrops; }
    int32 GetSalvageStoredSpecialCount() const;
    int32 GetSalvageStoredCoinCount() const;
    int32 GetSalvageDeliveries() const;
    const FString& GetSalvageOwnerId() const;
    bool IsSalvageOwnerOperational() const;
    bool IsBotPowered() const;
    FVector GetSalvageDefenderLocation() const;
    // True when every drone has no mission and is docked. The return waits for salvage so a wave cannot settle
    // before collected cargo is written back.
    bool AreSalvageBotsIdle() const;
    void BuildBotMissionViews(const FString& BotId, TArray<BTB::Bots::FBotLootView>& OutLoot,
        TArray<BTB::Bots::FBotHoldView>& OutHolds) const;
    bool TryClaimLoot(const FString& DropId, const FString& HoldId, const FString& BotId);
    void ReleaseBotClaims(const FString& BotId);
    void CarryLoot(const FString& DropId, AActor* Carrier);
    int32 DeliverBotCargo(const FString& DropId, const FString& HoldId);
    // Test/smoke helper: moves the current attackers into salvage range without changing their damage path.
    void TeleportAttackersForSalvageTest(const FVector& Center, float RadiusCm, float HeightCm);
    // Test/smoke helper: places one authored packet through the normal drop/claim/deliver path.
    void SpawnSalvageDropForTest(const FVector& Position, bool bSpecialPart);

    // Authored tuning; the smoke shortens the delays before InitializeStage.
    UPROPERTY(EditAnywhere, Category = "Siege")
    FFilePath DefenderDesignFile;

    UPROPERTY(EditAnywhere, Category = "Siege")
    FFilePath AttackerDesignFile;

    UPROPERTY(EditAnywhere, Category = "Siege")
    FFilePath CatalogFile;

    // Set on arenas prepared for a data driven base. Legacy arena previews can leave it blank.
    UPROPERTY(EditAnywhere, Category = "Siege|Base")
    FFilePath BaseDesignFile;

    UPROPERTY(EditAnywhere, Category = "Siege|Economy", meta = (ClampMin = "0"))
    int32 StartingCoins = 6000;

    UPROPERTY(EditAnywhere, Category = "Siege|Economy", meta = (ClampMin = "0"))
    float BaseRepairCoinsPerHealth = 0.03f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    int32 DeploymentCoinsPerBlock = 5;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float WaveSpawnDelaySeconds = 5.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float SpawnIntervalSeconds = 3.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float ServiceSpeedCmPerSec = 2200.0f;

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

    UPROPERTY(EditAnywhere, Category = "Siege")
    float AttackerFireRangeCm = 9000.0f;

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
        FTransform Dock = FTransform::Identity;
        FVector Approach = FVector::ZeroVector;
        int32 RouteLeg = 0;
        bool bLaunchedThisWave = false;
        double NextShotAt = 0.0;
    };

    struct FSiegeAttacker
    {
        FString Id;
        ABTBVehicle* Vehicle = nullptr;
        double NextShotAt = 0.0;
    };

    bool ReadBaseLayout(FString& OutError);
    bool DeployBaseDesign(const BTB::Design::FDesignCatalog& Catalog, FString& OutError);
    FVector GetBaseFocus() const;
    void InitializeSalvage(ABTBVehicle* Defender);
    void TickSalvage(float DeltaSeconds);
    void SpawnWreckLoot(ABTBVehicle* Attacker);
    void ApplySalvagePower();
    ABTBVehicle* FindSalvageDefender() const;
    ABTBLootDrop* FindLootDrop(const FString& DropId) const;
    void UpdateDefenderAI(float DeltaSeconds);
    bool UpdateHangarRoutes(float DeltaSeconds, bool bReturningToBase);
    void UpdateAttackerAI(float DeltaSeconds);
    void BuildSnapshots(TArray<BTB::Siege::FAttackerSnapshot>& Out) const;
    ABTBVehicle* SpawnShip(const FString& DesignPath, const FVector& Location, const FRotator& Rotation,
        FString& OutError);
    bool SpawnAttacker(const BTB::Siege::FAttackerSpawnRequest& Request);
    void DestroyAttackerAt(int32 Index);
    void FinalizeDestroyedShip(ABTBVehicle& Vehicle);
    void PlayShotFeedback(const FVector& Start, const FVector& End, bool bDefender, bool bPartDestroyed);
    void ResolveDefeat();
    void TickWeather(double Now);
    void ClearWeather();
    void MarkMilestone(const FString& Text);
    double NowSeconds() const;

    TWeakObjectPtr<AActor> CoreActor;
    TWeakObjectPtr<ABTBStructureActor> DeployedBase;
    int64 BaseReplacementValue = 0;
    int32 BaseReferenceModuleCount = 0;

    struct FSalvageHoldBinding
    {
        FString PartId;
        TUniquePtr<BTB::Salvage::FCargoHold> Hold;
        FVector LocalOffset = FVector::ZeroVector;
        int32 PartIndex = INDEX_NONE;
    };

    TArray<FSalvageHoldBinding> SalvageHolds;
    TArray<TObjectPtr<ABTBLootDrop>> LootDrops;
    TArray<TObjectPtr<ABTBCollectionBot>> CollectionBots;
    BTB::Salvage::FSalvageSettings SalvageSettings;
    BTB::Design::FDesignCatalog SalvageCatalog;
    FRandomStream SalvageRandom{14741};
    int32 SalvageDropSerial = 0;
    int32 SalvageDeliveries = 0;
    static int32 FindSalvagePowerNode(const ABTBVehicle& Vehicle, int32 PartIndex);
    int32 CountRetainedCargo(BTB::Salvage::ECargoKind Kind) const;
    int32 BotPartIndex = INDEX_NONE;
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
    TArray<FSiegeAttacker> Attackers;
    BTB::Assembly::FShipBody DefenderBody;
    FBox DefenderBounds = FBox(ForceInit);
    FString DefenderDisplayName;
    FString BaseDisplayName = TEXT("Meridian Airworks");
    UPROPERTY(Transient)
    TObjectPtr<ULineBatchComponent> CombatLines;
    int32 DefenderHitCount = 0;
    int32 CockpitBurstCount = 0;
    int32 ReleasedWreckCount = 0;
    FString Status;
    TArray<FString> Milestones;
    float CoreHealth = 0.0f;
    int32 SpawnSerial = 0;
    int32 ReturnSettlements = 0;
    double StartedAt = 0.0;
    double AutoWaveAt = -1.0;
    bool bReturning = false;
    double ReturningStartedAt = 0.0;
    bool bInitialized = false;
    bool bInitializedOk = false;
};
