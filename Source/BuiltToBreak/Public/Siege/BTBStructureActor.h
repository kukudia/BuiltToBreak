// Owns the collision, visuals and module health of a deployed siege structure.
#pragma once

#include "CoreMinimal.h"
#include "Assembly/ShipAssembly.h"
#include "GameFramework/Actor.h"
#include "BTBStructureActor.generated.h"

class UStaticMesh;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class ABTBSiegeIsland;
class AActor;
DECLARE_MULTICAST_DELEGATE_TwoParams(FBTBStructureModuleDestroyed, int32, const FVector&);

UCLASS()
class BUILTTOBREAK_API ABTBStructureActor : public AActor
{
    GENERATED_BODY()

public:
    ABTBStructureActor();
    void AddModule(const FTransform& LocalPose, float MaxHealth, bool bCore, UStaticMesh& Mesh,
        UMaterialInterface* Material);
    bool ApplyModuleDamage(UPrimitiveComponent& Component, float Damage);
    void ApplyModuleBlast(const FVector& Center, double Radius, double Damage);
    FBTBStructureModuleDestroyed OnModuleDestroyed;
    void CaptureModuleHealth(TArray<float>& OutHealth) const;
    void RestoreModuleHealth(TConstArrayView<float> Health);
    void BuildModuleVisualBatch(UStaticMesh& Mesh, UMaterialInterface* Material);
    UStaticMeshComponent* GetCoreComponent() const { return Core; }
    float GetCoreHealth() const;
    float GetCoreMaxHealth() const;
    int32 GetModuleCount() const { return ModuleHealth.Num(); }
    bool IsModuleAlive(int32 Index) const;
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
    struct FModuleHealth
    {
        float Current = 0.0f;
        float Maximum = 0.0f;
        int32 Index = INDEX_NONE;
    };

    // Components remain registered with the actor as stable identities for damage and future repairs.
    TMap<UStaticMeshComponent*, FModuleHealth> ModuleHealth;
    TArray<UStaticMeshComponent*> OrderedModules;
    TArray<TArray<FVector>> GroundAnchors;
    TBitArray<> InitiallySupported;
    BTB::Design::FBlockGraph SupportGraph;
    BTB::Assembly::FShipBody ModuleBody;
    TArray<TWeakObjectPtr<AActor>> Debris;
    bool bSupportDirty = false;
    bool SpawnDebris(TConstArrayView<int32> ModuleIndices);
    void SetModulePresent(UStaticMeshComponent& Module, int32 Index, bool bPresent);
    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> ModuleVisualBatch;
    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> Core;
};
