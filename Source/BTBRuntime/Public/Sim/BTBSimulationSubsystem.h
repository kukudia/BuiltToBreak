// Owns the world-level fixed step and the registered units' activation, supply and hover commands.
#pragma once

#include "CoreMinimal.h"
#include "Flight/HoverThrust.h"
#include "Power/PowerNetwork.h"
#include "Sim/UnitBody.h"
#include "Sim/WakeAudit.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "BTBSimulationSubsystem.generated.h"

namespace BTB::Sim
{
// Handles are scoped to their issuing world. Serial guards against calls targeting a released slot.
struct FUnitHandle
{
    int32 Slot = INDEX_NONE;
    uint64 Serial = 0;
    FObjectKey Owner;
};

struct FHoverThrusterBinding
{
    int32 PowerNodeIndex = INDEX_NONE;
    FVector LocalPositionCm = FVector::ZeroVector;
    float MaxForce = 0.0f;
    float MaxForceChangePerSecond = 0.0f;
    // Seed only when rebuilding a surviving mount; new thrusters start at zero.
    float InitialForce = 0.0f;
};

// Force and force rate use UE units (kg·cm/s² and kg·cm/s³). Convert source tilt gains at import.
struct FHoverSettings
{
    float HeightP = 0.0f;
    float HeightI = 0.0f;
    float HeightD = 0.0f;
    float HeightToleranceCm = 10.0f;
    float GravityCompensation = 1.0f;
    float MaximumTiltCos = 1.0f;
    float TiltP = 0.0f;
    float TiltD = 0.0f;
    float RotationSmoothing = 0.0f;
    float HeadingResponse = 0.0f;
};

// Latest snapshot from the unit owner. Copied at submission and reused across fixed steps.
struct FUnitInput
{
    FActivationInput Activation;
    bool bHoverRequested = false;
    // Guided flight shares the hover rate state; the owner applies its central lift and attitude commands.
    bool bGuidedLiftRequested = false;
    float GuidedLiftFraction = 0.0f;
    float HeightErrorCm = 0.0f;
    TOptional<float> VerticalVelocityCmPerSec; // Direct physics sample: do not difference the repeated fixed-step snapshot.
    int8 ManualLift = 0; // -1 coast down, 0 hold altitude, +1 maximum available lift
    float MassKg = 0.0f;
    float GravityMagnitudeCmPerSecSquared = 980.0f;
    FVector LocalCenterOfMassCm = FVector::ZeroVector;
    FQuat WorldRotation = FQuat::Identity;
    FVector WorldAngularVelocityRadPerSec = FVector::ZeroVector;
};

struct FUnitOutput
{
    EUnitState State = EUnitState::Active;
    bool bHoverPowered = false;
    FVector WorldAngularVelocityRadPerSec = FVector::ZeroVector;
    TArray<float> HoverForces;
};
}

UCLASS()
class BTBRUNTIME_API UBTBSimulationSubsystem final : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual bool IsTickable() const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

    // Game-thread API. Power-node order and hover bindings are fixed for this registration.
    // INDEX_NONE omits hover control; mounted thrusters may still carry residual force after fracture.
    // Invalid bindings or a full pool return an invalid handle.
    // Body receives the last resolved hover forces once per physics frame; null keeps output data-only.
    BTB::Sim::FUnitHandle RegisterUnit(TArray<BTB::Power::FPowerNode> PowerNodes,
        int32 HoverControllerNode = INDEX_NONE, TArray<BTB::Sim::FHoverThrusterBinding> Thrusters = {},
        const BTB::Sim::FHoverSettings& HoverSettings = {}, BTB::Sim::IUnitBody* Body = nullptr);
    bool ReleaseUnit(BTB::Sim::FUnitHandle Handle);
    bool SubmitInput(BTB::Sim::FUnitHandle Handle, const BTB::Sim::FUnitInput& Input);
    bool SetPowerNodeEnabled(BTB::Sim::FUnitHandle Handle, int32 NodeIndex, bool bEnabled);
    // Hover owns the requests of its bound nodes. Other loads can submit requests here.
    bool SetLoadRequested(BTB::Sim::FUnitHandle Handle, int32 NodeIndex, bool bRequested);
    bool QueueWake(BTB::Sim::FUnitHandle Handle, BTB::Sim::EWakeReason Reason);
    bool SetStatic(BTB::Sim::FUnitHandle Handle, bool bStatic);
    void EndTimeSkip();

    // Results are borrowed on the game thread. Read again after a step or registration change.
    const BTB::Sim::FUnitOutput* FindOutput(BTB::Sim::FUnitHandle Handle) const;
    TConstArrayView<BTB::Power::FPowerNodeState> GetPowerStates(BTB::Sim::FUnitHandle Handle) const;
    TConstArrayView<BTB::Power::FPowerNode> GetPowerNodes(BTB::Sim::FUnitHandle Handle) const;
    void GatherPowerLinks(BTB::Sim::FUnitHandle Handle, TArray<FIntPoint>& OutLinks) const;
    static constexpr double FixedStepSeconds = 1.0 / 60.0;
    uint64 GetStepCount() const { return StepCount; }
    uint64 GetWakeAuditCount() const { return WakeAuditCount; }
    double GetDroppedSeconds() const { return DroppedSeconds; }

protected:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
    struct FUnit
    {
        uint64 Serial = 0;
        int32 HoverControllerNode = INDEX_NONE;
        TArray<BTB::Power::FPowerNode> PowerNodes;
        BTB::Power::FPowerNetwork PowerNetwork;
        bool bPowerDirty = true;
        int32 ExternalRequestCount = 0;
        TBitArray<> HoverOwnedRequests;
        TArray<BTB::Sim::FHoverThrusterBinding> Thrusters;
        BTB::Sim::FHoverSettings HoverSettings;
        BTB::Sim::IUnitBody* Body = nullptr;
        BTB::Sim::FUnitInput Input;
        BTB::Sim::FUnitOutput Output;
        BTB::Flight::FHoverControlSolver HoverSolver;
        TArray<float> DesiredForces;
    };

    FUnit* FindUnit(BTB::Sim::FUnitHandle Handle);
    bool IsCurrentHandle(BTB::Sim::FUnitHandle Handle) const;
    void StepFixed(float DeltaTime, bool bAudit);
    static void RefreshHoverRequests(FUnit& Unit);
    void StepHover(FUnit& Unit, float DeltaTime);
    static void ClearHover(FUnit& Unit);
    static void SuspendUnit(FUnit& Unit);
    void RunWakeAudit();
    void PublishStats();

    BTB::Sim::FActivationSet Activation;
    TArray<FUnit> Units;
    TArray<BTB::Sim::FActivationInput> ActivationInputs;
    TArray<BTB::Sim::FWakeViolation> WakeViolations;
    TArray<uint8> PreStepWakeMasks;
    TArray<BTB::Flight::FHoverThruster> HoverScratch;
    FString WakeAuditDirectory;
    uint64 NextSerial = 0;
    uint64 StepCount = 0;
    uint64 WakeAuditCount = 0;
    int32 PowerRebuildCount = 0;
    int32 FramesSinceAudit = 0;
    double AccumulatedSeconds = 0.0;
    double DroppedSeconds = 0.0;
};
