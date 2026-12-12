// Places an editable hangar in a siege map and provides its geometry and approach poses.
#pragma once

#include "Assembly/ShipAssembly.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Siege/HangarRules.h"
#include "BTBSiegeHangar.generated.h"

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
    virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;
    void ApplyRoofFinish();

    BTB::Siege::FHangarPlacement GetPlacement() const;
    FVector GetApproachLocation(const FVector& DockLocation) const;
    void AdvanceDoor(float DeltaSeconds, bool bOpen);
    bool IsDoorOpen() const { return DoorFraction >= 1.0f; }

    // Applies a weapon hit to one visible brick. The collision instance item is the brick index.
    bool ApplyShellHit(const FHitResult& Hit, float Damage);
    // Shared damage path, also used by tests to target a known brick.
    bool DamageShellBrick(int32 Index, float Damage);
    // Radial damage and joint fracture share the same live brick graph and collision state.
    void ApplyShellBlast(const FVector& Origin, double Radius, double Damage);
    int32 GetShellBrickCount() const { return ShellTilePoses.Num(); }
    bool GetShellBrickTransform(int32 Index, FTransform& OutTransform) const;
    bool IsShellBrickAnchored(int32 Index) const;
    int32 GetAliveShellBrickCount() const;
    int32 GetDetachedShellGroupCount() const { return DetachedShellGroups; }
    int64 GetShellRepairQuote(float CoinsPerHealth, int64 ReplacementCoins) const;
    void RepairShell();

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

    UPROPERTY(EditAnywhere, Category = "Hangar|Impact", meta = (ClampMin = "0", Units = "cm/s"))
    float SafeCollisionSpeed = 300.0f;

    UPROPERTY(EditAnywhere, Category = "Hangar|Impact", meta = (ClampMin = "0"))
    float CollisionDamagePerJoule = 0.1f;

private:
    UFUNCTION()
    void HandleShellCollision(UPrimitiveComponent* HitComponent, AActor* OtherActor,
        UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit);
    void ApplyGeometry();
    void ApplyDoorPose();
    void ResetShellState(const TArray<FTransform>& Tiles);
    void UpdateShellInstance(int32 Index);
    void CheckShellSupport();
    bool SpawnShellDebris(TConstArrayView<int32> Indices);
    void ClearShellDebris(bool bImmediate = false);

    UPROPERTY(VisibleAnywhere, Category = "Hangar")
    TArray<TObjectPtr<UStaticMeshComponent>> Shell;

    // One instanced brick batch for the floor, roof, side walls and back wall.
    UPROPERTY(VisibleAnywhere, Category = "Hangar")
    TObjectPtr<UInstancedStaticMeshComponent> ShellBricks;

    // Authoritative per-brick physical and query collision. Item indices match ShellBricks.
    UPROPERTY(VisibleAnywhere, Category = "Hangar")
    TObjectPtr<UInstancedStaticMeshComponent> ShellCollision;

    UPROPERTY(VisibleAnywhere, Category = "Hangar")
    TArray<TObjectPtr<UStaticMeshComponent>> Doors;

    TArray<FTransform> ShellTilePoses;
    TArray<float> ShellHealth;
    TArray<uint8> ShellAlive;
    TArray<uint8> ShellAnchored;
    TArray<TArray<int32>> ShellNeighbors;
    // Shell debris can expire before the next hangar repair or teardown.
    TArray<TWeakObjectPtr<AActor>> ShellDebris;
    int32 DetachedShellGroups = 0;
    float DoorFraction = 0.0f;
};
