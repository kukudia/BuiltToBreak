// Schedules activation, dirty power allocation and hover commands from the single world Tick.
#include "Sim/BTBSimulationSubsystem.h"

#include "Diag/StatChannel.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

using namespace BTB::Sim;
using namespace BTB::Power;
using namespace BTB::Flight;

namespace
{
constexpr double FixedSeconds = UBTBSimulationSubsystem::FixedStepSeconds;
constexpr int32 MaxStepsPerFrame = 2;
constexpr int32 WakeAuditFrames = 10;

bool IsLoad(TConstArrayView<FPowerNode> Nodes, int32 Index)
{
    return Nodes.IsValidIndex(Index) && Nodes[Index].Role == EPowerRole::Load;
}
}

bool UBTBSimulationSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBTBSimulationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Units.SetNum(Activation.GetCapacity());
    ActivationInputs.SetNum(Activation.GetCapacity());
    PreStepWakeMasks.SetNumZeroed(Activation.GetCapacity());
}

void UBTBSimulationSubsystem::Deinitialize()
{
    Activation.Reset();
    Units.Reset();
    ActivationInputs.Reset();
    WakeViolations.Reset();
    PreStepWakeMasks.Reset();
    HoverScratch.Reset();
    WakeAuditDirectory.Reset();
    AccumulatedSeconds = 0.0;
    DroppedSeconds = 0.0;
    StepCount = 0;
    WakeAuditCount = 0;
    PowerRebuildCount = 0;
    FramesSinceAudit = 0;
    Super::Deinitialize();
}

bool UBTBSimulationSubsystem::IsTickable() const
{
    return Super::IsTickable() && GetWorldRef().HasBegunPlay() && Activation.GetRegisteredCount() > 0;
}

TStatId UBTBSimulationSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UBTBSimulationSubsystem, STATGROUP_Tickables);
}

FUnitHandle UBTBSimulationSubsystem::RegisterUnit(TArray<FPowerNode> PowerNodes, int32 HoverControllerNode,
    TArray<FHoverThrusterBinding> Thrusters, const FHoverSettings& HoverSettings, IUnitBody* Body)
{
    if (!IsInitialized() || (HoverControllerNode != INDEX_NONE &&
        (!IsLoad(PowerNodes, HoverControllerNode) || Thrusters.IsEmpty())))
    {
        return {};
    }

    TBitArray<> OwnedRequests(false, PowerNodes.Num());
    if (HoverControllerNode != INDEX_NONE)
    {
        OwnedRequests[HoverControllerNode] = true;
    }
    for (const FHoverThrusterBinding& Thruster : Thrusters)
    {
        const int32 Index = Thruster.PowerNodeIndex;
        if (!IsLoad(PowerNodes, Index) || OwnedRequests[Index] || Thruster.LocalPositionCm.ContainsNaN() ||
            !FMath::IsFinite(Thruster.MaxForce) || Thruster.MaxForce <= 0.0f ||
            !FMath::IsFinite(Thruster.MaxForceChangePerSecond) || Thruster.MaxForceChangePerSecond < 0.0f)
        {
            return {};
        }
        OwnedRequests[Index] = true;
    }

    const int32 Slot = Activation.RegisterUnit();
    if (Slot == INDEX_NONE)
    {
        return {};
    }

    FUnit& Unit = Units[Slot];
    Unit.Serial = ++NextSerial;
    Unit.HoverControllerNode = HoverControllerNode;
    Unit.PowerNodes = MoveTemp(PowerNodes);
    Unit.Thrusters = MoveTemp(Thrusters);
    Unit.HoverOwnedRequests = MoveTemp(OwnedRequests);
    Unit.HoverSettings = HoverSettings;
    Unit.Body = Body;
    for (int32 Index = 0; Index < Unit.PowerNodes.Num(); ++Index)
    {
        const FPowerNode& Node = Unit.PowerNodes[Index];
        if (!Unit.HoverOwnedRequests[Index] && Node.Role == EPowerRole::Load && Node.bEnabled && Node.bWorkRequested)
        {
            ++Unit.ExternalRequestCount;
        }
    }
    Unit.Output.HoverForces.Init(0.0f, Unit.Thrusters.Num());
    for (int32 Index = 0; Index < Unit.Thrusters.Num(); ++Index)
    {
        Unit.Output.HoverForces[Index] = FMath::Clamp(Unit.Thrusters[Index].InitialForce, 0.0f,
            Unit.Thrusters[Index].MaxForce);
    }
    return {Slot, Unit.Serial, FObjectKey(this)};
}

bool UBTBSimulationSubsystem::ReleaseUnit(FUnitHandle Handle)
{
    FUnit* Unit = FindUnit(Handle);
    if (!Unit)
    {
        return false;
    }
    Activation.ReleaseUnit(Handle.Slot);
    *Unit = FUnit();
    if (Activation.GetRegisteredCount() == 0)
    {
        AccumulatedSeconds = 0.0;
        FramesSinceAudit = 0;
    }
    return true;
}

bool UBTBSimulationSubsystem::SubmitInput(FUnitHandle Handle, const FUnitInput& Input)
{
    FUnit* Unit = FindUnit(Handle);
    if (!Unit || (Input.bHoverRequested && Unit->HoverControllerNode == INDEX_NONE))
    {
        return false;
    }
    Unit->Input = Input;
    return true;
}

bool UBTBSimulationSubsystem::SetPowerNodeEnabled(FUnitHandle Handle, int32 NodeIndex, bool bEnabled)
{
    FUnit* Unit = FindUnit(Handle);
    if (!Unit || !Unit->PowerNodes.IsValidIndex(NodeIndex))
    {
        return false;
    }
    FPowerNode& Node = Unit->PowerNodes[NodeIndex];
    if (Node.bEnabled != bEnabled)
    {
        if (Node.Role == EPowerRole::Load && !Unit->HoverOwnedRequests[NodeIndex] && Node.bWorkRequested)
        {
            Unit->ExternalRequestCount += bEnabled ? 1 : -1;
        }
        Node.bEnabled = bEnabled;
        Unit->bPowerDirty = true;
        Activation.QueueWake(Handle.Slot, EWakeReason::NeighborStateChange);
    }
    return true;
}

bool UBTBSimulationSubsystem::SetLoadRequested(FUnitHandle Handle, int32 NodeIndex, bool bRequested)
{
    FUnit* Unit = FindUnit(Handle);
    if (!Unit || !IsLoad(Unit->PowerNodes, NodeIndex) || Unit->HoverOwnedRequests[NodeIndex])
    {
        return false;
    }

    FPowerNode& Node = Unit->PowerNodes[NodeIndex];
    if (Node.bWorkRequested != bRequested)
    {
        if (Node.bEnabled)
        {
            Unit->ExternalRequestCount += bRequested ? 1 : -1;
        }
        Node.bWorkRequested = bRequested;
        Unit->bPowerDirty = true;
        if (bRequested)
        {
            Activation.QueueWake(Handle.Slot, EWakeReason::OrderChange);
        }
    }
    return true;
}

bool UBTBSimulationSubsystem::QueueWake(FUnitHandle Handle, EWakeReason Reason)
{
    const uint8 Value = static_cast<uint8>(Reason);
    return FindUnit(Handle) && Value > 0 && Value < static_cast<uint8>(EWakeReason::Count) &&
        Activation.QueueWake(Handle.Slot, Reason);
}

bool UBTBSimulationSubsystem::SetStatic(FUnitHandle Handle, bool bStatic)
{
    FUnit* Unit = FindUnit(Handle);
    if (!Unit || !Activation.SetStatic(Handle.Slot, bStatic))
    {
        return false;
    }
    Unit->Output.State = Activation.GetState(Handle.Slot);
    if (bStatic)
    {
        SuspendUnit(*Unit);
    }
    return true;
}

void UBTBSimulationSubsystem::EndTimeSkip()
{
    Activation.EndTimeSkip();
}

const FUnitOutput* UBTBSimulationSubsystem::FindOutput(FUnitHandle Handle) const
{
    const FUnit* Unit = IsCurrentHandle(Handle) ? &Units[Handle.Slot] : nullptr;
    return Unit ? &Unit->Output : nullptr;
}

TConstArrayView<FPowerNodeState> UBTBSimulationSubsystem::GetPowerStates(FUnitHandle Handle) const
{
    const FUnit* Unit = IsCurrentHandle(Handle) ? &Units[Handle.Slot] : nullptr;
    return Unit ? Unit->PowerNetwork.GetStates() : TConstArrayView<FPowerNodeState>();
}

TConstArrayView<FPowerNode> UBTBSimulationSubsystem::GetPowerNodes(FUnitHandle Handle) const
{
    return IsCurrentHandle(Handle) ? TConstArrayView<FPowerNode>(Units[Handle.Slot].PowerNodes)
        : TConstArrayView<FPowerNode>();
}

void UBTBSimulationSubsystem::GatherPowerLinks(FUnitHandle Handle, TArray<FIntPoint>& OutLinks) const
{
    if (IsCurrentHandle(Handle))
    {
        const FUnit& Unit = Units[Handle.Slot];
        Unit.PowerNetwork.GatherLinks(Unit.PowerNodes, OutLinks);
    }
    else
    {
        OutLinks.Reset();
    }
}

UBTBSimulationSubsystem::FUnit* UBTBSimulationSubsystem::FindUnit(FUnitHandle Handle)
{
    return IsCurrentHandle(Handle) ? &Units[Handle.Slot] : nullptr;
}

bool UBTBSimulationSubsystem::IsCurrentHandle(FUnitHandle Handle) const
{
    return Handle.Serial != 0 && Handle.Owner == FObjectKey(this) && Units.IsValidIndex(Handle.Slot) &&
        Units[Handle.Slot].Serial == Handle.Serial;
}

void UBTBSimulationSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_SimulationTick);
    if (!FMath::IsFinite(DeltaTime) || DeltaTime <= 0.0f)
    {
        return;
    }

    FramesSinceAudit = FMath::Min(FramesSinceAudit + 1, WakeAuditFrames);
    AccumulatedSeconds += DeltaTime;
    int32 Steps = 0;
    while (AccumulatedSeconds >= FixedSeconds && Steps < MaxStepsPerFrame)
    {
        const bool bAudit = FramesSinceAudit == WakeAuditFrames;
        StepFixed(static_cast<float>(FixedSeconds), bAudit);
        if (bAudit)
        {
            FramesSinceAudit = 0;
        }
        AccumulatedSeconds -= FixedSeconds;
        ++Steps;
    }
    if (AccumulatedSeconds >= FixedSeconds)
    {
        const double Remainder = FMath::Fmod(AccumulatedSeconds, FixedSeconds);
        DroppedSeconds += AccumulatedSeconds - Remainder;
        AccumulatedSeconds = Remainder;
    }
    // Chaos consumes continuous force over the world frame. Fixed controller updates can
    // be zero or multiple per frame, so apply the held command exactly once.
    for (FUnit& Unit : Units)
    {
        if (!Unit.Body || Unit.Serial == 0 || Unit.Output.State != EUnitState::Active ||
            Unit.Input.bGuidedLiftRequested) { continue; }
        for (int32 Index = 0; Index < Unit.Thrusters.Num(); ++Index)
        {
            const float Force = Unit.Output.HoverForces[Index];
            if (Force > 0.0f) { Unit.Body->ApplyHoverThrust(Index, Unit.Thrusters[Index].LocalPositionCm, Force); }
        }
    }
}

void UBTBSimulationSubsystem::StepFixed(float DeltaTime, bool bAudit)
{
    // Preserve queued events for the audit before Activation.Step consumes them.
    if (bAudit)
    {
        for (int32 Slot = 0; Slot < Units.Num(); ++Slot)
        {
            PreStepWakeMasks[Slot] = Activation.GetPendingWakeMask(Slot);
        }
    }
    for (int32 Slot = 0; Slot < Units.Num(); ++Slot)
    {
        if (Units[Slot].Serial != 0)
        {
            const FUnitInput& Input = Units[Slot].Input;
            ActivationInputs[Slot] = Input.Activation;
            ActivationInputs[Slot].bHasPendingOrders |= Input.bHoverRequested ||
                Input.bGuidedLiftRequested || Units[Slot].ExternalRequestCount > 0 ||
                Units[Slot].Output.HoverForces.ContainsByPredicate([](float Force) { return Force > 0.0f; });
        }
    }
    Activation.Step(ActivationInputs, DeltaTime);

    for (int32 Slot = 0; Slot < Units.Num(); ++Slot)
    {
        FUnit& Unit = Units[Slot];
        if (Unit.Serial == 0)
        {
            continue;
        }
        const EUnitState Previous = Unit.Output.State;
        Unit.Output.State = Activation.GetState(Slot);
        if (Unit.Output.State != EUnitState::Active)
        {
            if (Previous == EUnitState::Active)
            {
                SuspendUnit(Unit);
            }
            continue;
        }

        RefreshHoverRequests(Unit);
        if (Unit.bPowerDirty)
        {
            Unit.PowerNetwork.Rebuild(Unit.PowerNodes);
            Unit.bPowerDirty = false;
            ++PowerRebuildCount;
        }
        if (!Unit.Thrusters.IsEmpty())
        {
            StepHover(Unit, DeltaTime);
        }
    }
    ++StepCount;
    if (bAudit)
    {
        RunWakeAudit();
        PublishStats();
    }
}

void UBTBSimulationSubsystem::RefreshHoverRequests(FUnit& Unit)
{
    for (TConstSetBitIterator<> It(Unit.HoverOwnedRequests); It; ++It)
    {
        FPowerNode& Node = Unit.PowerNodes[It.GetIndex()];
        const bool bRequested = Unit.Input.bGuidedLiftRequested
            ? It.GetIndex() != Unit.HoverControllerNode :
            Unit.HoverControllerNode != INDEX_NONE && Unit.Input.bHoverRequested;
        if (Node.bWorkRequested != bRequested)
        {
            Node.bWorkRequested = bRequested;
            Unit.bPowerDirty = true;
        }
    }
}

void UBTBSimulationSubsystem::StepHover(FUnit& Unit, float DeltaTime)
{
    const FUnitInput& Input = Unit.Input;
    const FPowerNodeState& Controller = Unit.PowerNetwork.GetState(Unit.HoverControllerNode);
    const bool bCanHover = Input.bHoverRequested && !Input.bGuidedLiftRequested &&
        Controller.bWorking && Input.MassKg > 0.0f;
    if (!bCanHover)
    {
        // Controller shutdown removes the target, not the residual force. Do not write angular
        // stabilization without power, but allow every mounted thruster to spool down physically.
        Unit.HoverSolver.Reset();
        Unit.Output.bHoverPowered = false;
        for (int32 Index = 0; Index < Unit.Thrusters.Num(); ++Index)
        {
            const auto& Thruster = Unit.Thrusters[Index];
            float& Force = Unit.Output.HoverForces[Index];
            const auto& Supply = Unit.PowerNetwork.GetState(Thruster.PowerNodeIndex);
            const float Target = Input.bGuidedLiftRequested && Supply.bWorking
                ? Thruster.MaxForce * Supply.SupplyEfficiency * FMath::Clamp(Input.GuidedLiftFraction, 0.0f, 1.0f) : 0.0f;
            Force = StepThrustRateLimit(Force, Target, Thruster.MaxForceChangePerSecond, DeltaTime);
        }
        return;
    }
    Unit.Output.bHoverPowered = true;

    const FHoverSettings& Settings = Unit.HoverSettings;
    const FVector Up = Input.WorldRotation.GetUpVector();
    const FVector Forward = Input.WorldRotation.GetForwardVector();
    if (Input.ManualLift != 0)
    {
        Unit.HoverSolver.ResetHeight();
    }
    const auto Tilt = FHoverControlSolver::CalculateTilt(Up, Input.WorldAngularVelocityRadPerSec,
        Settings.MaximumTiltCos, Settings.TiltP, Settings.TiltD);

    // Rotate into world-relative axes for torque; translation cancels between thrusters and the COM.
    HoverScratch.Reset(Unit.Thrusters.Num());
    float TotalForce = 0.0f;
    float MaxLeverArmCm = 0.0f;
    for (const FHoverThrusterBinding& Thruster : Unit.Thrusters)
    {
        const FVector Arm = Thruster.LocalPositionCm - Input.LocalCenterOfMassCm;
        const bool bEnabled = Unit.PowerNodes[Thruster.PowerNodeIndex].bEnabled;
        HoverScratch.Add({Input.WorldRotation.RotateVector(Arm), Thruster.MaxForce, bEnabled});
        TotalForce += Thruster.MaxForce;
        MaxLeverArmCm = FMath::Max(MaxLeverArmCm, static_cast<float>(Arm.Length()));
    }
    float HoldForce = 0.0f;
    if (Input.ManualLift == 0)
    {
        if (Input.VerticalVelocityCmPerSec.IsSet())
        {
            HoldForce = Unit.HoverSolver.StepMeasuredHeight(Input.HeightErrorCm, *Input.VerticalVelocityCmPerSec,
                Input.MassKg, Input.GravityMagnitudeCmPerSecSquared, Settings.GravityCompensation,
                Settings.HeightP, Settings.HeightI, Settings.HeightD, TotalForce, DeltaTime);
        }
        else
        {
            HoldForce = Unit.HoverSolver.StepHeight(Input.HeightErrorCm, Settings.HeightP, Settings.HeightI,
                Settings.HeightD, DeltaTime) + FHoverControlSolver::CalculateGravityCompensation(Input.MassKg,
                Input.GravityMagnitudeCmPerSecSquared, Settings.GravityCompensation, FMath::Abs(Input.HeightErrorCm),
                Settings.HeightToleranceCm);
        }
    }
    AllocateHoverThrust(HoverScratch, FVector::ZeroVector, Up, TotalForce, MaxLeverArmCm,
        HoldForce, Tilt, Unit.DesiredForces);

    for (int32 Index = 0; Index < Unit.Thrusters.Num(); ++Index)
    {
        const FHoverThrusterBinding& Thruster = Unit.Thrusters[Index];
        const FPowerNodeState& Supply = Unit.PowerNetwork.GetState(Thruster.PowerNodeIndex);
        const float Requested = Input.ManualLift == 0 ? Unit.DesiredForces[Index] :
            (Input.ManualLift > 0 ? Thruster.MaxForce : 0.0f);
        const float Target = ScaleThrustByPower(Requested,
            Supply.bWorking ? Supply.SupplyEfficiency : 0.0f, Thruster.MaxForce);
        float& LastForce = Unit.Output.HoverForces[Index];
        LastForce = StepThrustRateLimit(LastForce, HoverScratch[Index].bActive ? Target : 0.0f,
            Thruster.MaxForceChangePerSecond, DeltaTime);
    }

    FVector Stabilized = Input.WorldAngularVelocityRadPerSec;
    FVector Correction;
    if (FHoverControlSolver::TryCalculateAngularVelocity(Input.WorldRotation, Up, Settings.RotationSmoothing,
        DeltaTime, Controller.SupplyEfficiency, Correction))
    {
        Stabilized = FMath::Lerp(Stabilized, Correction, 0.1);
    }
    Stabilized.Z = Unit.HoverSolver.StepHeading(Forward, Input.WorldAngularVelocityRadPerSec.Z,
        Settings.HeadingResponse, DeltaTime, Controller.SupplyEfficiency);
    Unit.Output.WorldAngularVelocityRadPerSec = Stabilized;

    if (Unit.Body)
    {
        Unit.Body->SetWorldAngularVelocity(Stabilized);
    }
}

void UBTBSimulationSubsystem::ClearHover(FUnit& Unit)
{
    Unit.HoverSolver.Reset();
    Unit.Output.bHoverPowered = false;
    Unit.Output.WorldAngularVelocityRadPerSec = FVector::ZeroVector;
    for (float& Force : Unit.Output.HoverForces)
    {
        Force = 0.0f;
    }
}

void UBTBSimulationSubsystem::SuspendUnit(FUnit& Unit)
{
    ClearHover(Unit);
    Unit.PowerNetwork.Clear();
    Unit.bPowerDirty = true;
}

void UBTBSimulationSubsystem::RunWakeAudit()
{
    ++WakeAuditCount;
    FWakeAudit::Verify(Activation, ActivationInputs, WakeViolations, PreStepWakeMasks);
    if (WakeViolations.IsEmpty())
    {
        return;
    }

    if (WakeAuditDirectory.IsEmpty())
    {
        WakeAuditDirectory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BTBWakeAudit"),
            FGuid::NewGuid().ToString(EGuidFormats::Digits));
        IFileManager::Get().MakeDirectory(*WakeAuditDirectory, true);
    }
    const FString Path = FPaths::Combine(WakeAuditDirectory, TEXT("wake.csv"));
    const bool bWritten = FWakeAudit::WriteCsv(Path, WakeViolations);
    ensureMsgf(false, TEXT("BTBWakeAudit found %d missed wakes at sim step %llu. Report %s: %s"),
        WakeViolations.Num(), StepCount, bWritten ? TEXT("written") : TEXT("write failed"), *Path);
}

void UBTBSimulationSubsystem::PublishStats()
{
    using namespace BTB::Diag;
    int32 Active = 0;
    int32 Sleeping = 0;
    int32 Static = 0;
    int32 HoverPowered = 0;
    for (int32 Slot = 0; Slot < Units.Num(); ++Slot)
    {
        if (Units[Slot].Serial == 0)
        {
            continue;
        }
        switch (Activation.GetState(Slot))
        {
        case EUnitState::Active:
            ++Active;
            break;
        case EUnitState::Sleeping:
            ++Sleeping;
            break;
        case EUnitState::Static:
            ++Static;
            break;
        }
        HoverPowered += Units[Slot].Output.bHoverPowered ? 1 : 0;
    }

    FStatChannel::SetInteger(EStat::Ships, static_cast<int64>(Activation.GetRegisteredCount()));
    FStatChannel::SetInteger(EStat::ActiveShips, static_cast<int64>(Active));
    FStatChannel::SetInteger(EStat::SleepingShips, static_cast<int64>(Sleeping));
    FStatChannel::SetInteger(EStat::StaticShips, static_cast<int64>(Static));
    FStatChannel::SetInteger(EStat::Steps, static_cast<int64>(StepCount));
    FStatChannel::SetNumber(EStat::DroppedMilliseconds, DroppedSeconds * 1000.0);
    FStatChannel::SetInteger(EStat::PowerRebuilds, static_cast<int64>(PowerRebuildCount));
    FStatChannel::SetInteger(EStat::HoverPoweredUnits, static_cast<int64>(HoverPowered));
    FStatChannel::Emit();
}
