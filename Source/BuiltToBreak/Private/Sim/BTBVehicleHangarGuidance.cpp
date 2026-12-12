// Applies the hangar autopilot command with the live vehicle's powered drive and lift budgets.
#include "Sim/BTBVehicle.h"

#include "Engine/World.h"
#include "Flight/HoverThrust.h"
#include "Sim/BTBHullBody.h"

void ABTBVehicle::SetHangarGuidance(const FVector& TargetCm, const FQuat& TargetRotation,
    float MaxSpeedCmPerSec, float MaxAccelerationCmPerSecSquared)
{
    if (!bHangarGuidance)
    {
        Propulsion.Reset();
        PropulsionCommand = {};
    }
    bHangarGuidance = true;
    HangarTargetCm = TargetCm;
    HangarTargetRotation = TargetRotation;
    RecoveryMaximumSpeedCmPerSec = MaxSpeedCmPerSec;
    RecoveryMaximumAccelerationCmPerSecSquared = MaxAccelerationCmPerSecSquared;
}

void ABTBVehicle::ClearHangarGuidance()
{
    bHangarGuidance = false;
    bHangarGuidancePowered = false;
    HangarLiftFraction = 0.0f;
}

void ABTBVehicle::StepHangarGuidance(UBTBSimulationSubsystem& Sim, float ElapsedSimSeconds)
{
    // Guided ships sit on the berth or island between stages. A sleeping Chaos body ignores the
    // guidance forces, which reads as a ship that never launches or never finishes docking.
    Hull->WakeAllRigidBodies();
    const double MaximumSpeed = FMath::Max(1.0, static_cast<double>(RecoveryMaximumSpeedCmPerSec));
    const double MaximumAcceleration = FMath::Max(1.0, static_cast<double>(RecoveryMaximumAccelerationCmPerSecSquared));
    constexpr double MaximumAngularSpeed = UE_PI / 3.0;
    const auto States = Sim.GetPowerStates(Unit);
    const auto GetEfficiency = [States](int32 Node)
    {
        return States.IsValidIndex(Node) && States[Node].bWorking ? States[Node].SupplyEfficiency : 0.0f;
    };
    double DriveForce = 0.0;
    double ResponseSeconds = 0.1;
    for (FPropulsionMount& Mount : PropulsionMounts)
    {
        Sim.SetLoadRequested(Unit, Mount.PowerNodeIndex, true);
        DriveForce += Mount.MaxForceKgCmPerSec2 * GetEfficiency(Mount.PowerNodeIndex);
        if (Mount.MaxForceChangePerSecond > 0.0f)
        {
            ResponseSeconds = FMath::Max(ResponseSeconds, 0.15 * Mount.MaxForceKgCmPerSec2 / Mount.MaxForceChangePerSecond);
        }
    }
    double LiftForce = 0.0;
    for (const auto& Mount : HoverThrusters)
    {
        LiftForce += Mount.MaxForce * GetEfficiency(Mount.PowerNodeIndex);
        if (Mount.MaxForceChangePerSecond > 0.0f)
        {
            ResponseSeconds = FMath::Max(ResponseSeconds, 0.15 * Mount.MaxForce / Mount.MaxForceChangePerSecond);
        }
    }

    const double Mass = FMath::Max(0.01, static_cast<double>(GetHullMassKg()));
    const double Gravity = Hull->IsGravityEnabled() ? -GetWorld()->GetGravityZ() : 0.0;
    const double DriveAcceleration = FMath::Min(MaximumAcceleration, DriveForce / Mass);
    const double LiftAcceleration = LiftForce / Mass;
    bHangarGuidancePowered = DriveAcceleration > 0.0 && LiftAcceleration >= Gravity;

    // A velocity servo designed for instantaneous force oscillates once thrust has inertia.
    // Match its approach/braking horizon to the slowest installed actuator.
    const FVector Offset = HangarTargetCm - Hull->GetComponentLocation();
    const double Distance = Offset.Size();
    const double Speed = FMath::Min3(MaximumSpeed, FMath::Sqrt(2.0 * DriveAcceleration * Distance), Distance / (2.0 * ResponseSeconds));
    const FVector Velocity = Hull->GetPhysicsLinearVelocity();
    const FVector Requested = (Offset.GetSafeNormal() * Speed - Velocity) /
        ResponseSeconds + Velocity * Hull->GetLinearDamping();
    const FVector Drive = (Gravity > 0.0 ? FVector(Requested.X, Requested.Y, 0.0) : Requested)
        .GetClampedToMaxSize(DriveAcceleration);
    const double Lift = Gravity > 0.0 ? FMath::Clamp(Requested.Z + Gravity, 0.0, LiftAcceleration) : 0.0;
    const FQuat HullRotation = Hull->GetComponentQuat();
    const FVector LocalDrive = HullRotation.UnrotateVector(Drive.GetSafeNormal());
    const FVector LocalWorldUp = HullRotation.UnrotateVector(FVector::UpVector);
    const float DriveFraction = DriveForce > 0.0 ? static_cast<float>(Drive.Size() * Mass / DriveForce) : 0.0f;
    FVector WorldDriveForce = FVector::ZeroVector;
    for (FPropulsionMount& Mount : PropulsionMounts)
    {
        const bool bMain = Mount.Kind == BTB::Flight::EThrusterKind::Main;
        const bool bAligned = bMain || StepUniversalNozzle(Mount, LocalDrive, LocalWorldUp, ElapsedSimSeconds);
        const float TargetForce = bAligned
            ? Mount.MaxForceKgCmPerSec2 * GetEfficiency(Mount.PowerNodeIndex) * DriveFraction : 0.0f;
        Mount.CurrentForceKgCmPerSec2 = BTB::Flight::StepThrustRateLimit(Mount.CurrentForceKgCmPerSec2,
            TargetForce, Mount.MaxForceChangePerSecond, ElapsedSimSeconds);
        // Guidance applies a central force to avoid disturbing the docking attitude with mount torques.
        WorldDriveForce += (bMain ? Drive.GetSafeNormal() : HullRotation.RotateVector(Mount.LocalForceAxis))
            * Mount.CurrentForceKgCmPerSec2;
    }
    // The fixed-step hover path owns lift inertia in both guided and manual flight.
    double ActualLift = 0.0;
    if (const auto* Output = Sim.FindOutput(Unit))
    {
        for (const float Force : Output->HoverForces)
        {
            ActualLift += Force;
        }
    }
    Hull->AddForce(WorldDriveForce + FVector::UpVector * ActualLift);
    HangarLiftFraction = LiftAcceleration > 0.0 ? static_cast<float>(Lift / LiftAcceleration) : 0.0f;

    if (DriveAcceleration > 0.0)
    {
        FQuat Error = HangarTargetRotation * Hull->GetComponentQuat().Inverse();
        Error.EnforceShortestArcWith(FQuat::Identity);
        FVector Axis;
        double Angle;
        Error.ToAxisAndAngle(Axis, Angle);
        const FVector TargetAngularVelocity = Axis * FMath::Min(Angle * 3.0, MaximumAngularSpeed);
        const FVector AngularVelocity = Hull->GetPhysicsAngularVelocityInRadians();
        Hull->AddTorqueInRadians(((TargetAngularVelocity - AngularVelocity) * 4.0 +
            AngularVelocity * Hull->GetAngularDamping()).GetClampedToMaxSize(4.0), NAME_None, true);
    }
}
