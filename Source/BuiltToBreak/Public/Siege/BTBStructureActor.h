// Owns the collision, visuals and module health of a deployed siege structure.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BTBStructureActor.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;

UCLASS()
class BUILTTOBREAK_API ABTBStructureActor : public AActor
{
    GENERATED_BODY()

public:
    ABTBStructureActor();
    void AddModule(const FTransform& LocalPose, float MaxHealth, bool bCore, UStaticMesh& Mesh,
        UMaterialInterface* Material);
    bool ApplyModuleDamage(UPrimitiveComponent& Component, float Damage);
    UStaticMeshComponent* GetCoreComponent() const { return Core; }
    float GetCoreHealth() const;
    float GetCoreMaxHealth() const;
    int32 GetModuleCount() const { return ModuleHealth.Num(); }
    int64 GetRepairQuote(float CoinsPerHealth, int64 ReplacementValue, int32 ReferenceModuleCount) const;
    bool HasSpaceToRepair() const;
    void RestoreModules();

private:
    struct FModuleHealth
    {
        float Current = 0.0f;
        float Maximum = 0.0f;
    };

    // Components remain registered with the actor as stable identities for damage and future repairs.
    TMap<UStaticMeshComponent*, FModuleHealth> ModuleHealth;
    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> Core;
};
