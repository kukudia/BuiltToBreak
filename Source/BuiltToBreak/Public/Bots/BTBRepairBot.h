// Runs repair sorties for a vehicle or siege structure using the host's stable module indices.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BTBRepairBot.generated.h"

class ABTBVehicle;
class ABTBStructureActor;
class UStaticMeshComponent;

UCLASS()
class BUILTTOBREAK_API ABTBRepairBot : public AActor
{
    GENERATED_BODY()

public:
    ABTBRepairBot();
    void Initialize(ABTBVehicle& InCarrier, int32 InBayIndex);
    void Initialize(ABTBStructureActor& InStructure, int32 InBayIndex);
    void ResetToBay();
    bool IsDocked() const { return bDocked; }
    int32 GetBayIndex() const { return BayIndex; }
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    void InitializeBay(int32 InBayIndex);
    FTransform GetModulePose(int32 Index) const;
    bool IsTargetValid(int32 PartIndex, const FVector& Home) const;
    int32 FindTarget(const FVector& Home) const;
    bool UpdatePowerRequest(bool bRequested) const;
    bool UpdateVehiclePowerRequest(const ABTBVehicle& Vehicle, bool bRequested) const;
    void Navigate(const FVector& Target, const FVector& ReferenceVelocity, float DeltaSeconds);
    void DrawRepairBeam(const FVector& Target);

    UPROPERTY(VisibleAnywhere, Category = "Repair")
    TObjectPtr<UStaticMeshComponent> Body;

    UPROPERTY(VisibleAnywhere, Category = "Repair")
    TObjectPtr<UStaticMeshComponent> Beam;

    UPROPERTY(EditDefaultsOnly, Category = "Repair", meta = (ClampMin = "0"))
    float SearchRadiusCm = 1000.f;

    UPROPERTY(EditDefaultsOnly, Category = "Repair", meta = (ClampMin = "0"))
    float RepairAmount = 20.f;

    UPROPERTY(EditDefaultsOnly, Category = "Repair", meta = (ClampMin = "0.25"))
    float ScanIntervalSeconds = 1.f;

    UPROPERTY(EditDefaultsOnly, Category = "Repair", meta = (ClampMin = "0.01"))
    float RepairIntervalSeconds = 1.f;

    TWeakObjectPtr<ABTBVehicle> Carrier;
    TWeakObjectPtr<ABTBStructureActor> Structure;
    FVector Velocity = FVector::ZeroVector;
    int32 BayIndex = INDEX_NONE;
    int32 TargetIndex = INDEX_NONE;
    double NextScan = 0.0;
    double NextRepair = 0.0;
    bool bDocked = true;
    bool bOnFinalApproach = false;
};
