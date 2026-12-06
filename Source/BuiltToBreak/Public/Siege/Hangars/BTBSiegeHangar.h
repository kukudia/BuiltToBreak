// Places an editable hangar in a siege map and provides its geometry and approach poses.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Siege/HangarRules.h"
#include "BTBSiegeHangar.generated.h"

class UStaticMeshComponent;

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

private:
    void ApplyGeometry();
    void ApplyDoorPose();

    UPROPERTY(VisibleAnywhere, Category = "Hangar")
    TArray<TObjectPtr<UStaticMeshComponent>> Shell;

    UPROPERTY(VisibleAnywhere, Category = "Hangar")
    TArray<TObjectPtr<UStaticMeshComponent>> Doors;

    float DoorFraction = 0.0f;
};
