// Advances one defender's return through the assigned hangar before allowing fleet settlement.
#include "Siege/BTBSiegeStage.h"

#include "Siege/Hangars/BTBSiegeHangar.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"

bool ABTBSiegeStage::GuideDefenderToDock(FHangarBay& Bay, float DeltaSeconds)
{
    ABTBVehicle& Ship = *Bay.Defender.Get();
    UBTBHullBody& Hull = *Ship.GetHull();
    Bay.RecoveryElapsedSeconds += DeltaSeconds;
    if (!Hull.IsSimulatingPhysics())
    {
        Hull.SetSimulatePhysics(true);
    }
    Bay.RecoveryDisabledSeconds = Ship.HasPoweredHangarGuidance() ? 0.0 : Bay.RecoveryDisabledSeconds + DeltaSeconds;
    if (Bay.RecoveryElapsedSeconds >= RecoveryTimeoutSeconds ||
        Bay.RecoveryDisabledSeconds >= RecoveryDisabledGraceSeconds)
    {
        MarkMilestone(FString::Printf(TEXT("Recovery aborted in %s: %s"), *Bay.Placement.Id,
            Bay.RecoveryElapsedSeconds >= RecoveryTimeoutSeconds ? TEXT("navigation timeout") :
            TEXT("insufficient powered propulsion or lift")));
        Ship.ClearHangarGuidance();
        Ship.Destroy();
        Bay.Defender.Reset();
        Bay.RouteLeg = 0;
        return true;
    }

    const FQuat DockRotation = Bay.Dock.GetRotation();
    FVector TargetCm = GetServiceWaypoint(Bay, true);
    if (!Bay.Hangar->IsDoorOpen())
    {
        TargetCm = Ship.GetActorLocation();
    }
    else
    {
        const bool bEnteringNext = Bay.RouteLeg == 2;
        const bool bFinal = Bay.RouteLeg <= 1;
        const double PositionTolerance = bEnteringNext ? 5.0 : bFinal ? 15.0 : 60.0;
        const double SpeedLimit = bEnteringNext ? 15.0 : bFinal ? 30.0 : 100.0;
        const double AngleLimit = FMath::DegreesToRadians(bEnteringNext || bFinal ? 0.5 : 4.0);
        if (FVector::DistSquared(Ship.GetActorLocation(), TargetCm) <= FMath::Square(PositionTolerance) &&
            Hull.GetPhysicsLinearVelocity().SizeSquared() < FMath::Square(SpeedLimit) &&
            Ship.GetActorQuat().AngularDistance(DockRotation) < AngleLimit)
        {
            if (bFinal)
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
            --Bay.RouteLeg;
            TargetCm = GetServiceWaypoint(Bay, true);
        }
    }
    Ship.SetHangarGuidance(TargetCm, DockRotation, RecoveryMaxSpeedCmPerSec, RecoveryMaxAccelerationCmPerSecSquared);
    return false;
}
