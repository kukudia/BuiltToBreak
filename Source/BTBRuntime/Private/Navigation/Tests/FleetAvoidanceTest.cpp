// Covers the fleet snapshot scheduler and the agent-only ORCA solver behind reciprocal passing.
#include "Navigation/FleetAvoidance.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Nav;

namespace
{
constexpr double FixedDelta = 1.0 / 60.0;

FFleetAvoidanceSample MakeSample(int32 Id, const FVector2D& Position, const FVector2D& Desired,
    double MinHeightCm = 0.0, double MaxHeightCm = 300.0)
{
    FFleetAvoidanceSample Sample;
    Sample.Id = Id;
    Sample.PositionCm = Position;
    Sample.ActualVelocityCmPerSec = Desired;
    Sample.DesiredVelocityCmPerSec = Desired;
    Sample.MinHeightCm = MinHeightCm;
    Sample.MaxHeightCm = MaxHeightCm;
    Sample.RadiusCm = 1500.0;
    return Sample;
}

// The source submits one sample per frame and solves every 0.1 s; stepping at the fixed rate keeps
// samples fresh the same way the game does.
void StepPair(FFleetAvoidance& Solver, const FFleetAvoidanceSample& Left,
    const FFleetAvoidanceSample& Right, int32 Frame, FVector2D* OutLeft, FVector2D* OutRight)
{
    const double Now = Frame * FixedDelta;
    *OutLeft = Solver.Evaluate(Now, FixedDelta, Left);
    *OutRight = Solver.Evaluate(Now, FixedDelta, Right);
}}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBFleetAvoidanceTest, "BTB.Nav.FleetAvoidance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBFleetAvoidanceTest::RunTest(const FString& Parameters)
{
    // A head-on pair at the same height turns to its own starboard and keeps flying forward.
    {
        FFleetAvoidance Solver;
        Solver.Reset();
        const FFleetAvoidanceSample LeftSample = MakeSample(1, FVector2D(0, 0), FVector2D(600, 0));
        const FFleetAvoidanceSample RightSample = MakeSample(2, FVector2D(6000, 0), FVector2D(-600, 0));
        FVector2D Left = FVector2D::ZeroVector;
        FVector2D Right = FVector2D::ZeroVector;
        for (int32 Frame = 0; Frame <= 12; ++Frame)
        {
            StepPair(Solver, LeftSample, RightSample, Frame, &Left, &Right);
        }

        TestTrue(TEXT("A head-on pair is solved"), Solver.GetStats().PairCount > 0);
        TestTrue(TEXT("Both hulls receive a horizontal correction"), Solver.GetStats().CorrectionCount >= 2);
        TestTrue(TEXT("The +X hull passes to its starboard (+Y)"), Left.Y > 0.1);
        TestTrue(TEXT("The -X hull passes to its starboard (-Y)"), Right.Y < -0.1);
        TestTrue(TEXT("The +X hull keeps flying forward"), Left.X > 0.0);
        TestTrue(TEXT("The -X hull keeps flying forward"), Right.X < 0.0);
        TestTrue(TEXT("The correction never exceeds the desired speed"),
            Left.Size() <= 600.0 + 0.1 && Right.Size() <= 600.0 + 0.1);
        TestTrue(TEXT("The correction does not reverse the heading"),
            FVector2D::DotProduct(Left, FVector2D(600, 0)) > 0.0 &&
            FVector2D::DotProduct(Right, FVector2D(-600, 0)) > 0.0);
    }

    // Hulls in separate altitude bands are not neighbors.
    {
        FFleetAvoidance Solver;
        Solver.Reset();
        const FFleetAvoidanceSample Low = MakeSample(1, FVector2D(0, 0), FVector2D(600, 0), 0.0, 300.0);
        const FFleetAvoidanceSample High = MakeSample(2, FVector2D(6000, 0), FVector2D(-600, 0), 2000.0, 2300.0);
        FVector2D Left = FVector2D::ZeroVector;
        FVector2D Right = FVector2D::ZeroVector;
        for (int32 Frame = 0; Frame <= 12; ++Frame)
        {
            StepPair(Solver, Low, High, Frame, &Left, &Right);
        }
        TestEqual(TEXT("Stacked hulls are not paired"), Solver.GetStats().PairCount, 0);
        TestEqual(TEXT("Stacked hulls receive no correction"), Solver.GetStats().CorrectionCount, 0);
        TestTrue(TEXT("The stacked hull keeps its desired velocity"), Left.Equals(FVector2D(600, 0), 0.1));
        TestTrue(TEXT("The other stacked hull keeps its desired velocity"), Right.Equals(FVector2D(-600, 0), 0.1));
    }

    // A new heading rejects the previous maneuver instead of inheriting it.
    {
        FFleetAvoidance Solver;
        Solver.Reset();
        const FFleetAvoidanceSample LeftSample = MakeSample(1, FVector2D(0, 0), FVector2D(600, 0));
        const FFleetAvoidanceSample RightSample = MakeSample(2, FVector2D(6000, 0), FVector2D(-600, 0));
        FVector2D Left = FVector2D::ZeroVector;
        FVector2D Right = FVector2D::ZeroVector;
        for (int32 Frame = 0; Frame <= 6; ++Frame)
        {
            StepPair(Solver, LeftSample, RightSample, Frame, &Left, &Right);
        }
        TestTrue(TEXT("The head-on pair has a cached correction"), Solver.GetStats().CorrectionCount > 0);
        const FVector2D Turned = Solver.Evaluate(7.0 * FixedDelta, FixedDelta,
            MakeSample(1, FVector2D(0, 0), FVector2D(0, 600)));
        TestTrue(TEXT("A perpendicular heading discards the cached correction"),
            Turned.Equals(FVector2D(0, 600), 0.1));
    }

    // The disabled solver is a pass-through.
    {
        FFleetAvoidance Solver;
        Solver.Reset();
        Solver.SetEnabled(false);
        const FFleetAvoidanceSample LeftSample = MakeSample(1, FVector2D(0, 0), FVector2D(600, 0));
        const FFleetAvoidanceSample RightSample = MakeSample(2, FVector2D(6000, 0), FVector2D(-600, 0));
        FVector2D Left = FVector2D::ZeroVector;
        FVector2D Right = FVector2D::ZeroVector;
        for (int32 Frame = 0; Frame <= 12; ++Frame)
        {
            StepPair(Solver, LeftSample, RightSample, Frame, &Left, &Right);
        }
        TestEqual(TEXT("Disabled passing records no pairs"), Solver.GetStats().PairCount, 0);
        TestTrue(TEXT("Disabled passing returns the desired velocity"), Left.Equals(FVector2D(600, 0), 0.1));
    }

    // The solver keeps only the nearest eight neighbors, as the source does.
    {
        FFleetOrcaAgent Center;
        Center.Prepare(FVector2D::ZeroVector, FVector2D(600, 0), 1500.0, 600.0, 2.5, 8, 0.1);
        TArray<FFleetOrcaAgent> Others;
        Others.SetNum(10);
        for (int32 Index = 0; Index < Others.Num(); ++Index)
        {
            Others[Index].Prepare(FVector2D(500.0 * (Index + 1), 0), FVector2D(-600, 0), 1500.0, 600.0, 2.5, 8, 0.1);
            Center.AddNeighbor(Others[Index]);
        }
        TestEqual(TEXT("Only the nearest eight neighbors are kept"), Center.GetNeighborCount(), 8);
    }

    // Twenty converging hulls exercise the full pair set; one solve must stay far below a frame.
    {
        FFleetAvoidance Solver;
        Solver.Reset();
        TArray<FFleetAvoidanceSample> Samples;
        Samples.Reserve(20);
        for (int32 Index = 0; Index < 20; ++Index)
        {
            const double Angle = 2.0 * 3.14159265358979323846 * Index / 20.0;
            const FVector2D Position(4000.0 * FMath::Cos(Angle), 4000.0 * FMath::Sin(Angle));
            Samples.Add(MakeSample(Index, Position, -Position.GetSafeNormal() * 600.0));
        }
        double TotalMs = 0.0;
        int32 Solves = 0;
        for (int32 Frame = 0; Frame <= 60; ++Frame)
        {
            const int32 Before = Solver.GetStats().SolveCount;
            for (const FFleetAvoidanceSample& Sample : Samples)
            {
                Solver.Evaluate(Frame * FixedDelta, FixedDelta, Sample);
            }
            if (Solver.GetStats().SolveCount > Before)
            {
                TotalMs += Solver.GetStats().LastSolveMilliseconds;
                ++Solves;
            }
        }
        const double AverageMs = Solves > 0 ? TotalMs / Solves : 0.0;
        UE_LOG(LogTemp, Display,
            TEXT("FleetAvoidance solve: %.3f ms average over %d solves (pairs=%d corrections=%d)"),
            AverageMs, Solves, Solver.GetStats().PairCount, Solver.GetStats().CorrectionCount);
        TestTrue(TEXT("A converging fleet produces pairs"), Solver.GetStats().PairCount > 0);
        TestTrue(TEXT("A converging fleet applies corrections"), Solver.GetStats().CorrectionCount > 0);
        TestTrue(TEXT("A 20-hull solve stays under two milliseconds"), AverageMs < 2.0);
    }

    return true;
}
#endif
