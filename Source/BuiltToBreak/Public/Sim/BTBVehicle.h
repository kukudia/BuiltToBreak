// Owns one production vehicle: design assembly, Chaos hull body, simulation registration and commands.
#pragma once

#include "Assembly/ShipAssembly.h"
#include "Combat/DamageModel.h"
#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Design/DesignStore.h"
#include "Flight/PropulsionControl.h"
#include "GameFramework/Actor.h"
#include "Sim/BTBSimulationSubsystem.h"
#include "BTBVehicle.generated.h"

class UBTBHullBody;

UCLASS()
class BUILTTOBREAK_API ABTBVehicle : public AActor
{
    GENERATED_BODY()

public:
    ABTBVehicle();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Design", meta = (FilePathFilter = "json"))
    FFilePath DesignFile;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Design", meta = (FilePathFilter = "json"))
    FFilePath PartCatalogFile;

    // Builds the hull, power nodes and hover bindings. Repeated calls return the previous result.
    UFUNCTION(BlueprintCallable, Category = "Vehicle")
    bool InitializeVehicle(FString& OutError);

    // Command entry points. Player input and AI sit above this actor.
    void SetHoverRequested(bool bRequested) { bHoverRequested = bRequested; }
    bool IsHoverRequested() const { return bHoverRequested; }
    void SetTargetHeightCm(float HeightCm) { TargetHeightCm = HeightCm; }
    void AdjustTargetHeightCm(float DeltaCm) { TargetHeightCm += DeltaCm; }
    float GetTargetHeightCm() const { return TargetHeightCm; }
    // Q/E equivalent: 20 cm per fixed step while held; releasing snaps the target to the current height.
    void SetLiftHeld(bool bUp, bool bDown);
    bool IsLiftHeld() const { return bLiftUp || bLiftDown; }
    void SetReferenceVelocityCmPerSec(const FVector& WorldVelocityCmPerSec)
    {
        ReferenceVelocityCmPerSec = WorldVelocityCmPerSec;
    }
    void SetBrakeRequested(bool bRequested) { bBrakeRequested = bRequested; }

    // True while the hover controller load has power and the request is on.
    bool IsHoverPowered() const;

    const BTB::Assembly::FShipBody& GetAssembly() const { return Body; }
    UBTBHullBody* GetHull() const { return Hull; }
    BTB::Sim::FUnitHandle GetUnit() const { return Unit; }
    const TArray<BTB::Power::FPowerNode>& GetPowerNodes() const { return PowerNodes; }
    bool SetPowerNodeEnabled(int32 NodeIndex, bool bEnabled);
    bool ApplyWeaponHit(const FVector& WorldHit, float Damage, double TimeSeconds);
    bool IsCockpitDestroyed() const;
    FVector GetCockpitLocation() const;
    void SetCameraYaw(float Degrees);
    BTB::Combat::FDamageModel& GetDamageModel() { return Damage; }
    const BTB::Combat::FDamageModel& GetDamageModel() const { return Damage; }
    const BTB::Flight::FPropulsionCommand& GetPropulsionCommand() const { return PropulsionCommand; }
    int32 GetThrusterApplicationCount() const { return ThrusterApplications; }
    int32 GetTickCount() const { return TickCount; }

    // PlayManager group physics settings; the source uses 1.5 / 2.0 / 4 m/s for every assembled body.
    UPROPERTY(EditAnywhere, Category = "Flight")
    float GroupLinearDamping = 1.5f;

    UPROPERTY(EditAnywhere, Category = "Flight")
    float GroupAngularDamping = 2.0f;

    // Placeholder tuning until the source control unit settings are exported (P2 calibration).
    UPROPERTY(EditAnywhere, Category = "Flight")
    float BrakingAccelerationCmPerSecSquared = 1200.0f;

    UPROPERTY(EditAnywhere, Category = "Flight")
    float ThrottleResponsePerSecond = 6.0f;

    virtual void Tick(float DeltaSeconds) override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    bool BuildAssemblies(const FString& DesignPath, const FString& CatalogPath, FString& OutError);
    bool RegisterSimulationUnit(FString& OutError);
    void SubmitSimulationInput();
    void StepPropulsion();
    void ApplyThrusterForce(const FVector& WorldForce, const FVector& LocalPositionCm);

    UPROPERTY()
    TObjectPtr<UBTBHullBody> Hull;

    UPROPERTY(VisibleAnywhere, Category = "Vehicle|Visual")
    TObjectPtr<UInstancedStaticMeshComponent> VisualParts;

    UPROPERTY(VisibleAnywhere, Category = "Vehicle|Camera")
    TObjectPtr<USpringArmComponent> CameraBoom;

    UPROPERTY(VisibleAnywhere, Category = "Vehicle|Camera")
    TObjectPtr<UCameraComponent> FollowCamera;

    BTB::Design::FDesignCatalog Catalog;
    BTB::Design::FDesignDocument Design;
    BTB::Assembly::FShipBody Body;
    BTB::Combat::FDamageModel Damage;
    BTB::Flight::FPropulsionControl Propulsion;
    BTB::Flight::FPropulsionCommand PropulsionCommand;
    BTB::Sim::FUnitHandle Unit;

    // Powers nodes and thruster mounts stay fixed for this registration, mirroring the subsystem contract.
    TArray<BTB::Power::FPowerNode> PowerNodes;
    TArray<BTB::Sim::FHoverThrusterBinding> HoverThrusters;
    TArray<int32> HoverThrusterPartIndices;
    // Every universal thruster's mount and maximum force in UE units.
    struct FPropulsionMount
    {
        int32 PowerNodeIndex = INDEX_NONE;
        FVector LocalPositionCm = FVector::ZeroVector;
        float MaxForceKgCmPerSec2 = 0.0f;
    };
    TArray<FPropulsionMount> PropulsionMounts;

    FVector ReferenceVelocityCmPerSec = FVector::ZeroVector;
    float TargetHeightCm = 0.0f;
    bool bHoverRequested = false;
    bool bBrakeRequested = false;
    bool bLiftUp = false;
    bool bLiftDown = false;
    bool bLiftWasHeld = false;
    bool bInitialized = false;
    int32 ThrusterApplications = 0;
    int32 TickCount = 0;
    uint64 LastSimulationStep = 0;
};
