// Reciprocal horizontal passing for autonomous hulls, ported from the Unity fleet RVO integration.
#include "Navigation/FleetAvoidance.h"

#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
constexpr double OrcaEpsilon = 1e-5;
// Source thresholds are expressed in meters; the fleet adapter works in centimeters.
constexpr double SmallestDesiredSquared = 400.0;
constexpr double SmallestCorrectionSquared = 25.0;
constexpr double DegenerateHullSquared = 100.0;
constexpr double HeightOverlapMarginCm = 25.0;
constexpr double ThreatDistanceScale = 1.44;

double Det(const FVector2D& A, const FVector2D& B)
{
    return A.X * B.Y - A.Y * B.X;
}
}

namespace BTB::Nav
{
void FFleetOrcaAgent::Prepare(const FVector2D& InPosition, const FVector2D& InVelocity, double InRadius,
    double InMaxSpeed, double InTimeHorizon, int32 InMaxNeighbors, double InTimeStep)
{
    Position = InPosition;
    Velocity = InVelocity;
    Radius = InRadius;
    MaxSpeed = InMaxSpeed;
    TimeHorizon = FMath::Max(InTimeHorizon, 1e-3);
    TimeStep = FMath::Max(InTimeStep, 1e-4);
    MaxNeighbors = FMath::Max(InMaxNeighbors, 0);
    PreferredVelocity = FVector2D::ZeroVector;
    NewVelocity = FVector2D::ZeroVector;
    Neighbors.Reset();
    NeighborRangeSquared = TNumericLimits<double>::Max();
}

void FFleetOrcaAgent::AddNeighbor(const FFleetOrcaAgent& Other)
{
    if (this == &Other)
    {
        return;
    }
    const double DistSq = (Position - Other.Position).SizeSquared();
    if (DistSq >= NeighborRangeSquared)
    {
        return;
    }
    if (Neighbors.Num() < MaxNeighbors)
    {
        Neighbors.Add(TPair<double, const FFleetOrcaAgent*>(DistSq, &Other));
    }
    int32 Index = Neighbors.Num() - 1;
    while (Index != 0 && DistSq < Neighbors[Index - 1].Key)
    {
        Neighbors[Index] = Neighbors[Index - 1];
        --Index;
    }
    Neighbors[Index] = TPair<double, const FFleetOrcaAgent*>(DistSq, &Other);
    if (Neighbors.Num() == MaxNeighbors)
    {
        NeighborRangeSquared = Neighbors.Last().Key;
    }
}

FVector2D FFleetOrcaAgent::Solve(const FVector2D& InPreferredVelocity)
{
    PreferredVelocity = InPreferredVelocity;
    Lines.Reset();
    const double InvTimeHorizon = 1.0 / TimeHorizon;

    for (const TPair<double, const FFleetOrcaAgent*>& Entry : Neighbors)
    {
        const FFleetOrcaAgent& Other = *Entry.Value;
        const FVector2D RelativePosition = Other.Position - Position;
        const FVector2D RelativeVelocity = Velocity - Other.Velocity;
        const double DistSq = RelativePosition.SizeSquared();
        const double CombinedRadius = Radius + Other.Radius;
        const double CombinedRadiusSq = FMath::Square(CombinedRadius);

        FLine Line;
        FVector2D U = FVector2D::ZeroVector;
        if (DistSq > CombinedRadiusSq)
        {
            const FVector2D W = RelativeVelocity - InvTimeHorizon * RelativePosition;
            const double WLengthSq = W.SizeSquared();
            const double DotProduct1 = FVector2D::DotProduct(W, RelativePosition);
            if (DotProduct1 < 0.0 && FMath::Square(DotProduct1) > CombinedRadiusSq * WLengthSq)
            {
                // Project on the cut-off circle.
                const double WLength = FMath::Sqrt(WLengthSq);
                const FVector2D UnitW = WLength > OrcaEpsilon ? W / WLength : FVector2D(1.0, 0.0);
                Line.Direction = FVector2D(UnitW.Y, -UnitW.X);
                U = (CombinedRadius * InvTimeHorizon - WLength) * UnitW;
            }
            else
            {
                // Project on the legs of the velocity obstacle.
                const double Leg = FMath::Sqrt(FMath::Max(0.0, DistSq - CombinedRadiusSq));
                if (Det(RelativePosition, W) > 0.0)
                {
                    Line.Direction = FVector2D(RelativePosition.X * Leg - RelativePosition.Y * CombinedRadius,
                        RelativePosition.X * CombinedRadius + RelativePosition.Y * Leg) / DistSq;
                }
                else
                {
                    Line.Direction = -FVector2D(RelativePosition.X * Leg + RelativePosition.Y * CombinedRadius,
                        -RelativePosition.X * CombinedRadius + RelativePosition.Y * Leg) / DistSq;
                }
                const double DotProduct2 = FVector2D::DotProduct(RelativeVelocity, Line.Direction);
                U = DotProduct2 * Line.Direction - RelativeVelocity;
            }
        }
        else
        {
            // Already overlapping: project on the cut-off circle of one time step.
            const double InvTimeStep = 1.0 / TimeStep;
            const FVector2D W = RelativeVelocity - InvTimeStep * RelativePosition;
            const double WLength = W.Size();
            const FVector2D UnitW = WLength > OrcaEpsilon ? W / WLength : FVector2D(1.0, 0.0);
            Line.Direction = FVector2D(UnitW.Y, -UnitW.X);
            U = (CombinedRadius * InvTimeStep - WLength) * UnitW;
        }

        Line.Point = Velocity + 0.5 * U;
        Lines.Add(Line);
    }

    const int32 LineFail = LinearProgram2(Lines, MaxSpeed, PreferredVelocity, false, NewVelocity);
    if (LineFail < Lines.Num())
    {
        LinearProgram3(Lines, 0, LineFail, MaxSpeed, NewVelocity);
    }
    return NewVelocity;
}

bool FFleetOrcaAgent::LinearProgram1(TConstArrayView<FLine> InLines, int32 LineIndex, double InRadius,
    const FVector2D& OptVelocity, bool bDirectionOpt, FVector2D& Result) const
{
    const FLine& Line = InLines[LineIndex];
    const double DotProduct = FVector2D::DotProduct(Line.Point, Line.Direction);
    const double Discriminant = FMath::Square(DotProduct) + FMath::Square(InRadius) - Line.Point.SizeSquared();
    if (Discriminant < 0.0)
    {
        return false;
    }

    const double SqrtDiscriminant = FMath::Sqrt(Discriminant);
    double TLeft = -DotProduct - SqrtDiscriminant;
    double TRight = -DotProduct + SqrtDiscriminant;

    for (int32 Index = 0; Index < LineIndex; ++Index)
    {
        const FLine& Other = InLines[Index];
        const double Denominator = Det(Line.Direction, Other.Direction);
        const double Numerator = Det(Other.Direction, Line.Point - Other.Point);
        if (FMath::Abs(Denominator) <= OrcaEpsilon)
        {
            if (Numerator < 0.0)
            {
                return false;
            }
            continue;
        }
        const double T = Numerator / Denominator;
        if (Denominator >= 0.0)
        {
            TRight = FMath::Min(TRight, T);
        }
        else
        {
            TLeft = FMath::Max(TLeft, T);
        }
        if (TLeft > TRight)
        {
            return false;
        }
    }

    if (bDirectionOpt)
    {
        Result = FVector2D::DotProduct(OptVelocity, Line.Direction) > 0.0
            ? Line.Point + TRight * Line.Direction
            : Line.Point + TLeft * Line.Direction;
    }
    else
    {
        const double T = FVector2D::DotProduct(Line.Direction, OptVelocity - Line.Point);
        if (T < TLeft)
        {
            Result = Line.Point + TLeft * Line.Direction;
        }
        else if (T > TRight)
        {
            Result = Line.Point + TRight * Line.Direction;
        }
        else
        {
            Result = Line.Point + T * Line.Direction;
        }
    }
    return true;
}

int32 FFleetOrcaAgent::LinearProgram2(TConstArrayView<FLine> InLines, double InRadius,
    const FVector2D& OptVelocity, bool bDirectionOpt, FVector2D& Result) const
{
    if (bDirectionOpt)
    {
        Result = OptVelocity * InRadius;
    }
    else if (OptVelocity.SizeSquared() > FMath::Square(InRadius))
    {
        Result = OptVelocity.GetSafeNormal() * InRadius;
    }
    else
    {
        Result = OptVelocity;
    }

    for (int32 Index = 0; Index < InLines.Num(); ++Index)
    {
        if (Det(InLines[Index].Direction, InLines[Index].Point - Result) > 0.0)
        {
            const FVector2D Previous = Result;
            if (!LinearProgram1(InLines, Index, InRadius, OptVelocity, bDirectionOpt, Result))
            {
                Result = Previous;
                return Index;
            }
        }
    }
    return InLines.Num();
}

void FFleetOrcaAgent::LinearProgram3(TConstArrayView<FLine> InLines, int32 NumObstacleLines,
    int32 BeginLine, double InRadius, FVector2D& Result) const
{
    double Distance = 0.0;
    for (int32 Index = BeginLine; Index < InLines.Num(); ++Index)
    {
        const FLine& Line = InLines[Index];
        if (Det(Line.Direction, Line.Point - Result) <= Distance)
        {
            continue;
        }

        // The current result fails this constraint. Project out all earlier agent lines and re-solve.
        TArray<FLine, TInlineAllocator<16>> Projected;
        for (int32 Obstacle = 0; Obstacle < NumObstacleLines; ++Obstacle)
        {
            Projected.Add(InLines[Obstacle]);
        }
        for (int32 Other = NumObstacleLines; Other < Index; ++Other)
        {
            FLine ProjectedLine;
            const double Determinant = Det(Line.Direction, InLines[Other].Direction);
            if (FMath::Abs(Determinant) <= OrcaEpsilon)
            {
                if (FVector2D::DotProduct(Line.Direction, InLines[Other].Direction) > 0.0)
                {
                    continue;
                }
                ProjectedLine.Point = 0.5 * (Line.Point + InLines[Other].Point);
            }
            else
            {
                ProjectedLine.Point = Line.Point +
                    (Det(InLines[Other].Direction, Line.Point - InLines[Other].Point) / Determinant) * Line.Direction;
            }
            ProjectedLine.Direction = (InLines[Other].Direction - Line.Direction).GetSafeNormal();
            Projected.Add(ProjectedLine);
        }

        const FVector2D Previous = Result;
        const FVector2D Direction(-Line.Direction.Y, Line.Direction.X);
        if (LinearProgram2(Projected, InRadius, Direction, true, Result) < Projected.Num())
        {
            Result = Previous;
        }
        Distance = Det(Line.Direction, Line.Point - Result);
    }
}

void FFleetAvoidance::Reset()
{
    Fleet.Reset();
    NextSolveAt = 0.0;
    Stats = FFleetAvoidanceStats();
}

void FFleetAvoidance::Remove(int32 Id)
{
    Fleet.Remove(Id);
}

bool FFleetAvoidance::Threatens(const FSample& A, const FSample& B, const FVector2D& Delta,
    const FVector2D& Closing, double ClearanceCm)
{
    const double Time = FMath::Clamp(FVector2D::DotProduct(Delta, Closing) /
        FMath::Max(1.0, Closing.SizeSquared()), 0.0, HorizonSeconds);
    const double Rise = Time * (B.VerticalSpeedCmPerSec - A.VerticalSpeedCmPerSec);
    return A.MinHeightCm <= B.MaxHeightCm + Rise + HeightOverlapMarginCm &&
        B.MinHeightCm + Rise <= A.MaxHeightCm + HeightOverlapMarginCm &&
        (Delta - Time * Closing).SizeSquared() <= ClearanceCm * ClearanceCm * ThreatDistanceScale;
}

FVector2D FFleetAvoidance::Evaluate(double NowSeconds, double FixedDeltaSeconds,
    const FFleetAvoidanceSample& Sample)
{
    const FVector2D Desired = Sample.DesiredVelocityCmPerSec;
    if (!bEnabled)
    {
        return Desired;
    }

    if (NowSeconds >= NextSolveAt)
    {
        Solve(NowSeconds, FixedDeltaSeconds);
        NextSolveAt = NowSeconds + IntervalSeconds - 0.0001;
    }

    // A stopped hull or a degenerate snapshot leaves the fleet; the source does the same.
    if (Desired.SizeSquared() < SmallestDesiredSquared || FMath::Square(Sample.RadiusCm) < DegenerateHullSquared)
    {
        Remove(Sample.Id);
        return Desired;
    }

    FSample* Entry = Fleet.Find(Sample.Id);
    if (!Entry)
    {
        Entry = &Fleet.Add(Sample.Id, FSample());
    }
    FSample& State = *Entry;
    State.Position = Sample.PositionCm;
    State.Actual = Sample.ActualVelocityCmPerSec;
    State.Desired = Desired;
    State.MinHeightCm = Sample.MinHeightCm;
    State.MaxHeightCm = Sample.MaxHeightCm;
    State.VerticalSpeedCmPerSec = Sample.VerticalSpeedCmPerSec;
    State.RadiusCm = Sample.RadiusCm;
    State.SceneId = Sample.SceneId;
    State.Time = NowSeconds;

    // A new heading or a braking request should never inherit a stale maneuver.
    const double SolvedFromSize = State.SolvedFrom.Size();
    if (FVector2D::DotProduct(Desired, State.SolvedFrom) <= 0.8 * Desired.Size() * SolvedFromSize ||
        State.Correction.SizeSquared() < SmallestCorrectionSquared)
    {
        return Desired;
    }

    ++Stats.CorrectionCount;
    FVector2D Result = Desired + State.Correction;
    if (Result.SizeSquared() > Desired.SizeSquared())
    {
        Result = Result.GetSafeNormal() * Desired.Size();
    }
    return Result;
}

void FFleetAvoidance::Solve(double NowSeconds, double FixedDeltaSeconds)
{
    const double StartTime = FPlatformTime::Seconds();

    // Drop samples that stopped submitting; a hull that was destroyed or taken over goes quiet.
    TArray<int32, TInlineAllocator<16>> Expired;
    for (const TPair<int32, FSample>& Entry : Fleet)
    {
        if (NowSeconds - Entry.Value.Time > FixedDeltaSeconds * 2.0)
        {
            Expired.Add(Entry.Key);
        }
    }
    for (const int32 Id : Expired)
    {
        Fleet.Remove(Id);
    }

    TArray<FSample*> Active;
    Active.Reserve(Fleet.Num());
    double Reach = 0.0;
    for (TPair<int32, FSample>& Entry : Fleet)
    {
        FSample& State = Entry.Value;
        State.bHeadOn = false;
        State.bHasNeighbor = false;
        State.Correction = FVector2D::ZeroVector;
        const double Speed = State.Desired.Size();
        Reach = FMath::Max(Reach, State.RadiusCm +
            HorizonSeconds * FMath::Max(Speed, State.Actual.Size()));
        State.Agent.Prepare(State.Position, State.Actual, State.RadiusCm, Speed,
            HorizonSeconds, NeighborLimit, IntervalSeconds);
        Active.Add(&State);
    }

    Active.Sort([](const FSample& A, const FSample& B)
    {
        return A.Position.X < B.Position.X;
    });

    for (int32 Index = 0; Index < Active.Num(); ++Index)
    {
        FSample& A = *Active[Index];
        for (int32 Other = Index + 1; Other < Active.Num(); ++Other)
        {
            FSample& B = *Active[Other];
            const FVector2D Delta = B.Position - A.Position;
            if (Delta.X > Reach * 2.0)
            {
                break;
            }
            const double Clearance = A.RadiusCm + B.RadiusCm;
            if (A.SceneId != B.SceneId || Delta.SizeSquared() < 0.0001 ||
                (!Threatens(A, B, Delta, A.Actual - B.Actual, Clearance) &&
                    !Threatens(A, B, Delta, A.Desired - B.Desired, Clearance)))
            {
                continue;
            }

            A.Agent.AddNeighbor(B.Agent);
            B.Agent.AddNeighbor(A.Agent);
            A.bHasNeighbor = true;
            B.bHasNeighbor = true;
            if (FVector2D::DotProduct(A.Desired.GetSafeNormal(), B.Desired.GetSafeNormal()) < -0.6)
            {
                A.bHeadOn = true;
                B.bHeadOn = true;
            }
            ++Stats.PairCount;
        }
    }

    for (FSample* State : Active)
    {
        if (!State->bHasNeighbor)
        {
            continue;
        }
        // Both bows turn to their own starboard, which is -Y on the right of a +X heading.
        FVector2D Preferred = State->Desired;
        if (State->bHeadOn)
        {
            Preferred += 0.35 * FVector2D(-State->Desired.Y, State->Desired.X);
        }
        const FVector2D Result = State->Agent.Solve(Preferred);
        if (FMath::IsFinite(Result.X) && FMath::IsFinite(Result.Y))
        {
            State->SolvedFrom = State->Desired;
            State->Correction = Result - State->Desired;
        }
    }

    ++Stats.SolveCount;
    Stats.SampleCount = Fleet.Num();
    Stats.LastSolveMilliseconds = (FPlatformTime::Seconds() - StartTime) * 1000.0;
}

bool IsFleetAvoidanceDisabledByCommandLine()
{
    return FParse::Param(FCommandLine::Get(), TEXT("no-fleet-rvo"));
}
}
