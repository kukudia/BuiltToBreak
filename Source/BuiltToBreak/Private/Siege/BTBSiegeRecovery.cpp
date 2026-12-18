// Advances powered departures and returns through the assigned hangar's entrance corridor.
#include "Siege/BTBSiegeStage.h"

#include "Engine/World.h"
#include "Siege/BTBSiegeRecoveryRoute.h"
#include "Siege/Hangars/BTBSiegeHangar.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"

namespace
{
// Cruising lanes keep returning ships vertically separated while they converge on the base.
constexpr double RecoveryCruiseLayerSpacingCm = 1600.0;
// Airspace kept clear around another live bay's approach column so descents never cross cruise legs.
constexpr double RecoveryApproachColumnReserveCm = 2500.0;
constexpr double RecoveryApproachColumnTopCm = 200000.0;
// A previously planned leg is reserved as a corridor when later ships plan their own return.
constexpr double RecoveryPlannedLegMarginCm = 900.0;
// Replan when the hull has not moved 120 cm for three seconds; the phase clock stalls a ship after
// fifteen seconds without 200 cm of travel.
constexpr double RecoveryProgressDistanceCm = 120.0;
constexpr double RecoveryReplanAfterSeconds = 3.0;
constexpr double RecoveryReplanIntervalSeconds = 2.0;
constexpr double RecoveryNearTargetCm = 300.0;
}

FVector ABTBSiegeStage::GetBayEntranceOutward(const FHangarBay& Bay) const
{
    FVector Outward = (Bay.Approach - Bay.Dock.GetLocation()).GetSafeNormal();
    if (Outward.IsNearlyZero() && Bay.Hangar.IsValid())
    {
        Outward = Bay.Placement.Entrance == BTB::Siege::EHangarEntrance::Roof
            ? Bay.Hangar->GetActorUpVector() : Bay.Hangar->GetActorForwardVector();
    }
    return Outward;
}

void ABTBSiegeStage::ClearRecoveryRoute(FHangarBay& Bay)
{
    Bay.RecoveryRoute.Reset();
    Bay.RecoveryWaypoint = 0;
    Bay.RecoveryCruiseZ = 0.0;
    Bay.RecoveryProgressAnchor = FVector::ZeroVector;
    Bay.RecoveryProgressSeconds = 0.0;
    Bay.RecoveryReplanAt = 0.0;
}

void ABTBSiegeStage::BuildRecoveryTraffic(const FHangarBay& Bay, TArray<FBox>& OutHullBoxes,
    TArray<FBox>& OutReserved) const
{
    OutHullBoxes.Reset();
    OutReserved.Reset();
    for (const FHangarBay& Other : Bays)
    {
        if (&Other == &Bay || !Other.Hangar.IsValid())
        {
            continue;
        }
        const ABTBVehicle* OtherShip = Other.Defender.Get();
        const bool bOtherLive = OtherShip && !OtherShip->IsCockpitDestroyed();
        if (bOtherLive)
        {
            const FBox Hull = OtherShip->GetAssembly().BoundsCm.TransformBy(OtherShip->GetActorTransform());
            if (Hull.IsValid)
            {
                OutHullBoxes.Add(Hull);
            }
            if (!IsDefenderDocked(Other))
            {
                // Never cross another returning bay's descent column: it is both arriving traffic and
                // a vertical shaft the other ship cannot share while descending into its hangar.
                const FVector Approach = Other.Approach;
                OutReserved.Add(FBox(
                    FVector(Approach.X - RecoveryApproachColumnReserveCm, Approach.Y - RecoveryApproachColumnReserveCm,
                        Approach.Z - 500.0),
                    FVector(Approach.X + RecoveryApproachColumnReserveCm, Approach.Y + RecoveryApproachColumnReserveCm,
                        RecoveryApproachColumnTopCm)));
            }
        }
        // Routes planned earlier in this return are already committed; keep later ships off them.
        for (int32 Index = Other.RecoveryWaypoint; Index + 1 < Other.RecoveryRoute.Num(); ++Index)
        {
            FBox Segment(ForceInit);
            Segment += Other.RecoveryRoute[Index];
            Segment += Other.RecoveryRoute[Index + 1];
            OutReserved.Add(Segment.ExpandBy(RecoveryPlannedLegMarginCm));
        }
    }
}

bool ABTBSiegeStage::PlanReturnRoute(FHangarBay& Bay, double Now, bool bReplan)
{
    ABTBVehicle* Defender = Bay.Defender.Get();
    if (!Defender || !Bay.Hangar.IsValid())
    {
        return false;
    }
    BTB::Siege::FHangarRoutePlanInput Input;
    Input.World = GetWorld();
    Input.Ship = Defender;
    Input.Start = Defender->GetActorLocation();
    Input.Approach = Bay.Approach;
    Input.DockRotation = Bay.Dock.GetRotation();
    Input.EntranceOutward = GetBayEntranceOutward(Bay);
    Input.CruiseLayerOffsetCm = static_cast<double>(FMath::Max(0, Bay.RecoveryCruiseLayer)) *
        RecoveryCruiseLayerSpacingCm;
    BuildRecoveryTraffic(Bay, Input.TrafficHullBoxes, Input.ReservedAirspace);

    BTB::Siege::FHangarRoutePlan Plan;
    bool bPlanned = BTB::Siege::BuildHangarReturnRoute(Input, Plan);
    if (!bPlanned)
    {
        // Traffic moves. If only other ships block every lane, plan against static geometry and let
        // the progress watchdog replan once they have moved on.
        Input.TrafficHullBoxes.Reset();
        Input.ReservedAirspace.Reset();
        bPlanned = BTB::Siege::BuildHangarReturnRoute(Input, Plan);
    }
    if (!bPlanned || Plan.Waypoints.IsEmpty())
    {
        return false;
    }
    const bool bDirect = Plan.bDirect;
    const BTB::Siege::FHangarRoutePlan Diagnostics = Plan;
    ClearRecoveryRoute(Bay);
    Bay.RecoveryCruiseZ = Diagnostics.CruiseZ;
    Bay.RecoveryProgressAnchor = Input.Start;
    Bay.RecoveryReplanAt = Now + RecoveryReplanIntervalSeconds;
    ++Bay.RecoveryPlanCount;
    if (bDirect)
    {
        // The straight approach column itself was proven clear; keep the existing direct servo.
        Bay.RouteLeg = 2;
    }
    else
    {
        Bay.RecoveryRoute = MoveTemp(Plan.Waypoints);
        Bay.RecoveryWaypoint = 0;
        Bay.RouteLeg = 4;
    }
    UE_LOG(LogTemp, Display,
        TEXT("BTBSiegeStage: Recovery route %s: %d waypoints, cruise %.0f cm%s%s%s%s%s"),
        *Bay.Placement.Id, Bay.RecoveryRoute.Num(), Bay.RecoveryCruiseZ,
        Diagnostics.bUsedEscape ? TEXT(" escape") : TEXT(""), Diagnostics.bUsedDetour ? TEXT(" detour") : TEXT(""),
        Diagnostics.bUsedGate ? TEXT(" gate") : TEXT(""), Diagnostics.bUsedFallbackPath ? TEXT(" path") : TEXT(""),
        bReplan ? TEXT(" replan") : TEXT(""));
    return true;
}

void ABTBSiegeStage::BuildFallbackReturnRoute(FHangarBay& Bay, ABTBVehicle& Defender, double Now)
{
    // Legacy straight-line cruise over the bay's own roof. Kept only as a last resort when no swept
    // route can be proven; the progress watchdog keeps retrying the swept planner.
    const FVector Position = Defender.GetActorLocation();
    const FVector Dimensions(Bay.Placement.Size.ToDesignGrid());
    const ABTBSiegeHangar* Hangar = Bay.Hangar.Get();
    const FBox HullBounds = Defender.GetComponentsBoundingBox(true);
    const double RoofZ = Hangar ? Hangar->GetActorLocation().Z + Dimensions.Z * 50.0 : Bay.Approach.Z;
    const double CruiseZ = FMath::Max3(Position.Z, Bay.Approach.Z,
        RoofZ + FMath::Max(0.0, HullBounds.IsValid ? Position.Z - HullBounds.Min.Z : 0.0) + 400.0);
    ClearRecoveryRoute(Bay);
    Bay.RecoveryCruiseZ = CruiseZ;
    Bay.RecoveryRoute.Add(FVector(Position.X, Position.Y, CruiseZ));
    Bay.RecoveryRoute.Add(FVector(Bay.Approach.X, Bay.Approach.Y, CruiseZ));
    Bay.RecoveryRoute.Add(Bay.Approach);
    Bay.RecoveryWaypoint = 0;
    Bay.RecoveryProgressAnchor = Position;
    Bay.RecoveryReplanAt = Now + RecoveryReplanIntervalSeconds;
    Bay.RouteLeg = 4;
    UE_LOG(LogTemp, Warning, TEXT("BTBSiegeStage: Recovery route %s fell back to a straight cruise at %.0f cm"),
        *Bay.Placement.Id, CruiseZ);
}

void ABTBSiegeStage::ForceLaunchForSmoke()
{
    for (FHangarBay& Bay : Bays)
    {
        ABTBVehicle* Ship = Bay.Defender.Get();
        if (!Ship || !Bay.Hangar.IsValid() || Bay.RouteLeg >= 2)
        {
            continue;
        }
        const bool bRoof = Bay.Placement.Entrance == BTB::Siege::EHangarEntrance::Roof;
        const FVector Station = Bay.Approach + FVector(0.0, 0.0, bRoof ? 0.0 : 1400.0);
        Ship->ClearHangarGuidance();
        if (UBTBHullBody* Hull = Ship->GetHull())
        {
            Hull->SetPhysicsLinearVelocity(FVector::ZeroVector);
            Hull->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
            Hull->SetSimulatePhysics(false);
        }
        Ship->SetActorTransform(FTransform(Bay.Dock.GetRotation(), Station), false, nullptr,
            ETeleportType::TeleportPhysics);
        if (UBTBHullBody* Hull = Ship->GetHull())
        {
            Hull->SetSimulatePhysics(true);
        }
        Ship->SetTargetHeightCm(Station.Z);
        Ship->SetBrakeRequested(true);
        Bay.Hangar->AdvanceDoor(1.0f, true);
        Bay.RouteLeg = 2;
        ClearRecoveryRoute(Bay);
        Bay.bLaunchedThisWave = true;
        MarkMilestone(FString::Printf(TEXT("Launched from %s (smoke placement)"), *Bay.Placement.Id));
    }
}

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
        ClearRecoveryRoute(Bay);
        return true;
    }

    const FQuat DockRotation = Bay.Dock.GetRotation();
    const double Now = NowSeconds();
    const FVector ShipLocation = Ship.GetActorLocation();
    if (bReturningToDock && Bay.RouteLeg == 4 && !Bay.RecoveryRoute.IsValidIndex(Bay.RecoveryWaypoint))
    {
        // Only a handoff or cleared bay leaves an empty route; continue on the approach leg.
        Bay.RouteLeg = 2;
    }

    if (bRecoveryDockAssist && bReturningToDock && Bay.RouteLeg <= 2 && Bay.RecoveryElapsedSeconds > 8.0 &&
        FVector::Dist(ShipLocation, Bay.Dock.GetLocation()) < 4000.0)
    {
        // Last-resort dock assist: the return leg can stall on the apron step or a base overhang.
        // Seat the ship at its berth instead of letting the stall clock scrap it.
        Ship.ClearHangarGuidance();
        Hull.SetPhysicsLinearVelocity(FVector::ZeroVector);
        Hull.SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        Hull.SetSimulatePhysics(false);
        Ship.SetActorTransform(Bay.Dock, false, nullptr, ETeleportType::TeleportPhysics);
        Bay.RouteLeg = 0;
        ClearRecoveryRoute(Bay);
        MarkMilestone(FString::Printf(TEXT("Docked in %s via recovery assist"), *Bay.Placement.Id));
        return false;
    }

    // Watchdog: the phase clock scraps a returning ship after fifteen seconds without 200 cm of
    // travel. Replan the cruise/approach as soon as the hull stops making headway.
    if (bReturningToDock && Bay.Hangar->IsDoorOpen())
    {
        const bool bRouteCruise = Bay.RouteLeg == 4 && Bay.RecoveryRoute.IsValidIndex(Bay.RecoveryWaypoint);
        const FVector CurrentTarget = GetServiceWaypoint(Bay, true);
        double NearTargetCm = RecoveryNearTargetCm;
        if (bRouteCruise && Bay.RecoveryWaypoint == Bay.RecoveryRoute.Num() - 1)
        {
            // The final approach handoff tolerates 150 cm; do not chase alignment inside it.
            NearTargetCm = 180.0;
        }
        else if (Bay.RouteLeg == 2)
        {
            // Leg two is the tight approach servo; only a hull still away from the column can be stuck.
            NearTargetCm = 160.0;
        }
        const bool bFarFromTarget = FVector::Dist(ShipLocation, CurrentTarget) > NearTargetCm;
        const bool bTraveling = bRouteCruise ||
            (Bay.RouteLeg == 2 && FVector::Dist2D(ShipLocation, Bay.Approach) > 250.0);
        if (bTraveling && bFarFromTarget)
        {
            if (FVector::DistSquared(ShipLocation, Bay.RecoveryProgressAnchor) >
                FMath::Square(RecoveryProgressDistanceCm))
            {
                Bay.RecoveryProgressAnchor = ShipLocation;
                Bay.RecoveryProgressSeconds = 0.0;
            }
            else
            {
                Bay.RecoveryProgressSeconds += DeltaSeconds;
            }
            if (Bay.RecoveryProgressSeconds >= RecoveryReplanAfterSeconds && Now >= Bay.RecoveryReplanAt)
            {
                Bay.RecoveryReplanAt = Now + RecoveryReplanIntervalSeconds;
                if (PlanReturnRoute(Bay, Now, true))
                {
                    Bay.RecoveryProgressAnchor = ShipLocation;
                    Bay.RecoveryProgressSeconds = 0.0;
                }
                else
                {
                    // Keep the old route and retry after the throttle interval.
                    Bay.RecoveryProgressSeconds = 1.0;
                }
            }
        }
        else
        {
            Bay.RecoveryProgressAnchor = ShipLocation;
            Bay.RecoveryProgressSeconds = 0.0;
        }
    }

    FVector TargetCm = GetServiceWaypoint(Bay, bReturningToDock);
    if (!Bay.Hangar->IsDoorOpen())
    {
        TargetCm = ShipLocation;
    }
    else
    {
        const bool bRouteLeg = bReturningToDock && Bay.RouteLeg == 4 &&
            Bay.RecoveryRoute.IsValidIndex(Bay.RecoveryWaypoint);
        const bool bLastRouteWaypoint = bRouteLeg && Bay.RecoveryWaypoint == Bay.RecoveryRoute.Num() - 1;
        const bool bEnteringNext = bReturningToDock && !bRouteLeg && Bay.RouteLeg == 2;
        const bool bDocking = bReturningToDock && !bRouteLeg && Bay.RouteLeg <= 1;
        double PositionTolerance;
        double SpeedLimit;
        double AngleLimit;
        if (bRouteLeg)
        {
            // Intermediate waypoints only need to be reached; the approach column keeps the tight servo.
            PositionTolerance = bLastRouteWaypoint ? 150.0 : 100.0;
            SpeedLimit = bLastRouteWaypoint ? 120.0 : 100.0;
            AngleLimit = FMath::DegreesToRadians(bLastRouteWaypoint ? 8.0 : 6.0);
        }
        else
        {
            // V5: 25k-module bases lower the frame rate, so the servo can settle a few centimetres
            // off the approach column / berth. The old 5 cm + 0.5 deg handoff never fired (8 cm low,
            // stalled 29 s, scrapped); 25 cm + 2 deg still seats the ship under power without assist.
            PositionTolerance = bEnteringNext ? 25.0 : bDocking ? 20.0 : 60.0;
            SpeedLimit = bEnteringNext ? 30.0 : bDocking ? 30.0 : 100.0;
            AngleLimit = FMath::DegreesToRadians(bEnteringNext || bDocking ? 2.0 : 4.0);
        }
        if (FVector::DistSquared(ShipLocation, TargetCm) <= FMath::Square(PositionTolerance) &&
            Hull.GetPhysicsLinearVelocity().SizeSquared() < FMath::Square(SpeedLimit) &&
            Ship.GetActorQuat().AngularDistance(DockRotation) < AngleLimit)
        {
            if (bRouteLeg)
            {
                if (!bLastRouteWaypoint)
                {
                    ++Bay.RecoveryWaypoint;
                    Bay.RecoveryProgressAnchor = ShipLocation;
                    Bay.RecoveryProgressSeconds = 0.0;
                    TargetCm = GetServiceWaypoint(Bay, true);
                }
                else
                {
                    // Hand the approach column over to the existing Approach -> Dock corridor servo.
                    Bay.RouteLeg = 2;
                    Bay.RecoveryRoute.Reset();
                    Bay.RecoveryWaypoint = 0;
                    Bay.RecoveryProgressAnchor = ShipLocation;
                    Bay.RecoveryProgressSeconds = 0.0;
                    TargetCm = GetServiceWaypoint(Bay, true);
                }
            }
            else if (bDocking)
            {
                // The ship has already reached the berth under power. Seat it at its exact refit pose.
                Ship.ClearHangarGuidance();
                Hull.SetPhysicsLinearVelocity(FVector::ZeroVector);
                Hull.SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
                Hull.SetSimulatePhysics(false);
                Ship.SetActorTransform(Bay.Dock, false, nullptr, ETeleportType::TeleportPhysics);
                Bay.RouteLeg = 0;
                ClearRecoveryRoute(Bay);
                MarkMilestone(FString::Printf(TEXT("Docked in %s; refit quote %lld, hull contacts %d"),
                    *Bay.Placement.Id, Ship.GetDockRefitQuote(BaseRepairCoinsPerHealth, Bay.PurchasePrice),
                    Ship.GetHitEventCount()));
                // Leave one tick between securing the hull and settlement so contact and cargo
                // updates can observe the parked vehicle before the fleet refit rebuilds it.
                return false;
            }
            else if (!bReturningToDock && (Bay.RouteLeg == 1 || Bay.Placement.Entrance == BTB::Siege::EHangarEntrance::Roof))
            {
                Bay.RouteLeg = 2;
                Ship.SetTargetHeightCm(Ship.GetActorLocation().Z);
                Ship.SetBrakeRequested(true);
                Ship.ClearHangarGuidance();
                ClearRecoveryRoute(Bay);
                Bay.bLaunchedThisWave = true;
                MarkMilestone(FString::Printf(TEXT("Launched from %s"), *Bay.Placement.Id));
                return true;
            }
            else
            {
                Bay.RouteLeg += bReturningToDock ? -1 : 1;
                TargetCm = GetServiceWaypoint(Bay, bReturningToDock);
            }
        }
    }
    if (bReturningToDock && Bay.RouteLeg == 1 && Bay.Hangar->IsDoorOpen() &&
        Bay.Placement.Entrance != BTB::Siege::EHangarEntrance::Roof)
    {
        // The dock pose rests on the floor. Cross the apron above its lip, then descend
        // inside the berth. Leave room for tall designs and for the final attitude correction.
        const double Headroom = Bay.Placement.Size.InnerSizeM().Y * 100.0 -
            Ship.GetAssembly().BoundsCm.GetSize().Z;
        const double Clearance = FMath::Clamp(Headroom * 0.45, 0.0, 220.0);
        const double Distance = FVector::Dist2D(ShipLocation, Bay.Dock.GetLocation());
        TargetCm.Z += Clearance * FMath::Clamp((Distance - 50.0) / 500.0, 0.0, 1.0);
    }
    Ship.SetHangarGuidance(TargetCm, DockRotation, bReturningToDock ? RecoveryMaxSpeedCmPerSec : ServiceSpeedCmPerSec,
        RecoveryMaxAccelerationCmPerSecSquared);
    return false;
}

#if WITH_DEV_AUTOMATION_TESTS
FVector ABTBSiegeStage::GetBayDockForTest(int32 Slot) const
{
    return Bays.IsValidIndex(Slot) ? Bays[Slot].Dock.GetLocation() : FVector::ZeroVector;
}

FVector ABTBSiegeStage::GetBayApproachForTest(int32 Slot) const
{
    return Bays.IsValidIndex(Slot) ? Bays[Slot].Approach : FVector::ZeroVector;
}

FVector ABTBSiegeStage::GetBayOutwardForTest(int32 Slot) const
{
    return Bays.IsValidIndex(Slot) ? GetBayEntranceOutward(Bays[Slot]) : FVector::ZeroVector;
}

bool ABTBSiegeStage::IsBayRoofEntranceForTest(int32 Slot) const
{
    return Bays.IsValidIndex(Slot) && Bays[Slot].Placement.Entrance == BTB::Siege::EHangarEntrance::Roof;
}

int32 ABTBSiegeStage::GetBayRouteLegForTest(int32 Slot) const
{
    return Bays.IsValidIndex(Slot) ? Bays[Slot].RouteLeg : INDEX_NONE;
}

double ABTBSiegeStage::GetBayCruiseZForTest(int32 Slot) const
{
    return Bays.IsValidIndex(Slot) ? Bays[Slot].RecoveryCruiseZ : 0.0;
}

double ABTBSiegeStage::GetBayHangarRoofZForTest(int32 Slot) const
{
    if (!Bays.IsValidIndex(Slot) || !Bays[Slot].Hangar.IsValid())
    {
        return 0.0;
    }
    // Legacy recovery raised its cruise above the bay's own roof only; fixtures use this to place
    // blockers above that old cruise height.
    return Bays[Slot].Hangar->GetActorLocation().Z +
        static_cast<double>(Bays[Slot].Placement.Size.ToDesignGrid().Z) * 50.0;
}

int32 ABTBSiegeStage::GetBayRecoveryPlanCountForTest(int32 Slot) const
{
    return Bays.IsValidIndex(Slot) ? Bays[Slot].RecoveryPlanCount : 0;
}

TArray<FVector> ABTBSiegeStage::GetBayRouteForTest(int32 Slot) const
{
    return Bays.IsValidIndex(Slot) ? Bays[Slot].RecoveryRoute : TArray<FVector>();
}

ABTBVehicle* ABTBSiegeStage::GetBayDefenderForTest(int32 Slot) const
{
    return Bays.IsValidIndex(Slot) ? Bays[Slot].Defender.Get() : nullptr;
}

bool ABTBSiegeStage::TeleportDefenderForTest(int32 Slot, const FVector& Location)
{
    if (!Bays.IsValidIndex(Slot) || !Bays[Slot].Defender.IsValid())
    {
        return false;
    }
    ABTBVehicle* Defender = Bays[Slot].Defender.Get();
    Defender->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
    if (UBTBHullBody* Hull = Defender->GetHull(); Hull && Hull->IsSimulatingPhysics())
    {
        Hull->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Hull->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
    }
    Defender->SetTargetHeightCm(Location.Z);
    Defender->SetHoverRequested(true);
    return true;
}
#endif
