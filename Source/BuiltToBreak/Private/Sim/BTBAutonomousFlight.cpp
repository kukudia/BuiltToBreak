// Adapts world geometry and bounded flight routes to the existing powered vehicle commands.
#include "Sim/BTBVehicle.h"

#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Navigation/FleetAvoidanceSubsystem.h"
#include "Navigation/LocalFlightPath.h"
#include "Sim/FleetPilot.h"
#include "Sim/BTBHullBody.h"

namespace
{
constexpr double HullClearanceCm = 75.0;
constexpr double HeightToleranceCm = 55.0;
constexpr double WaypointToleranceCm = 100.0;
constexpr double RetryIntervalSeconds = 2.0;
constexpr double MaxRouteSpeedCmPerSec = 600.0;
constexpr double SensorIntervalSeconds = 0.5;
constexpr int32 MaxSensorHits = 8192;
}

void ABTBVehicle::ApplyAutonomousFlight(const BTB::AI::FFleetUnitView& View, const AActor* TaskTarget)
{
    using BTB::Nav::FLocalFlightPath;
    const auto Tactical = BTB::AI::FFleetPilot::Evaluate(View);
    if (!Hull || !GetWorld() || !Body.BoundsCm.IsValid)
    {
        ApplyInputFrame(Tactical.Frame, Tactical.ViewYawDegrees);
        return;
    }

    const FVector Start = Hull->GetComponentLocation();
    const FVector Velocity = Hull->GetPhysicsLinearVelocity();
    if (!AutonomousCruiseHeight.IsSet())
    {
        AutonomousCruiseHeight = GetTargetHeightCm();
    }

    // A yaw-independent envelope prevents a turn from putting a wing outside the checked path.
    const FBox& Bounds = Body.BoundsCm;
    const double X = FMath::Max(FMath::Abs(Bounds.Min.X), FMath::Abs(Bounds.Max.X));
    const double Y = FMath::Max(FMath::Abs(Bounds.Min.Y), FMath::Abs(Bounds.Max.Y));
    const double HorizontalRadius = FMath::Sqrt(X * X + Y * Y) + HullClearanceCm;
    const double Top = Bounds.Max.Z;
    const double Bottom = Bounds.Min.Z;
    const FVector CenterOffset(0, 0, (Top + Bottom) * 0.5);
    const FCollisionShape Box = FCollisionShape::MakeBox(FVector(HorizontalRadius, HorizontalRadius,
        FMath::Max(1.0, (Top - Bottom) * 0.5) + HullClearanceCm));
    FCollisionObjectQueryParams Types(ECC_WorldStatic);
    Types.AddObjectTypesToQuery(ECC_WorldDynamic);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBAutonomousFlight), false, this);
    const auto BlocksFlight = [&](const UPrimitiveComponent* Component)
    {
        return Component && !Component->IsSimulatingPhysics() && !Cast<ABTBVehicle>(Component->GetOwner()) &&
            Component->GetCollisionResponseToChannel(Hull->GetCollisionObjectType()) == ECR_Block;
    };
    TArray<FHitResult> Hits;
    const auto Clear = [&](const FVector& From, const FVector& To)
    {
        if (From.Equals(To, 0.1))
        {
            return true;
        }
        Hits.Reset();
        GetWorld()->SweepMultiByObjectType(Hits, From + CenterOffset, To + CenterOffset,
            FQuat::Identity, Types, Box, Query);
        for (const FHitResult& Hit : Hits)
        {
            const UPrimitiveComponent* Component = Hit.GetComponent();
            if (BlocksFlight(Component))
            {
                return false;
            }
        }
        return true;
    };

    const BTB::Nav::FLocalFlightSettings Settings;
    const FVector ToTarget = View.TargetLocationCm - Start;
    const double Distance = ToTarget.Size2D();
    const FVector Approach = ToTarget.GetSafeNormal2D();
    FVector Goal = Start + Approach * FMath::Max(0.0, Distance - View.PreferredRangeCm);
    Goal.Z = AutonomousCruiseHeight.GetValue();
    const double Speed = Velocity.Size2D();
    const double LookAhead = FMath::Max(1200.0, Speed * 1.5 +
        FMath::Square(Speed) / (2.0 * FMath::Max(1.0, static_cast<double>(BrakingAccelerationCmPerSecSquared))));
    const FVector2D Move = Tactical.Frame.GetMoveAxis();
    const FVector TacticalHeading = FRotator(0.0, Tactical.ViewYawDegrees, 0.0).RotateVector(
        FVector(Move.X, Move.Y, 0.0)).GetSafeNormal2D();
    const FRotator ViewYaw(0.0, Tactical.ViewYawDegrees, 0.0);
    const double BaseSpeed = FMath::Max(1.0f, MaxMoveSpeedCmPerSec);
    const bool bApproaching = Distance > View.PreferredRangeCm + WaypointToleranceCm;
    const auto ApplyFlightIntent = [&](BTB::Input::FInputFrame Frame, const FVector& Desired, double Height)
    {
        const FBox HullBounds = Bounds.TransformBy(Hull->GetComponentTransform());
        BTB::Nav::FFlightIntent Intent;
        Intent.Center = HullBounds.GetCenter();
        Intent.Extent = HullBounds.GetExtent();
        Intent.Velocity = Velocity;
        Intent.Desired = Desired;
        Intent.HeightDelta = Height - Start.Z;
        Intent.CruiseSpeed = FMath::Max(MaxRouteSpeedCmPerSec, Desired.Size2D());
        // Use a conservative response estimate; powered propulsion still decides actual acceleration.
        Intent.Acceleration = FMath::Clamp(static_cast<double>(BrakingAccelerationCmPerSecSquared), 25.0, 400.0);
        Intent.Time = View.TimeSeconds;
        Intent.LookAheadSeconds = FlightLookAheadSeconds;
        const double HullLength = FMath::Max(HullBounds.GetSize().X, HullBounds.GetSize().Y);
        const double TravelSpeed = FMath::Max(Velocity.Size(), Intent.CruiseSpeed);
        Intent.LookAhead = FMath::Clamp(FMath::Max3(static_cast<double>(MinimumFlightLookAheadCm),
            HullLength * FlightLookAheadHullLengths, TravelSpeed * FlightLookAheadSeconds), 2000.0, 16000.0);

        if (FlightPerception.CapturedAt < 0.0 || View.TimeSeconds < FlightPerception.CapturedAt ||
            View.TimeSeconds - FlightPerception.CapturedAt >= SensorIntervalSeconds ||
            FlightPerceptionTarget.Get() != TaskTarget)
        {
            FlightPerception.CapturedAt = View.TimeSeconds;
            FlightPerceptionTarget = TaskTarget;
            FlightPerception.Obstacles.Reset();
            // Static geometry is already tested by the hull sweeps. A single small-brick
            // base can otherwise exhaust the traffic budget and hold both fleets in brake.
            FCollisionObjectQueryParams SensorTypes(ECC_WorldDynamic);
            SensorTypes.AddObjectTypesToQuery(ECC_PhysicsBody);
            FCollisionQueryParams SensorQuery = Query;
            if (TaskTarget)
            {
                SensorQuery.AddIgnoredActor(TaskTarget);
            }
            TArray<FOverlapResult> Overlaps;
            const double Reach = FMath::Max(Intent.LookAhead, 3.0 * TravelSpeed) + 2400.0;
            GetWorld()->OverlapMultiByObjectType(Overlaps, Intent.Center, FQuat::Identity, SensorTypes,
                FCollisionShape::MakeBox(Intent.Extent + FVector(Reach)), SensorQuery);
            FlightPerception.bSaturated = Overlaps.Num() >= MaxSensorHits;
            if (!FlightPerception.bSaturated)
            {
                for (const FOverlapResult& Overlap : Overlaps)
                {
                    const UPrimitiveComponent* Component = Overlap.GetComponent();
                    if (!Component ||
                        Component->GetCollisionResponseToChannel(Hull->GetCollisionObjectType()) != ECR_Block ||
                        Hull->GetCollisionResponseToChannel(Component->GetCollisionObjectType()) != ECR_Block)
                    {
                        continue;
                    }
                    const FBox ObstacleBounds = Component->Bounds.GetBox();
                    if (!Component->IsSimulatingPhysics())
                    {
                        FlightPerception.Obstacles.Add({ObstacleBounds});
                        continue;
                    }
                    FlightPerception.Obstacles.Add({ObstacleBounds,
                        Component->GetPhysicsLinearVelocityAtPoint(ObstacleBounds.GetCenter()),
                        Component->GetPhysicsAngularVelocityInRadians().Size(), true});
                }
            }
        }

        TArray<FVector, TInlineAllocator<4>> Legs;
        for (int32 Index = AutonomousWaypoint; Index < AutonomousRoute.Num() && Legs.Num() < 4; ++Index)
        {
            Legs.Add(AutonomousRoute[Index] + Intent.Center - Start);
        }
        if (Legs.IsEmpty() && !Desired.IsNearlyZero())
        {
            const double DirectDistance = bApproaching
                ? FMath::Min(Intent.LookAhead, FMath::Max(0.0, Distance - View.PreferredRangeCm))
                : Intent.LookAhead;
            Legs.Add(Intent.Center + Desired.GetSafeNormal2D() * DirectDistance + FVector(0, 0, Intent.HeightDelta));
        }
        const FVector Perceived = BTB::Nav::ChooseFlightVelocity(FlightPerception, Intent, Legs,
            [&](const FVector& Candidate)
            {
                return Clear(Start, Start + Candidate.GetSafeNormal2D() * LookAhead);
            }).Velocity;
        // Reciprocal passing only adjusts the horizontal command; hover and clearance keep their path.
        FVector Selected = Perceived;
        if (!Perceived.IsNearlyZero())
        {
            if (UBTBFleetAvoidanceSubsystem* Avoidance = GetWorld()->GetSubsystem<UBTBFleetAvoidanceSubsystem>())
            {
                BTB::Nav::FFleetAvoidanceSample Sample;
                Sample.Id = GetUniqueID();
                Sample.PositionCm = FVector2D(Intent.Center.X, Intent.Center.Y);
                Sample.ActualVelocityCmPerSec = FVector2D(Velocity.X, Velocity.Y);
                Sample.DesiredVelocityCmPerSec = FVector2D(Perceived.X, Perceived.Y);
                Sample.MinHeightCm = HullBounds.Min.Z;
                Sample.MaxHeightCm = HullBounds.Max.Z;
                Sample.VerticalSpeedCmPerSec = Velocity.Z;
                Sample.RadiusCm = FMath::Max(Intent.Extent.X, Intent.Extent.Y);
                const FVector2D Passing = Avoidance->Evaluate(Sample, View.TimeSeconds);
                const FVector Candidate(Passing.X, Passing.Y, 0.0);
                if (!Candidate.Equals(Perceived, 0.1) &&
                    Clear(Start, Start + Candidate.GetSafeNormal() * LookAhead))
                {
                    Selected = Candidate;
                }
            }
        }
        if (FlightPerception.bSaturated)
        {
            Height = Start.Z;
        }
        if (!Selected.Equals(Desired, 0.1) || FlightPerception.bSaturated)
        {
            Frame.SetButton(BTB::Input::EInputButton::Brake, Perceived.Size2D() < Desired.Size2D() || Perceived.IsNearlyZero());
            const double CommandSpeed = BaseSpeed *
                (Frame.HasButton(BTB::Input::EInputButton::Boost) ? BoostMultiplier : 1.0f);
            const FVector Local = ViewYaw.UnrotateVector(Selected) / FMath::Max(1.0, CommandSpeed);
            Frame.MoveX = BTB::Input::FInputFrame::Quantize(Local.X);
            Frame.MoveY = BTB::Input::FInputFrame::Quantize(Local.Y);
        }
        SetTargetHeightCm(Height);
        ApplyInputFrame(Frame, Tactical.ViewYawDegrees);
    };
    const bool bMotionClear = Speed <= 25.0 || Clear(Start, Start + Velocity.GetSafeNormal2D() * LookAhead);
    const bool bTacticalClear = TacticalHeading.IsNearlyZero() || Clear(Start, Start + TacticalHeading * LookAhead);
    const FVector LocalGoal = Start + (Goal - Start).GetClampedToMaxSize(Settings.RadiusCm);
    bool bFollowing = AutonomousRoute.IsValidIndex(AutonomousWaypoint);
    if (bFollowing && View.TimeSeconds >= NextAutonomousPlanAt &&
        FVector::DistSquared2D(View.TargetLocationCm, AutonomousDestination) > FMath::Square(Settings.CellCm * 2.0))
    {
        AutonomousRoute.Reset();
        bFollowing = false;
    }

    if (bFollowing)
    {
        while (AutonomousRoute.IsValidIndex(AutonomousWaypoint + 1) &&
            FLocalFlightPath::IsLegClear(Start, AutonomousRoute[AutonomousWaypoint + 1], Clear))
        {
            ++AutonomousWaypoint;
        }
        const FVector Point = AutonomousRoute[AutonomousWaypoint];
        if (FVector::DistSquared2D(Point, Start) <= FMath::Square(WaypointToleranceCm) &&
            FMath::Abs(Point.Z - Start.Z) <= HeightToleranceCm)
        {
            ++AutonomousWaypoint;
        }
        bFollowing = AutonomousRoute.IsValidIndex(AutonomousWaypoint) &&
            FLocalFlightPath::IsLegClear(Start, AutonomousRoute[AutonomousWaypoint], Clear);
        if (!bFollowing)
        {
            AutonomousRoute.Reset();
        }
    }

    const bool bApproachBlocked = bApproaching &&
        !Clear(Start, Start + Approach * FMath::Min(Distance - View.PreferredRangeCm, LookAhead));
    if (!bFollowing && (bApproachBlocked || !bTacticalClear) && View.TimeSeconds >= NextAutonomousPlanAt)
    {
        NextAutonomousPlanAt = View.TimeSeconds + RetryIntervalSeconds;
        // A blocked orbit still needs an escape target; at stand-off, try its tangential heading.
        const FVector Desired = bApproaching ? LocalGoal : Start + TacticalHeading * LookAhead;
        AutonomousDestination = View.TargetLocationCm;
        AutonomousWaypoint = 0;
        // Every route ends at the same point. Reject an occupied destination once instead of
        // sweeping into the same wall from up to 1024 grid nodes before the next retry.
        const FVector Endpoint = Start + (Desired - Start).GetClampedToMaxSize(Settings.RadiusCm);
        TArray<FOverlapResult> AtGoal;
        GetWorld()->OverlapMultiByObjectType(AtGoal, Endpoint + CenterOffset, FQuat::Identity, Types, Box, Query);
        const bool bOccupied = AtGoal.ContainsByPredicate([&](const FOverlapResult& Result)
        {
            return BlocksFlight(Result.GetComponent());
        });
        AutonomousRoute.Reset();
        bFollowing = !bOccupied && FLocalFlightPath::Find(Start, Desired, AutonomousCruiseHeight.GetValue(),
            Settings, Clear, AutonomousRoute);
    }

    if (!bFollowing && bMotionClear && bTacticalClear && !bApproachBlocked)
    {
        const FVector Cruise(Start.X, Start.Y, AutonomousCruiseHeight.GetValue());
        const double SpeedLimit = BaseSpeed *
            (Tactical.Frame.HasButton(BTB::Input::EInputButton::Boost) ? BoostMultiplier : 1.0f);
        ApplyFlightIntent(Tactical.Frame, TacticalHeading * FMath::Min(1.0, Move.Size()) * SpeedLimit,
            Clear(Start, Cruise) ? Cruise.Z : Start.Z);
        return;
    }

    // Preserve combat flags and aim. Navigation only replaces the movement/hover intent.
    auto Frame = Tactical.Frame;
    Frame.MoveX = 0;
    Frame.MoveY = 0;
    Frame.SetButton(BTB::Input::EInputButton::Boost, false);
    FVector DesiredVelocity = FVector::ZeroVector;
    double TargetHeight = GetTargetHeightCm();
    if (bFollowing)
    {
        const FVector Point = AutonomousRoute[AutonomousWaypoint];
        TargetHeight = Point.Z;
        const double Remaining = FVector::Dist2D(Start, Point);
        const double TurnSpeed = FMath::Sqrt(2.0 * FMath::Max(1.0,
            static_cast<double>(BrakingAccelerationCmPerSecSquared)) * FMath::Max(0.0, Remaining - WaypointToleranceCm));
        if (FMath::Abs(Point.Z - Start.Z) <= HeightToleranceCm && bMotionClear)
        {
            DesiredVelocity = (Point - Start).GetSafeNormal2D() *
                FMath::Min3(MaxRouteSpeedCmPerSec, static_cast<double>(MaxMoveSpeedCmPerSec), TurnSpeed);
        }
    }
    Frame.SetButton(BTB::Input::EInputButton::Brake, DesiredVelocity.IsNearlyZero());
    const FVector LocalMove = FRotator(0.0, Tactical.ViewYawDegrees, 0.0).UnrotateVector(DesiredVelocity) /
        FMath::Max(1.0f, MaxMoveSpeedCmPerSec);
    Frame.MoveX = BTB::Input::FInputFrame::Quantize(LocalMove.X);
    Frame.MoveY = BTB::Input::FInputFrame::Quantize(LocalMove.Y);
    ApplyFlightIntent(Frame, DesiredVelocity, TargetHeight);
}
