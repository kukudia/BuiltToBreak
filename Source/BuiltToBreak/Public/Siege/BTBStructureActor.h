// Owns collision, visuals and module health for streamed buildings and deployed bases.
#pragma once

#include "CoreMinimal.h"
#include "Assembly/ShipAssembly.h"
#include "Assembly/ChunkConnectivity.h"
#include "GameFramework/Actor.h"
#include "Power/PowerNetwork.h"
#include "Sim/TurretFire.h"
#include "VFX/BlockWear.h"
#include "BTBStructureActor.generated.h"

class UStaticMesh;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class ABTBSiegeIsland;
class ABTBRepairBot;
class ABTBVehicle;
class UBTBSalvageSession;
class AActor;
DECLARE_MULTICAST_DELEGATE_TwoParams(FBTBStructureModuleDestroyed, int32, const FVector&);

// One fixed-emplacement volley, kept for HUD diagnostics and automation.
struct FBTBEmplacementShot
{
    FVector Muzzle = FVector::ZeroVector;
    FVector ImpactPoint = FVector::ZeroVector;
    FLinearColor Color = FLinearColor::White;
    float Damage = 0.0f;
    TWeakObjectPtr<AActor> Target;
};

UCLASS()
class BUILTTOBREAK_API ABTBStructureActor : public AActor
{
    GENERATED_BODY()

public:
    ABTBStructureActor();
    using AActor::FindComponentByClass;
    virtual UActorComponent* FindComponentByClass(TSubclassOf<UActorComponent> ComponentClass) const override;
    virtual void UnregisterAllComponents(bool bForReregister = false) override;
    // Design consumers provide catalog identity; AddModule alone is for procedural geometry.
    void AddDesignModule(const BTB::Design::FDesignPart& Part, const BTB::Design::FDesignPartDefinition& Definition,
        float MaxHealth, bool bCore, UStaticMesh& CollisionMesh, UMaterialInterface* FallbackMaterial);
    void AddModule(const FTransform& LocalPose, float MaxHealth, bool bCore, UStaticMesh& Mesh,
        UMaterialInterface* Material, const FString& MaterialId = FString());
    bool ApplyModuleDamage(UPrimitiveComponent& Component, float Damage);
    void ApplyModuleBlast(const FVector& Center, double Radius, double Damage,
        const FDesignExplosionDefinition* Explosion = nullptr);
    FBTBStructureModuleDestroyed OnModuleDestroyed;
    void CaptureModuleHealth(TArray<float>& OutHealth) const;
    void RestoreModuleHealth(TConstArrayView<float> Health);
    void CaptureBrokenContacts(TArray<int32>& OutContacts) const;
    void RestoreBrokenContacts(TConstArrayView<int32> Contacts);
    void BuildModuleVisualBatches();
    FString DrawStructureDebug(const FVector& Focus);
    void BeginBaseCollision() { bCollectingBase = true; }
    void BuildBaseCollision(UStaticMesh& Cube);
    UStaticMeshComponent* ResolveModuleHit(const FHitResult& Hit) const;
    FBox GetLiveBounds() const;
    UStaticMeshComponent* GetCoreComponent() const { return Core; }
    float GetCoreHealth() const;
    float GetCoreMaxHealth() const;
    int32 GetModuleCount() const { return ModuleHealth.Num(); }
    // Visible batches group modules by mesh/material; per-module components stay collision-only.
    int32 GetVisualBatchCount() const { return VisualBatches.Num(); }
    int32 GetVisualInstanceCount() const;
    bool IsModuleAlive(int32 Index) const;
    UStaticMeshComponent* GetModuleComponent(int32 Index) const;
    int32 GetDetachedGroupCount() const { return DetachedGroupCount; }
    UPROPERTY(EditAnywhere, Category="Structure|Impact", meta=(ClampMin="0", Units="cm/s"))
    float SafeCollisionSpeed = 200.0f;
    UPROPERTY(EditAnywhere, Category="Structure|Impact", meta=(ClampMin="0"))
    float CollisionDamagePerJoule = 0.1f;
    // Shared laser weapon profile for powered Turret emplacements. Defaults keep vehicle laser damage
    // with the fixed-defense 65 m range and 0.5 s volley cadence (see BTBStructureEmplacements.h).
    UPROPERTY(EditAnywhere, Category="Structure|Defense")
    FBTBTurretWeapon EmplacementWeapon;
    bool IsModuleRepairable(int32 Index) const;
    FTransform GetModuleWorldTransform(int32 Index) const;
    bool GetLiveModuleCondition(int32 Index, bool bCheckConnections, FVector& OutPosition,
        bool& bDamaged, bool& bDisconnected) const;
    void GatherRepairPowerShortfalls(TMap<int32, bool>& OutWorkingByPart) const;
    void RepairLiveModule(int32 Index, float Amount);
    bool ConfigureRepairBays(const BTB::Design::FDesignDocument& Modules,
        const BTB::Design::FDesignCatalog& Catalog, TSubclassOf<ABTBRepairBot> BotClass, FString& OutError);
    void SetRepairActive(bool bActive);
    // Fixed emplacements present the shared vehicle laser. Exploration buildings stay hostile
    // (orange-red) by default; the deployed player base marks its own emplacements friendly (cyan).
    void SetEmplacementFriendly(bool bFriendly);
    bool IsEmplacementFriendly() const { return bEmplacementFriendly; }
    FLinearColor GetEmplacementLaserColor() const;
    int32 GetEmplacementCount() const { return Emplacements.Num(); }
    FVector GetEmplacementMuzzle(int32 EmplacementIndex) const;
    int32 GetEmplacementVolleyCount() const { return EmplacementVolleyCount; }
    const FBTBEmplacementShot& GetLastEmplacementShot() const { return LastEmplacementShot; }
    // Repair bots search damaged modules. Only currently repairable modules are visited, and
    // Home/SearchFrom match ABTBRepairBot::FindTarget semantics (inside Radius of Home, nearest to
    // SearchFrom). Ties prefer the lower module index.
    int32 FindRepairTarget(const FVector& Home, const FVector& SearchFrom, double SearchRadiusCm) const;
    int32 GetRepairableModuleCount() const { return RepairableModules.Num(); }
    void ServiceModules(double Now, TConstArrayView<ABTBVehicle*> Hostiles, UBTBSalvageSession& Salvage);
    bool RequestRepairPower(int32 BayIndex, bool bRequested);
    bool IsRepairPowerRequested(int32 BayIndex) const;
    int64 GetRepairQuote(float CoinsPerHealth, int64 ReplacementValue, int32 ReferenceModuleCount) const;
    bool HasSpaceToRepair() const;
    void RestoreModules();
    bool ConfigureSupport(const BTB::Design::FDesignDocument& Modules, const BTB::Design::FDesignCatalog& Catalog,
        const ABTBSiegeIsland& Ground, FString& OutError);
    bool ConfigureSupport(const BTB::Design::FDesignDocument& Modules, const BTB::Design::FDesignCatalog& Catalog,
        TFunctionRef<bool(const FVector&)> IsFoundationPoint, FString& OutError);
    void RefreshSupport(const ABTBSiegeIsland& Ground);
    void RefreshSupport(TFunctionRef<bool(const FVector&)> SupportsAnchor);
    void GroundRemoved(TConstArrayView<FIntVector> Cells);
    void InvalidateSupport() { bSupportDirty = true; bCheckAllRoots = true; }
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

    int32 GetWornBlockCount() const { return BlockWear.Num(); }

private:
    FBTBBlockWear BlockWear;
    void RefreshModuleWear(int32 Index);
    UFUNCTION()
    void HandleModuleCollision(UPrimitiveComponent* HitComponent, AActor* OtherActor,
        UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);
    int32 DetachedGroupCount = 0;
    struct FModuleHealth
    {
        float Current = 0.0f;
        float Maximum = 0.0f;
        int32 Index = INDEX_NONE;
        FString MaterialId;
        UInstancedStaticMeshComponent* Batch = nullptr;
        int32 BatchSlot = INDEX_NONE;
    };

    // Module identity survives collision packing. Only a damaged group needs individual bodies.
    struct FCollisionGroup
    {
        TArray<int32> Members;
        class UBoxComponent* Box = nullptr;
        TArray<class UBoxComponent*> Spare;
        int32 Active = 1;
        bool bDamaged = false;
    };
    TArray<FCollisionGroup> CollisionGroups;
    bool bCollectingBase = false;
    TMap<const UPrimitiveComponent*, int32> GroupByBox;
    TArray<int32> GroupByModule;
    void FlushStructureChanges();
    TSet<int32> DirtyGroups;
    bool bBatchChanges = false;
    TMap<FIntVector, int32> BlastIndex;
    FVector BlastPadding = FVector::ZeroVector;
    TArray<int32> LastBlastCells;
    TArray<int32> LastDetached;
    int32 LastVisited = 0;
    double LastSupportMs = 0;
    int32 LastCandidates = 0;
    int32 LastRebuilt = 0;
    FVector LastBlast = FVector::ZeroVector;
    double LastRadius = 0;
    mutable TOptional<FBox> LiveBounds;
    TMap<UStaticMeshComponent*, FModuleHealth> ModuleHealth;
    TArray<UStaticMeshComponent*> OrderedModules;
    bool bOnlySceneComponents = false;
    // Collision components retain grid transforms even when the art has a different pivot.
    UPROPERTY(Transient)
    TMap<int32, TObjectPtr<UStaticMesh>> AuthoredMeshes;
    FTransform VisualPose(int32 Index) const;
    struct FVisualRun
    {
        TArray<int32> Members;
        TArray<int32> Slots;
    };
    TArray<FVisualRun> VisualRuns;
    TMap<int32, int32> VisualRunByModule;
    TSet<int32> DirtyVisualRuns;
    void FlushVisualRuns();
    TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> VisualBatches;
    BTB::Assembly::FChunkConnectivity Connectivity;
    TMap<FIntVector, TArray<int32>> AnchorCells;
    TArray<TArray<FVector>> GroundAnchors;
    TBitArray<> InitiallySupported;
    TArray<BTB::Design::FBlockContact> SupportContacts;
    TArray<TArray<int32>> ModuleContacts;
    TBitArray<> BrokenContacts;
    BTB::Assembly::FShipBody ModuleBody;
    TArray<TWeakObjectPtr<AActor>> Debris;
    TArray<TArray<int32>> PendingDebris;
    FTimerHandle DebrisTimer;
    void DrainDebris();
    void CancelPendingDebris();
    struct FRepairBay
    {
        BTB::Power::FPowerNode Load;
        // Index into GridNodes, so repair power requests update their node without scanning the grid.
        int32 NodeIndex = INDEX_NONE;
        TWeakObjectPtr<ABTBRepairBot> Bot;
    };
    TArray<FRepairBay> RepairBays;
    TArray<BTB::Power::FPowerNode> RepairGenerators;
    TArray<BTB::Power::FPowerNode> GridNodes;
    BTB::Power::FPowerNetwork Grid;
    struct FEmplacement
    {
        int32 PartIndex = INDEX_NONE;
        // Stable slot identity for the shared laser pool; see BTB::Defense::AllocateStructureKeyBase.
        int32 LaserSlotKey = 0;
        double NextFire = 0.0;
    };
    TArray<FEmplacement> Emplacements;
    TArray<int32> Collectors;
    TMap<int32, FString> Storage;
    double NextService = 0;
    uint64 LastGridRebuildFrame = MAX_uint64;
    // Cached damaged-module set for repair bots: PartIndex list with O(1) swap removal via positions.
    mutable TArray<int32> RepairableModules;
    mutable TArray<int32> RepairablePositions;
    void UpdateRepairableModule(int32 PartIndex) const;
    void RebuildRepairableModules() const;
    bool bRelayGrid = false;
    bool bEmplacementFriendly = false;
    int32 EmplacementKeyBase = 0;
    int32 EmplacementVolleyCount = 0;
    FBTBEmplacementShot LastEmplacementShot;
    void RefreshGrid();
    float SupplyFor(int32 PartIndex) const;
    void InitializeEmplacementSchedule(double Now);
    void ServiceEmplacements(double Now, TConstArrayView<ABTBVehicle*> Hostiles);
    UPROPERTY(Transient)
    TSubclassOf<ABTBRepairBot> RepairBotClass;
    bool bRepairActive = false;
    void SpawnMissingRepairBots();
    float GetRepairSupplyFraction() const;
    bool bSupportDirty = false;
    bool bCheckAllRoots = false;
    TSet<int32> ChangedRoots;
    void MarkBrokenModule(int32 Index);
    struct FBlastBucket
    {
        FBox Bounds = FBox(ForceInit);
        TArray<int32> Indices;
    };
    TArray<FBlastBucket> BlastBuckets;
    bool SpawnDebris(TConstArrayView<int32> ModuleIndices);
    void SetModulePresent(UStaticMeshComponent& Module, int32 Index, bool bPresent);
    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> Core;
};
