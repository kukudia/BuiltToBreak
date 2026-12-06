// Adapts world geometry and bounded flight routes to the existing powered vehicle commands.
#include "Sim/BTBVehicle.h"

#include "Engine/World.h"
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
}

void ABTBVehicle::ApplyAutonomousFlight(const BTB::AI::FFleetUnitView& View)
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
            if (Component && !Component->IsSimulatingPhysics() && !Cast<ABTBVehicle>(Hit.GetActor()) &&
                Component->GetCollisionResponseToChannel(Hull->GetCollisionObjectType()) == ECR_Block)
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
    const bool bMotionClear = Speed <= 25.0 || Clear(Start, Start + Velocity.GetSafeNormal2D() * LookAhead);
    const bool bTacticalClear = TacticalHeading.IsNearlyZero() || Clear(Start, Start + TacticalHeading * LookAhead);
    const FVector LocalGoal = Start + (Goal - Start).GetClampedToMaxSize(Settings.RadiusCm);
    const bool bApproaching = Distance > View.PreferredRangeCm + WaypointToleranceCm;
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
        bFollowing = FLocalFlightPath::Find(Start, Desired, AutonomousCruiseHeight.GetValue(),
            Settings, Clear, AutonomousRoute);
    }

    if (!bFollowing && bMotionClear && bTacticalClear && !bApproachBlocked)
    {
        const FVector Cruise(Start.X, Start.Y, AutonomousCruiseHeight.GetValue());
        SetTargetHeightCm(Clear(Start, Cruise) ? Cruise.Z : Start.Z);
        ApplyInputFrame(Tactical.Frame, Tactical.ViewYawDegrees);
        return;
    }

    // Preserve combat flags and aim. Navigation only replaces the movement/hover intent.
    auto Frame = Tactical.Frame;
    Frame.MoveX = 0;
    Frame.MoveY = 0;
    Frame.SetButton(BTB::Input::EInputButton::Boost, false);
    FVector DesiredVelocity = FVector::ZeroVector;
    if (bFollowing)
    {
        const FVector Point = AutonomousRoute[AutonomousWaypoint];
        SetTargetHeightCm(Point.Z);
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
    ApplyInputFrame(Frame, Tactical.ViewYawDegrees);
}
