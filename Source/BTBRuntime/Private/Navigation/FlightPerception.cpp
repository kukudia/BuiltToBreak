// Projects nearby bodies relative to the hull and previews up to four legs for early crossing warnings.
#include "Navigation/FlightPerception.h"

namespace BTB::Nav
{
namespace
{
constexpr double HorizonSeconds = 3.0;
constexpr double StepSeconds = HorizonSeconds / 12.0;

bool IntersectSegment(const FBox& Box, const FVector& From, const FVector& To, double& Fraction)
{
    double End = 1.0;
    Fraction = 0.0;
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        const double Delta = To[Axis] - From[Axis];
        if (FMath::IsNearlyZero(Delta))
        {
            if (From[Axis] < Box.Min[Axis] || From[Axis] > Box.Max[Axis])
            {
                return false;
            }
            continue;
        }
        const double A = (Box.Min[Axis] - From[Axis]) / Delta;
        const double B = (Box.Max[Axis] - From[Axis]) / Delta;
        Fraction = FMath::Max(Fraction, FMath::Min(A, B));
        End = FMath::Min(End, FMath::Max(A, B));
        if (Fraction > End)
        {
            return false;
        }
    }
    return true;
}

double RotationMargin(const FFlightObstacle& Obstacle, double Seconds)
{
    return FMath::Min(800.0, Obstacle.AngularSpeed * Seconds * Obstacle.Bounds.GetExtent().Size());
}

double InsideDepth(const FBox& Box, const FVector& P)
{
    const FVector Depth = Box.GetExtent() - (P - Box.GetCenter()).GetAbs();
    return FMath::Min3(Depth.X, Depth.Y, Depth.Z);
}

void Preview(const FFlightPerception& State, const FFlightIntent& Intent, TConstArrayView<FVector> Legs,
    double Age, FFlightDecision& Result)
{
    FVector From = Intent.Center;
    double Travelled = 0.0;
    for (int32 Index = 0; Index < FMath::Min(4, Legs.Num()) && Travelled < Intent.LookAhead; ++Index)
    {
        const FVector Delta = (Legs[Index] - From).GetClampedToMaxSize(Intent.LookAhead - Travelled);
        const double Length = Delta.Size();
        if (Length <= 0.1)
        {
            continue;
        }
        const FVector Direction = Delta / Length;
        for (const FFlightObstacle& Obstacle : State.Obstacles)
        {
            const bool bMoving = Obstacle.IsMoving();
            FBox Box = Obstacle.Bounds.ShiftBy(Obstacle.Velocity * Age);
            if (bMoving)
            {
                // A faster ship already pulling away is not a crossing. Long-range occupancy is only a warning.
                if (Obstacle.AngularSpeed <= 0.01 &&
                    FVector::DotProduct(Obstacle.Velocity, Direction) >= FMath::Max(Intent.CruiseSpeed, Intent.Velocity.Size2D()) &&
                    FVector::DotProduct(Box.GetCenter() - From, Direction) > 0.0)
                {
                    continue;
                }
                Box += Box.ShiftBy((Obstacle.Velocity * HorizonSeconds).GetClampedToMaxSize(2400.0));
                Box = Box.ExpandBy(RotationMargin(Obstacle, Age + HorizonSeconds));
            }
            else if (Box.Max.Z <= From.Z - Intent.Extent.Z + 15.0 && Delta.Z >= -5.0)
            {
                continue;
            }

            Box = Box.ExpandBy(Intent.Extent + FVector(50.0));
            double Fraction;
            if (!Box.IsInsideOrOn(From) && IntersectSegment(Box, From, From + Delta, Fraction))
            {
                double& Nearest = bMoving ? Result.CrossingCm : Result.RouteBlockedCm;
                const double Distance = Travelled + Fraction * Length;
                if (Nearest < 0.0 || Distance < Nearest)
                {
                    Nearest = Distance;
                }
            }
        }
        From += Delta;
        Travelled += Length;
    }
}

double CollisionTime(const FFlightPerception& State, const FFlightIntent& Intent,
    const FVector& Desired, double Age)
{
    FVector Position = Intent.Center;
    FVector Horizontal(Intent.Velocity.X, Intent.Velocity.Y, 0.0);
    double Vertical = Intent.Velocity.Z;
    const FVector Padding = Intent.Extent + FVector(35, 35, 10);
    for (int32 Step = 0; Step < 12; ++Step)
    {
        const double Time = Step * StepSeconds;
        // A bounded velocity delta models inertia even when the command changes direction or asks to stop.
        const FVector NextHorizontal = Horizontal +
            (Desired - Horizontal).GetClampedToMaxSize(Intent.Acceleration * StepSeconds);
        const double HeightError = Intent.Center.Z + Intent.HeightDelta - Position.Z;
        const double TargetVertical = FMath::Clamp(HeightError * 0.5, -300.0, 300.0);
        Vertical += FMath::Clamp(TargetVertical - Vertical, -200.0 * StepSeconds, 200.0 * StepSeconds);
        const FVector Next = Position + (Horizontal + NextHorizontal) * (StepSeconds * 0.5) +
            FVector(0, 0, Vertical * StepSeconds);
        double EarlyFraction = 2.0;
        for (const FFlightObstacle& Obstacle : State.Obstacles)
        {
            // Static reachability uses exact world sweeps; a compound building's AABB can seal real openings.
            if (!Obstacle.bMovableBody && !Obstacle.IsMoving())
            {
                continue;
            }
            const FVector From = Position - Obstacle.Velocity * (Age + Time);
            const FVector To = Next - Obstacle.Velocity * (Age + Time + StepSeconds);
            const FBox Box = Obstacle.Bounds.ExpandBy(Padding +
                FVector(RotationMargin(Obstacle, Age + Time + StepSeconds)));
            const double Before = InsideDepth(Box, From);
            if (Before > 0.0 && InsideDepth(Box, To) < Before - 0.1)
            {
                continue;
            }
            double Fraction;
            if (IntersectSegment(Box, From, To, Fraction))
            {
                EarlyFraction = FMath::Min(Fraction, EarlyFraction);
            }
        }
        if (EarlyFraction <= 1.0)
        {
            return Time + EarlyFraction * StepSeconds;
        }
        Position = Next;
        Horizontal = NextHorizontal;
    }
    return -1.0;
}
}

FFlightDecision ChooseFlightVelocity(FFlightPerception& Perception, const FFlightIntent& Intent,
    TConstArrayView<FVector> Legs, TFunctionRef<bool(const FVector&)> IsBypassClear)
{
    FFlightDecision Result;
    if (Perception.bSaturated)
    {
        return Result;
    }
    Result.Velocity = Intent.Desired;
    const double Age = FMath::Max(0.0, Intent.Time - Perception.CapturedAt);
    Preview(Perception, Intent, Legs, Age, Result);
    Result.CollisionSeconds = CollisionTime(Perception, Intent, Intent.Desired, Age);
    if (Result.CollisionSeconds < 0.0)
    {
        if (Result.CrossingCm >= 0.0)
        {
            const double Arrival = Result.CrossingCm / FMath::Max(1.0, Intent.CruiseSpeed);
            const FVector Cautious = Intent.Desired *
                FMath::Lerp(0.65, 1.0, FMath::Clamp(Arrival / FMath::Max(1.0, Intent.LookAheadSeconds), 0.0, 1.0));
            if (CollisionTime(Perception, Intent, Cautious, Age) < 0.0)
            {
                Result.Velocity = Cautious;
            }
        }
        return Result;
    }

    // Prefer a safe speed on the existing course. Never steer another way when the route asked to hold position.
    const FVector Slower = Intent.Desired * 0.4;
    if (CollisionTime(Perception, Intent, Slower, Age) < 0.0)
    {
        Result.Velocity = Slower;
        return Result;
    }
    Result.Velocity = FVector::ZeroVector;
    if (CollisionTime(Perception, Intent, Result.Velocity, Age) < 0.0 || Intent.Desired.IsNearlyZero())
    {
        return Result;
    }

    for (const double Angle : {35.0, 70.0})
    {
        const FVector Side = Intent.Desired.RotateAngleAxis(Angle, FVector::UpVector);
        const FVector Other = Intent.Desired.RotateAngleAxis(-Angle, FVector::UpVector);
        const bool bOtherFirst = Intent.Time < Perception.HoldSideUntil &&
            FVector::DotProduct(Other, Perception.PreferredSide) > FVector::DotProduct(Side, Perception.PreferredSide);
        for (const FVector& Candidate : {bOtherFirst ? Other : Side, bOtherFirst ? Side : Other})
        {
            if (CollisionTime(Perception, Intent, Candidate, Age) < 0.0 && IsBypassClear(Candidate))
            {
                Result.Velocity = Candidate;
                Perception.PreferredSide = Candidate.GetSafeNormal2D();
                Perception.HoldSideUntil = Intent.Time + 1.0;
                return Result;
            }
        }
    }
    return Result;
}
}
