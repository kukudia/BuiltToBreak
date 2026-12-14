// Owns collision, visuals and module health for streamed buildings and deployed bases.
#pragma once

#include "CoreMinimal.h"
#include "Assembly/ShipAssembly.h"
#include "GameFramework/Actor.h"
#include "Power/PowerNetwork.h"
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

UCLASS()
class BUILTTOBREAK_API ABTBStructureActor : public AActor
{
    GENERATED_BODY()

public:
    ABTBStructureActor();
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
    bool IsModuleRepairable(int32 Index) const;
    FTransform GetModuleWorldTransform(int32 Index) const;
    bool GetLiveModuleCondition(int32 Index, bool bCheckConnections, FVector& OutPosition,
        bool& bDamaged, bool& bDisconnected) const;
    void GatherRepairPowerShortfalls(TMap<int32, bool>& OutWorkingByPart) const;
    void RepairLiveModule(int32 Index, float Amount);
    bool ConfigureRepairBays(const BTB::Design::FDesignDocument& Modules,
        const BTB::Design::FDesignCatalog& Catalog, TSubclassOf<ABTBRepairBot> BotClass, FString& OutError);
    void SetRepairActive(bool bActive);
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
    void InvalidateSupport() { bSupportDirty = true; }
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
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

    // Components remain registered with the actor as stable identities for damage and future repairs.
    TMap<UStaticMeshComponent*, FModuleHealth> ModuleHealth;
    TArray<UStaticMeshComponent*> OrderedModules;
    // Collision components retain grid transforms even when the art has a different pivot.
    UPROPERTY(Transient)
    TMap<int32, TObjectPtr<UStaticMesh>> AuthoredMeshes;
    FTransform VisualPose(int32 Index) const;
    TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> VisualBatches;
    TArray<TArray<FVector>> GroundAnchors;
    TBitArray<> InitiallySupported;
    TArray<BTB::Design::FBlockContact> SupportContacts;
    TArray<TArray<int32>> ModuleContacts;
    TBitArray<> BrokenContacts;
    BTB::Assembly::FShipBody ModuleBody;
    TArray<TWeakObjectPtr<AActor>> Debris;
    struct FRepairBay
    {
        BTB::Power::FPowerNode Load;
        TWeakObjectPtr<ABTBRepairBot> Bot;
    };
    TArray<FRepairBay> RepairBays;
    TArray<BTB::Power::FPowerNode> RepairGenerators;
    TArray<BTB::Power::FPowerNode> GridNodes;
    BTB::Power::FPowerNetwork Grid;
    TArray<int32> Emplacements;
    TArray<int32> Collectors;
    TMap<int32, FString> Storage;
    double NextService = 0;
    bool bRelayGrid = false;
    void RefreshGrid();
    float SupplyFor(int32 PartIndex) const;
    UPROPERTY(Transient)
    TSubclassOf<ABTBRepairBot> RepairBotClass;
    bool bRepairActive = false;
    void SpawnMissingRepairBots();
    float GetRepairSupplyFraction() const;
    bool bSupportDirty = false;
    bool SpawnDebris(TConstArrayView<int32> ModuleIndices);
    void SetModulePresent(UStaticMeshComponent& Module, int32 Index, bool bPresent);
    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> Core;
};
