// Covers stable hashing, step-count gating and the 5 percent same-state deviation rule.
#include "Diag/Determinism.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Diag;

namespace
{
TArray<FDeterminismSample> MakeSamples(int32 Count)
{
    TArray<FDeterminismSample> Samples;
    for (int32 Index = 0; Index < Count; ++Index)
    {
        FDeterminismSample Sample;
        Sample.Step = static_cast<uint64>(Index);
        Sample.PositionCm = FVector(Index * 100.0, 0.0, 0.0);
        Sample.VelocityCmPerSec = FVector(60.0, 0.0, 0.0);
        Sample.Durability = 100.0f - Index;
        Sample.StateBits = static_cast<uint32>(Index % 3);
        Samples.Add(Sample);
    }
    return Samples;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBDeterminismTest, "BTB.Diag.Determinism",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBDeterminismTest::RunTest(const FString& Parameters)
{
    const TArray<FDeterminismSample> Baseline = MakeSamples(20);
    const TArray<FDeterminismSample> Copy = MakeSamples(20);
    TestEqual(TEXT("Identical samples hash identically"), FStateHasher::HashSamples(Baseline),
        FStateHasher::HashSamples(Copy));

    FDeterminismComparison Comparison = FDeterminismVerifier::Compare(Baseline, Copy);
    TestTrue(TEXT("Identical replays pass"), Comparison.bWithinTolerance);
    TestTrue(TEXT("Identical replays have the same step count"), Comparison.bSameStepCount);
    TestTrue(TEXT("Identical replays have the same hash"), Comparison.bHashEqual);
    TestEqual(TEXT("No samples deviate"), Comparison.MismatchedSamples, 0);

    TArray<FDeterminismSample> Truncated = MakeSamples(19);
    Comparison = FDeterminismVerifier::Compare(Baseline, Truncated);
    TestFalse(TEXT("A shorter replay fails"), Comparison.bWithinTolerance);
    TestFalse(TEXT("A shorter replay changes the step count"), Comparison.bSameStepCount);

    TArray<FDeterminismSample> Drifted = MakeSamples(20);
    Drifted[3].PositionCm.X += 10.0;
    Comparison = FDeterminismVerifier::Compare(Baseline, Drifted);
    TestFalse(TEXT("A drifted replay changes the hash"), Comparison.bHashEqual);
    TestFalse(TEXT("A drifted replay fails"), Comparison.bWithinTolerance);
    TestEqual(TEXT("One of twenty samples deviates"), Comparison.MismatchedSamples, 1);
    TestEqual(TEXT("The deviation fraction is five percent"), Comparison.DeviationFraction, 0.05f, 1e-6f);
    // Exactly 5% is allowed, but the hash mismatch still blocks the replay.
    TestFalse(TEXT("The hash gate blocks even a tolerated deviation"), Comparison.bWithinTolerance);

    TArray<FDeterminismSample> SmallDrift = MakeSamples(20);
    SmallDrift[3].PositionCm.X += 0.1;
    Comparison = FDeterminismVerifier::Compare(Baseline, SmallDrift, 1.0f, 0.05f);
    TestEqual(TEXT("Sub-tolerance drift is not a mismatch"), Comparison.MismatchedSamples, 0);
    TestFalse(TEXT("Sub-tolerance drift still changes the raw hash"), Comparison.bHashEqual);

    TArray<FDeterminismSample> StateDrift = MakeSamples(20);
    StateDrift[8].StateBits ^= 1u;
    Comparison = FDeterminismVerifier::Compare(Baseline, StateDrift);
    TestEqual(TEXT("A state bit mismatch counts even without movement"), Comparison.MismatchedSamples, 1);
    TestFalse(TEXT("A state mismatch fails"), Comparison.bWithinTolerance);

    TArray<FDeterminismSample> Wider = MakeSamples(20);
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Wider[Index].PositionCm.X += 100.0;
    }
    Comparison = FDeterminismVerifier::Compare(Baseline, Wider);
    TestEqual(TEXT("Four of twenty deviate"), Comparison.DeviationFraction, 0.20f, 1e-6f);
    TestFalse(TEXT("Twenty percent deviation fails"), Comparison.bWithinTolerance);

    const TArray<FDeterminismSample> Empty;
    Comparison = FDeterminismVerifier::Compare(Empty, Empty);
    TestFalse(TEXT("An empty comparison does not pass"), Comparison.bWithinTolerance);
    return true;
}
#endif
