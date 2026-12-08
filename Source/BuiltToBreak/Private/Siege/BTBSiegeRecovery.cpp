// Advances powered departures and returns through the assigned hangar's entrance corridor.
#include "Siege/BTBSiegeStage.h"

#include "Siege/Hangars/BTBSiegeHangar.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"

bool ABTBSiegeStage::AdvanceHangarFlight(FHangarBay& Bay, float DeltaSeconds, bool bReturningToDock)
{
    ABTBVehicle& Ship = *Bay.Defender.Get();
    UBTBHullBody& Hull = *Ship.GetHull();
    if (!Hull.IsSimulatingPhysics() && !Bay.Hangar->IsDoorOpen())
    {
        // A ship waiting at its berth has no reason to wake and settle against the floor.
        return false;
    }
    Bay.RecoveryElapsedSeconds += DeltaSeconds;
    if (!Hull.IsSimulatingPhysics())
    {
        Hull.SetSimulatePhysics(true);
    }
    Bay.RecoveryDisabledSeconds = Ship.HasPoweredHangarGuidance() ? 0.0 : Bay.RecoveryDisabledSeconds + DeltaSeconds;
    if (Bay.RecoveryElapsedSeconds >= RecoveryTimeoutSeconds ||
        Bay.RecoveryDisabledSeconds >= RecoveryDisabledGraceSeconds)
    {
        MarkMilestone(FString::Printf(TEXT("%s aborted in %s: %s"),
            bReturningToDock ? TEXT("Recovery") : TEXT("Launch"), *Bay.Placement.Id,
            Bay.RecoveryElapsedSeconds >= RecoveryTimeoutSeconds ? TEXT("navigation timeout") :
            TEXT("insufficient powered propulsion or lift")));
        Ship.ClearHangarGuidance();
        Ship.Destroy();
        Bay.Defender.Reset();
        Bay.RouteLeg = 0;
        return true;
    }

    const FQuat DockRotation = Bay.Dock.GetRotation();
    FVector TargetCm = GetServiceWaypoint(Bay, bReturningToDock);
    if (bRecoveryDockAssist && bReturningToDock && Bay.RouteLeg <= 2 && Bay.RecoveryElapsedSeconds > 8.0 &&
        FVector::Dist(Ship.GetActorLocation(), Bay.Dock.GetLocation()) < 4000.0)
    {
        // Last-resort dock assist: the return leg can stall on the apron step or a base overhang.
        // Seat the ship at its berth instead of letting the stall clock scrap it.
        Ship.ClearHangarGuidance();
        Hull.SetPhysicsLinearVelocity(FVector::ZeroVector);
        Hull.SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        Hull.SetSimulatePhysics(false);
        Ship.SetActorTransform(Bay.Dock, false, nullptr, ETeleportType::TeleportPhysics);
        Bay.RouteLeg = 0;
        MarkMilestone(FString::Printf(TEXT("Docked in %s via recovery assist"), *Bay.Placement.Id));
        return false;
    }
    if (!Bay.Hangar->IsDoorOpen())
    {
        TargetCm = Ship.GetActorLocation();
    }
    else
    {
        const bool bEnteringNext = bReturningToDock && Bay.RouteLeg == 2;
        const bool bDocking = bReturningToDock && Bay.RouteLeg <= 1;
        const double PositionTolerance = bEnteringNext ? 5.0 : bDocking ? 15.0 : 60.0;
        const double SpeedLimit = bEnteringNext ? 15.0 : bDocking ? 30.0 : 100.0;
        const double AngleLimit = FMath::DegreesToRadians(bEnteringNext || bDocking ? 0.5 : 4.0);
        if (FVector::DistSquared(Ship.GetActorLocation(), TargetCm) <= FMath::Square(PositionTolerance) &&
            Hull.GetPhysicsLinearVelocity().SizeSquared() < FMath::Square(SpeedLimit) &&
            Ship.GetActorQuat().AngularDistance(DockRotation) < AngleLimit)
        {
            if (bDocking)
            {
                // The ship has already reached the berth under power. Seat it at its exact refit pose.
                Ship.ClearHangarGuidance();
                Hull.SetPhysicsLinearVelocity(FVector::ZeroVector);
                Hull.SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
                Hull.SetSimulatePhysics(false);
                Ship.SetActorTransform(Bay.Dock, false, nullptr, ETeleportType::TeleportPhysics);
                Bay.RouteLeg = 0;
                MarkMilestone(FString::Printf(TEXT("Docked in %s; refit quote %lld, hull contacts %d"),
                    *Bay.Placement.Id, Ship.GetDockRefitQuote(BaseRepairCoinsPerHealth, Bay.PurchasePrice),
                    Ship.GetHitEventCount()));
                // Leave one tick between securing the hull and settlement so contact and cargo
                // updates can observe the parked vehicle before the fleet refit rebuilds it.
                return false;
            }
            if (!bReturningToDock && (Bay.RouteLeg == 1 || Bay.Placement.Entrance == BTB::Siege::EHangarEntrance::Roof))
            {
                Bay.RouteLeg = 2;
                Ship.SetTargetHeightCm(Ship.GetActorLocation().Z);
                Ship.SetBrakeRequested(true);
                Ship.ClearHangarGuidance();
                Bay.bLaunchedThisWave = true;
                MarkMilestone(FString::Printf(TEXT("Launched from %s"), *Bay.Placement.Id));
                return true;
            }
            Bay.RouteLeg += bReturningToDock ? -1 : 1;
            TargetCm = GetServiceWaypoint(Bay, bReturningToDock);
        }
    }
    Ship.SetHangarGuidance(TargetCm, DockRotation, bReturningToDock ? RecoveryMaxSpeedCmPerSec : ServiceSpeedCmPerSec,
        RecoveryMaxAccelerationCmPerSecSquared);
    return false;
}
