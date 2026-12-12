// Places an editable hangar in a siege map and provides its geometry and approach poses.
#pragma once

#include "Assembly/ShipAssembly.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Siege/HangarRules.h"
#include "BTBSiegeHangar.generated.h"

class ABTBStructureActor;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
struct FHitResult;

UCLASS(Blueprintable)
class BUILTTOBREAK_API ABTBSiegeHangar : public AActor
{
    GENERATED_BODY()

public:
    ABTBSiegeHangar();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    void ApplyRoofFinish();

    BTB::Siege::FHangarPlacement GetPlacement() const;
    FVector GetApproachLocation(const FVector& DockLocation) const;
    void AdvanceDoor(float DeltaSeconds, bool bOpen);
    bool IsDoorOpen() const { return DoorFraction >= 1.0f; }

    // Expands editable shell tiles into ordinary modules of the owning base, once at deployment.
    bool AppendShellModules(ABTBStructureActor& Base, BTB::Design::FDesignDocument& Design,
        const BTB::Design::FDesignCatalog& Catalog, FString& OutError);
    ABTBStructureActor* GetShellStructure() const;
    int32 GetShellModuleIndex(int32 Brick) const;
    int32 GetShellBrickCount() const { return ShellModuleCount; }
    bool GetShellBrickTransform(int32 Index, FTransform& OutTransform) const;
    int32 GetAliveShellBrickCount() const;

    UPROPERTY(EditAnywhere, Category = "Hangar")
    FString BayId;

    UPROPERTY(EditAnywhere, Category = "Hangar", meta = (ClampMin = "0"))
    int32 Slot = 0;

    UPROPERTY(EditAnywhere, Category = "Hangar")
    FIntVector SizeMetres = FIntVector(32, 22, 12);

    UPROPERTY(EditAnywhere, Category = "Hangar")
    bool bRoofEntrance = false;

    UPROPERTY(EditAnywhere, Category = "Hangar")
    TObjectPtr<UMaterialInterface> RoofMaterial;

    // Opaque modular shell material. RoofMaterial is kept for old map data but no longer used.
    UPROPERTY(EditAnywhere, Category = "Hangar")
    TObjectPtr<UMaterialInterface> ShellMaterial;

private:
    void ApplyGeometry();
    void ApplyDoorPose();

    UPROPERTY(VisibleAnywhere, Category = "Hangar")
    TArray<TObjectPtr<UStaticMeshComponent>> Shell;

    // One instanced brick batch for the floor, roof, side walls and back wall.
    UPROPERTY(VisibleAnywhere, Category = "Hangar")
    TObjectPtr<UInstancedStaticMeshComponent> ShellBricks;

    // Legacy preview identity, never used for deployed damage or collision.
    UPROPERTY(VisibleAnywhere, Category = "Hangar")
    TObjectPtr<UInstancedStaticMeshComponent> ShellCollision;

    UPROPERTY(VisibleAnywhere, Category = "Hangar")
    TArray<TObjectPtr<UStaticMeshComponent>> Doors;

    // Only placement-to-module identity lives here. Health, graph, debris and icons belong to Base.
    TWeakObjectPtr<ABTBStructureActor> ShellStructure;
    int32 FirstShellModule = INDEX_NONE;
    int32 ShellModuleCount = 0;
    float DoorFraction = 0.0f;
};
