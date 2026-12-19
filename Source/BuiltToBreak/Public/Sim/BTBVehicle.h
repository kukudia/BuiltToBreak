// Owns one production vehicle: design assembly, Chaos hull body, simulation registration and commands.
#pragma once

#include "Assembly/ShipAssembly.h"
#include "Assembly/ChunkConnectivity.h"
#include "Combat/DamageModel.h"
#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Design/DesignStore.h"
#include "Design/DesignTopology.h"
#include "Flight/PropulsionControl.h"
#include "GameFramework/Actor.h"
#include "Input/InputFrame.h"
#include "Navigation/FlightPerception.h"
#include "Navigation/NavigationQuery.h"
#include "Sim/BTBSimulationSubsystem.h"
#include "Sim/VehicleTurretRig.h"
#include "Sim/TurretFire.h"
#include "VFX/BlockWear.h"
#include "BTBVehicle.generated.h"

class ABTBFragment;
class ABTBRepairBot;
class UBTBHullBody;
class UPoseableMeshComponent;

struct FBTBThrusterReading
{
    FString Name;
    BTB::Flight::EThrusterKind Kind;
    float CurrentNewtons = 0;
    float MaximumNewtons = 0;
    float PowerFraction = 0;
    FVector LocalMountCm = FVector::ZeroVector;
    int32 PartIndex = INDEX_NONE;
    FVector LocalForceAxis = FVector::UpVector;
};

namespace BTB::AI
{
struct FFleetUnitView;
}

DECLARE_MULTICAST_DELEGATE_ThreeParams(FBTBPartDestroyed, int32, const FString&, const FVector&);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FBTBFragmentSpawned, ABTBFragment&, TConstArrayView<int32>,
    const BTB::Design::FDesignDocument&);

UCLASS()
class BUILTTOBREAK_API ABTBVehicle : public AActor
{
    GENERATED_BODY()

public:
    ABTBVehicle();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Design", meta = (FilePathFilter = "json"))
    FFilePath DesignFile;

    // Builds the hull, power nodes and hover bindings. Repeated calls return the previous result.
    UFUNCTION(BlueprintCallable, Category = "Vehicle")
    bool InitializeVehicle(FString& OutError);
    bool InitializeFromDesign(const BTB::Design::FDesignDocument& InDesign,
        const BTB::Design::FDesignCatalog& InCatalog, FString& OutError);

    // Command entry points. Player input and AI sit above this actor.
    void SetHoverRequested(bool bRequested) { bHoverRequested = bRequested; }
    bool IsHoverRequested() const { return bHoverRequested; }
    void GatherThrusterReadings(TArray<FBTBThrusterReading>& OutReadings) const;
    void SetTargetHeightCm(float HeightCm) { TargetHeightCm = HeightCm; }
    void AdjustTargetHeightCm(float DeltaCm) { TargetHeightCm += DeltaCm; }
    float GetTargetHeightCm() const { return TargetHeightCm; }
    // Hold Q/E for maximum lift or coast. Release captures the current height.
    void SetLiftHeld(bool bUp, bool bDown);
    bool IsLiftHeld() const { return bLiftUp || bLiftDown; }
    void SetReferenceVelocityCmPerSec(const FVector& WorldVelocityCmPerSec)
    {
        ReferenceVelocityCmPerSec = WorldVelocityCmPerSec;
    }
    void SetBrakeRequested(bool bRequested) { bBrakeRequested = bRequested; }

    // Unified input entry used by both the player controller and the fleet AI. The frame is the only
    // command source for movement, lift, brake and the hover edge; ViewYaw orients forward/strafe.
    void ApplyInputFrame(const BTB::Input::FInputFrame& Frame, float ViewYawDegrees,
        BTB::Flight::EPropulsionSteering Steering = BTB::Flight::EPropulsionSteering::VelocityCorrection);
    bool HasInputFrame() const { return bHasInputFrame; }
    void ApplyAutonomousFlight(const BTB::AI::FFleetUnitView& View, const AActor* TaskTarget = nullptr);
    FVector GetReferenceVelocityCmPerSec() const { return ReferenceVelocityCmPerSec; }
    bool ConsumeFirePressed();
    float GetViewYawDegrees() const { return ViewYawDegrees; }

    // Runtime fracture: removes destroyed parts, spawns detached fragments and re-registers the retained
    // unit's power and hover bindings. Returns true when the hull topology changed.
    bool FractureDestroyedParts();
    // Converts the surviving body to debris before the match removes a destroyed cockpit's unit.
    void ReleaseDestroyedHull();
    int64 GetDockRefitQuote(float CoinsPerHealth, int64 ReplacementValue) const;
    // Checks dock clearance and restores the original design in place, preserving part IDs and carrier bindings.
    bool RefitAtDock(const FTransform& Dock, FString& OutError);
    FBTBPartDestroyed OnPartDestroyed;
    FBTBFragmentSpawned OnFragmentSpawned;
    bool IsPartAlive(int32 PartIndex) const;
    bool IsBotBayAlive(int32 PartIndex) const;
    int32 GetRetainedPartCount() const;
    int32 GetFragmentCount() const;
    FString DrawStructureDebug(const FVector& Focus) const;
    const TArray<TWeakObjectPtr<ABTBFragment>>& GetSpawnedFragments() const { return SpawnedFragments; }
    float GetLastImpactEnergyJ() const { return LastImpactEnergyJ; }
    int32 GetHitEventCount() const { return HitEventCount; }
    // Test/debug entry that runs the same part mapping and damage path as a Chaos hit event.
    bool ApplyContactForTest(const FVector& WorldPoint, const FVector& OtherVelocityCmPerSec, float OtherMassKg,
        bool bOtherStatic, const FVector& NormalImpulseKgCmPerSec);

    // World adapter for the pure C02 query: gathers blocking component AABBs and asks the core kernel.
    BTB::Nav::FNavigationHit QueryNavigationHit(const FVector& WorldDirection, float RangeCm) const;
    BTB::Nav::FNavigationEscape QueryNavigationEscape(float ClearanceCm = 50.0f) const;

    // True while the hover controller load has power and the request is on.
    bool IsHoverPowered() const;
    // Starts or cancels powered hangar guidance; ordinary player and fleet input resumes afterward.
    void SetHangarGuidance(const FVector& TargetCm, const FQuat& TargetRotation,
        float MaxSpeedCmPerSec, float MaxAccelerationCmPerSecSquared);
    void ClearHangarGuidance();
    bool HasPoweredHangarGuidance() const { return bHangarGuidancePowered; }

    const BTB::Assembly::FShipBody& GetAssembly() const { return Body; }
    const BTB::Design::FBlockGraph& GetGraph() const { return Graph; }
    const BTB::Design::FDesignDocument& GetDesign() const { return Design; }
    const BTB::Design::FDesignCatalog& GetCatalog() const { return Catalog; }
    const UInstancedStaticMeshComponent* GetVisualParts() const { return VisualParts; }
    // World pose of one design part, using the authored local transform. INDEX_NONE returns the actor transform.
    FTransform GetPartWorldTransform(int32 PartIndex) const;
    UBTBHullBody* GetHull() const { return Hull; }
    BTB::Sim::FUnitHandle GetUnit() const { return Unit; }
    const TArray<BTB::Power::FPowerNode>& GetPowerNodes() const { return PowerNodes; }
    const TArray<FVector>& GetTurretMountsLocal() const { return TurretMountsLocal; }
    TArray<FVector> GetAliveTurretWorldLocations() const;
    // Six source hull samples: the outermost living module centre on each +/- local axis, in world space.
    // Combat targeting probes three of them per search so per-target cost stays bounded.
    void GetHullSamplePointsWorld(TArray<FVector>& OutPoints) const;
    bool TryGetTurretWorldLocation(int32 MountIndex, FVector& OutLocation) const;
    bool SetTurretTargetAvailable(int32 MountIndex, bool bAvailable);
    bool TryGetTurretMuzzle(int32 MountIndex, FTransform& OutMuzzle) const;
    bool TryGetTurretMuzzles(int32 MountIndex, BTB::Presentation::FTurretMuzzlePoses& OutMuzzles) const;
    bool IsTurretVolleyReady(int32 MountIndex, double Now) const;
    const FBTBTurretWeapon& GetTurretWeapon(int32 MountIndex) const;
    const FBTBTurretShellWeapon* GetTurretShellWeapon(int32 MountIndex) const;
    float BeginTurretVolley(int32 MountIndex, double Now);
    bool ApplyTurretImpact(const FVector& HitPoint, float HitDamage, double Now, const FVector& Impulse);
    bool AimTurretAt(int32 MountIndex, const FHitResult& Target, FTransform& OutMuzzle);
    bool SetPowerNodeEnabled(int32 NodeIndex, bool bEnabled);
    bool ApplyWeaponHit(const FVector& WorldHit, float Damage, double TimeSeconds);
    bool IsCockpitDestroyed() const;
    bool HasEmittedCockpitBurst() const { return bCockpitBurstEmitted; }
    FVector GetCockpitLocation() const;
    void SetCameraYaw(float Degrees, float PitchDegrees = -8.0f);
    void SetCameraOrbit(float YawDegrees, float PitchDegrees, float DistanceCm);
    FRotator GetCameraOrbitRotation() const;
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
    float ThrottleResponsePerSecond = BTB::Flight::DefaultThrottleResponsePerSecond;

    UPROPERTY(EditAnywhere, Category = "Flight", meta = (ClampMin = "0.0", ForceUnits = "deg/s",
        ToolTip = "Maximum UniversalThruster nozzle turn rate for both player and AI commands."))
    float UniversalThrusterTurnRateDegPerSec = 300.0f;

    UPROPERTY(EditAnywhere, Category = "Flight")
    float MaxMoveSpeedCmPerSec = 800.0f;

    UPROPERTY(EditAnywhere, Category = "Flight")
    float BoostMultiplier = 1.5f;

    UPROPERTY(EditAnywhere, Category = "Flight|Autonomous", meta = (ClampMin = "2000", ClampMax = "16000", Units = "cm"))
    float MinimumFlightLookAheadCm = 8000.0f;

    UPROPERTY(EditAnywhere, Category = "Flight|Autonomous", meta = (ClampMin = "0"))
    float FlightLookAheadHullLengths = 8.0f;

    UPROPERTY(EditAnywhere, Category = "Flight|Autonomous", meta = (ClampMin = "1", Units = "s"))
    float FlightLookAheadSeconds = 10.0f;

    // Damage-driven fracture can be disabled for benchmarks that must keep the hull intact.
    UPROPERTY(EditAnywhere, Category = "Combat")
    bool bEnableFracture = true;

    // Unity keeps wrecks for at least SalvageSettings.minimumFragmentLifetime (10 s) before cleanup.
    // Expiry broadcasts OnFragmentExpired, so the salvage session converts the wreck on the same tick.
    UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.1", Units = "s"))
    float FragmentLifeSeconds = 10.0f;

    UPROPERTY(EditDefaultsOnly, Category = "Vehicle|Repair")
    TSubclassOf<ABTBRepairBot> RepairBotClass;

    UPROPERTY(EditAnywhere, Category = "Combat")
    bool bIsPlayerVehicle = false;

    virtual void Tick(float DeltaSeconds) override;

    int32 GetWornBlockCount() const { return BlockWear.Num(); }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    FBTBBlockWear BlockWear;
    void RefreshPartWear(int32 Index);
    TArray<FVector> AutonomousRoute;
    int32 AutonomousWaypoint = 0;
    double NextAutonomousPlanAt = 0.0;
    FVector AutonomousDestination = FVector::ZeroVector;
    TOptional<double> AutonomousCruiseHeight;
    BTB::Nav::FFlightPerception FlightPerception;
    TWeakObjectPtr<const AActor> FlightPerceptionTarget;

    void EmitCockpitBurstIfDestroyed();
    bool bCockpitBurstEmitted = false;
    void SpawnDetachedFragment(TConstArrayView<int32> PartIndices, const FTransform& SourcePose,
        const FVector& LinearVelocity, const FVector& AngularVelocity, const FVector& WorldCenterOfMass);
    bool InitializeResolvedDesign(FString& OutError, bool bAllowNoHover);
    bool RegisterSimulationUnit(FString& OutError, bool bAllowNoHover = false);
    void SpawnRepairBots(const TBitArray<>* PreviouslyAlive = nullptr);
    void SubmitSimulationInput();
    float GetHullMassKg() const;
    void StepPropulsion(UBTBSimulationSubsystem& Sim, float ElapsedSimSeconds);
    void StepWingAerodynamics(UBTBSimulationSubsystem& Sim, float ElapsedSimSeconds);
    void UpdateWingSurfaceVisual(int32 PartIndex, float DeflectionRadians);
    void StepHangarGuidance(UBTBSimulationSubsystem& Sim, float ElapsedSimSeconds);
    void UpdateThrusterPresentation(float DeltaSeconds);
    struct FPropulsionMount;
    bool StepUniversalNozzle(FPropulsionMount& Mount, const FVector& LocalTarget,
        const FVector& LocalWorldUp, float ElapsedSimSeconds) const;
    void UpdateThrusterJets(float DeltaSeconds, bool bHasUniversal);
    bool EnsureUniversalThrusterVisual(int32 PartIndex);
    void UpdateUniversalThrusterVisual(int32 PartIndex, const FQuat& LocalNozzleRotation) const;
    bool GetUniversalThrusterSockets(int32 PartIndex, TArray<FVector, TInlineAllocator<4>>& OutSockets) const;
    void InitializeStatusLamps(const TMap<FString, const BTB::Design::FDesignPartDefinition*>& CatalogById);
    void UpdateStatusLamps(float DeltaSeconds);
    void ApplyThrusterForce(const FVector& WorldForce, const FVector& LocalPositionCm);
    void RebuildVisuals(TConstArrayView<int32> PartIndices);
    bool ApplyRetainedParts(TConstArrayView<int32> PartIndices);
    int32 ResolvePartAtWorldLocation(const FVector& WorldLocation) const;
    void FlushPendingContactDamage();
    void ApplyPartExplosionImpulse(const FVector& Origin, const BTB::Design::FDesignExplosionDefinition& Explosion);
    void RebuildAliveMask(TConstArrayView<int32> PartIndices);

    UFUNCTION()
    void HandleHullHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
        FVector NormalImpulse, const FHitResult& Hit);
    bool RecordContact(const FVector& WorldPoint, const FVector& OtherVelocityCmPerSec, float OtherMassKg,
        bool bOtherStatic, const FVector& NormalImpulseKgCmPerSec);

    UPROPERTY()
    TObjectPtr<UBTBHullBody> Hull;

    UPROPERTY(VisibleAnywhere, Category = "Vehicle|Visual")
    TObjectPtr<UInstancedStaticMeshComponent> VisualParts;

    UPROPERTY(VisibleAnywhere, Category = "Vehicle|Visual")
    TObjectPtr<UInstancedStaticMeshComponent> ThrusterJets;

    UPROPERTY(EditAnywhere, Category = "Vehicle|Visual")
    TSoftObjectPtr<UStaticMesh> ThrusterJetMesh = TSoftObjectPtr<UStaticMesh>(
        FSoftObjectPath(TEXT("/Game/BTB/Vehicles/FX/SM_ThrusterJet.SM_ThrusterJet")));

    UPROPERTY(EditAnywhere, Category = "Vehicle|Visual", meta = (ClampMin = "0.0"))
    float ThrusterJetLengthScale = 1.0f;

    float TimeUntilJetSample = 0.0f;

    UPROPERTY(EditAnywhere, Category = "Vehicle|Visual")
    TSoftObjectPtr<class UMaterialInterface> StatusLampMaterial = TSoftObjectPtr<UMaterialInterface>(
        FSoftObjectPath(TEXT("/Game/BTB/Vehicles/FX/M_StatusLamp.M_StatusLamp")));

    UPROPERTY(EditAnywhere, Category = "Vehicle|Visual", meta = (ClampMin = "0.0"))
    float StatusLampLightScale = 16.0f;

    enum class EStatusLamp : uint8 { Generator, Bot, Hover };
    struct FStatusLamp
    {
        int32 PartIndex;
        EStatusLamp Kind;
        TWeakObjectPtr<class UStaticMeshComponent> Lens;
        TWeakObjectPtr<class UPointLightComponent> Glow;
        TWeakObjectPtr<class UMaterialInstanceDynamic> Finish;
    };
    TArray<FStatusLamp> StatusLamps;
    float TimeUntilLampSample = 0.0f;

    UPROPERTY(VisibleAnywhere, Category = "Vehicle|Camera")
    TObjectPtr<USpringArmComponent> CameraBoom;

    UPROPERTY(VisibleAnywhere, Category = "Vehicle|Camera")
    TObjectPtr<UCameraComponent> FollowCamera;

    BTB::Design::FDesignCatalog Catalog;

    // Keep resolved art in original design order so retained parts and fragments share identity.
    UPROPERTY(Transient)
    TArray<TObjectPtr<UStaticMesh>> PartMeshes;
    TMap<UStaticMesh*, UInstancedStaticMeshComponent*> ArtBatches;
    TMap<int32, TWeakObjectPtr<UPoseableMeshComponent>> UniversalThrusterVisuals;
    BTB::Design::FDesignDocument Design;
    BTB::Assembly::FChunkConnectivity Connectivity;
    double LastFractureMs = 0;
    FVector LastBurstCenter = FVector::ZeroVector;
    double LastBurstRadius = 0;
    TArray<FBox> LastSplitBoxes;
    BTB::Design::FBlockGraph Graph;
    BTB::Assembly::FShipBody Body;
    TArray<FLinearColor> PartColors;
    BTB::Combat::FDamageModel Damage;
    BTB::Combat::FContactDamageResolver ContactResolver;
    BTB::Flight::FPropulsionControl Propulsion;
    BTB::Flight::FPropulsionCommand PropulsionCommand;
    BTB::Flight::EPropulsionSteering PropulsionSteering = BTB::Flight::EPropulsionSteering::VelocityCorrection;
    BTB::Sim::FUnitHandle Unit;
    TBitArray<> bPartAlive;
    // Debris expires independently: unreflected TObjectPtr entries would dangle after GC.
    TArray<TWeakObjectPtr<ABTBFragment>> SpawnedFragments;
    TArray<TWeakObjectPtr<ABTBRepairBot>> RepairBots;
    bool bOwnedPartsConnected = false;
    float LastImpactEnergyJ = 0.0f;
    int32 HitEventCount = 0;
    bool bDestroyedHullReleased = false;

    BTB::Input::FInputFrame InputFrame;
    float ViewYawDegrees = 0.0f;
    bool bHasInputFrame = false;
    bool bFirePressed = false;
    bool bPreviousFireButton = false;
    bool bPreviousHoverButton = true;

    // Powers nodes and thruster mounts stay fixed for this registration, mirroring the subsystem contract.
    TArray<BTB::Power::FPowerNode> PowerNodes;
    TArray<FVector> TurretMountsLocal;
    TArray<int32> TurretPowerNodes;
    TArray<int32> TurretPartIndices;
    TArray<BTB::Presentation::FVehicleTurretRig> TurretRigs;
    TArray<double> NextTurretVolley;
    TBitArray<> ShellTurretMounts;

    UPROPERTY(EditDefaultsOnly, Category="Combat|Turrets")
    FBTBTurretWeapon LaserWeapon;

    UPROPERTY(EditDefaultsOnly, Category="Combat|Turrets")
    FBTBTurretShellWeapon ShellWeapon;
    TBitArray<> ArticulatedTurretParts;

    UPROPERTY(EditDefaultsOnly, Category="Combat|Turrets", meta=(ClampMin="1", Units="deg/s"))
    float TurretYawSpeed = 240;

    UPROPERTY(EditDefaultsOnly, Category="Combat|Turrets", meta=(ClampMin="1", Units="deg/s"))
    float TurretPitchSpeed = 180;

    UPROPERTY(EditDefaultsOnly, Category="Combat|Turrets", meta=(ClampMin="-90", ClampMax="0", Units="deg"))
    float TurretMinElevation = -15;

    UPROPERTY(EditDefaultsOnly, Category="Combat|Turrets", meta=(ClampMin="0", ClampMax="90", Units="deg"))
    float TurretMaxElevation = 65;

    UPROPERTY(EditDefaultsOnly, Category="Combat|Turrets", meta=(ClampMin="0", ClampMax="45", Units="deg"))
    float TurretFireAngle = 8;
    TArray<BTB::Sim::FHoverThrusterBinding> HoverThrusters;
    TArray<int32> HoverThrusterPartIndices;
    // Used only across a fracture rebind, keyed by stable design part index.
    TMap<int32, float> RetainedHoverForces;
    // The displayed force is the same force applied by StepPropulsion.
    struct FPropulsionMount
    {
        int32 PowerNodeIndex = INDEX_NONE;
        int32 PartIndex = INDEX_NONE;
        FVector LocalPositionCm = FVector::ZeroVector;
        FVector LocalForward = FVector::ForwardVector;
        FVector LocalForceAxis = FVector::ForwardVector;
        FQuat LocalVisualRotation = FQuat::Identity;
        BTB::Flight::EThrusterKind Kind = BTB::Flight::EThrusterKind::Universal;
        float MaxForceKgCmPerSec2 = 0.0f;
        float MaxForceChangePerSecond = 0.0f;
        float CurrentForceKgCmPerSec2 = 0.0f;
    };
    TArray<FPropulsionMount> PropulsionMounts;

    struct FWingMount
    {
        int32 PartIndex = INDEX_NONE;
        FVector LocalPositionCm = FVector::ZeroVector;
        FQuat LocalRotation = FQuat::Identity;
        FDesignWingDefinition Definition;
        float DeflectionRadians = 0.0f;
    };
    TArray<FWingMount> WingMounts;
    TMap<int32, TWeakObjectPtr<class UStaticMeshComponent>> WingSurfaceVisuals;
    int32 WingControllerNode = INDEX_NONE;
    float WingControllerResponseDegreesPerSecond = 90.0f;

    FVector ReferenceVelocityCmPerSec = FVector::ZeroVector;
    float TargetHeightCm = 0.0f;
    bool bHoverRequested = false;
    bool bBrakeRequested = false;
    bool bHangarGuidance = false;
    bool bHangarGuidancePowered = false;
    FVector HangarTargetCm = FVector::ZeroVector;
    FQuat HangarTargetRotation = FQuat::Identity;
    float HangarLiftFraction = 0.0f;
    float RecoveryMaximumSpeedCmPerSec = 1200.0f;
    float RecoveryMaximumAccelerationCmPerSecSquared = 1200.0f;
    bool bLiftUp = false;
    bool bLiftDown = false;
    bool bLiftWasHeld = false;
    bool bInitialized = false;
    int32 ThrusterApplications = 0;
    int32 TickCount = 0;
    uint64 LastSimulationStep = 0;
};
