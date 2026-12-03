// Runs one Meridian-style siege match in a real world: gray-box base with four hangar bays, defender deployment
// through FHangarRules, wave spawning through FWaveDirector and a timed return settlement.
#pragma once

#include "CoreMinimal.h"
#include "Assembly/ShipAssembly.h"
#include "GameFramework/Actor.h"
#include "Siege/HangarRules.h"
#include "Siege/PhaseClock.h"
#include "Siege/SiegeMatch.h"
#include "Siege/WaveDirector.h"
#include "BTBSiegeStage.generated.h"

class ABTBVehicle;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class BUILTTOBREAK_API ABTBSiegeStage : public AActor
{
    GENERATED_BODY()

public:
    ABTBSiegeStage();
    virtual void Tick(float DeltaSeconds) override;

    // Loads the defender bounds, builds the gray-box base and resets the match. Repeated calls return the first result.
    bool InitializeStage(FString& OutError);

    // Attempts one defender deployment. INDEX_NONE picks the first usable bay; a failed attempt spends nothing.
    bool DeployDefender(int32 RequestedSlot, FString& OutError);
    bool BeginWave(FString& OutError);

    // Test/host entry: damages the base through the same path attackers use. Defeat is latched.
    void ApplyBaseDamage(float Amount);
    // Test entry: destroys every live attacker through the normal weapon-damage path. Returns the hit count.
    int32 DestroyAttackers();

    const BTB::Siege::FSiegeMatch& GetMatch() const { return Match; }
    const BTB::Siege::FWaveDirector& GetWaveDirector() const { return Waves; }
    int32 GetHangarCount() const { return Bays.Num(); }
    int32 GetUsableHangarCount() const;
    int32 GetDeployedCount() const;
    int32 GetAttackerCount() const { return Attackers.Num(); }
    int32 GetAliveAttackerCount() const;
    int32 GetSpawnedAttackerTotal() const { return SpawnSerial; }
    float GetBaseHealth() const { return CoreHealth; }
    float GetBaseMaxHealth() const { return BaseMaxHealth; }
    bool IsBaseAlive() const { return CoreHealth > 0.0f; }
    int32 GetReturnSettlements() const { return ReturnSettlements; }
    const FString& GetStatus() const { return Status; }
    const TArray<FString>& GetMilestones() const { return Milestones; }
    double GetElapsedSeconds() const;

    // Authored tuning; the smoke shortens the delays before InitializeStage.
    UPROPERTY(EditAnywhere, Category = "Siege")
    FFilePath DefenderDesignFile;

    UPROPERTY(EditAnywhere, Category = "Siege")
    FFilePath AttackerDesignFile;

    UPROPERTY(EditAnywhere, Category = "Siege")
    FFilePath CatalogFile;

    UPROPERTY(EditAnywhere, Category = "Siege")
    int32 DeploymentCoinsPerBlock = 5;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float WaveSpawnDelaySeconds = 5.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float SpawnIntervalSeconds = 3.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float ReturnSettleSeconds = 2.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    bool bAutoAdvanceWaves = true;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float AutoAdvanceSeconds = 2.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float BaseMaxHealth = 50000.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float BaseWeaponDamage = 600.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float BaseWeaponIntervalSeconds = 2.0f;

    UPROPERTY(EditAnywhere, Category = "Siege")
    float AttackerFireRangeCm = 9000.0f;

protected:
    virtual void BeginPlay() override;

private:
    struct FHangarBay
    {
        BTB::Siege::FHangarPlacement Placement;
        FTransform WorldTransform = FTransform::Identity;
        bool bOperational = true;
        ABTBVehicle* Defender = nullptr;
    };

    struct FSiegeAttacker
    {
        FString Id;
        ABTBVehicle* Vehicle = nullptr;
        double NextShotAt = 0.0;
    };

    void BuildBase();
    void UpdateDefenderAI(float DeltaSeconds);
    void UpdateAttackerAI(float DeltaSeconds);
    void BuildSnapshots(TArray<BTB::Siege::FAttackerSnapshot>& Out) const;
    ABTBVehicle* SpawnShip(const FString& DesignPath, const FVector& Location, const FRotator& Rotation,
        FString& OutError);
    bool SpawnAttacker(const BTB::Siege::FAttackerSpawnRequest& Request);
    void DestroyAttackerAt(int32 Index);
    void ResolveDefeat();
    void MarkMilestone(const FString& Text);
    double NowSeconds() const;
    int32 GetDefenderPrice() const;

    UPROPERTY(VisibleAnywhere, Category = "Siege")
    TObjectPtr<UStaticMeshComponent> CoreMesh;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> HangarMeshes;

    BTB::Siege::FSiegeMatch Match;
    BTB::Siege::FWaveDirector Waves;
    BTB::Siege::FPhaseClock Clock;
    TArray<BTB::Siege::FSiegeShipOption> AttackerOptions;
    TArray<FHangarBay> Bays;
    TArray<FSiegeAttacker> Attackers;
    BTB::Assembly::FShipBody DefenderBody;
    FBox DefenderBounds = FBox(ForceInit);
    FString Status;
    TArray<FString> Milestones;
    float CoreHealth = 0.0f;
    int32 SpawnSerial = 0;
    int32 ReturnSettlements = 0;
    double StartedAt = 0.0;
    double ReturnStartedAt = -1.0;
    double AutoWaveAt = -1.0;
    bool bReturning = false;
    bool bInitialized = false;
    bool bInitializedOk = false;
};
