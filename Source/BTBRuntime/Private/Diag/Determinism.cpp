#include "Diag/Determinism.h"

namespace BTB::Diag
{
namespace
{
constexpr uint64 FnvOffset = 1469598103934665603ull;
constexpr uint64 FnvPrime = 1099511628211ull;

uint64 Mix(uint64 Hash, uint64 Value)
{
    for (int32 Byte = 0; Byte < 8; ++Byte)
    {
        Hash ^= (Value >> (Byte * 8)) & 0xffull;
        Hash *= FnvPrime;
    }
    return Hash;
}
}

void FStateHasher::Reset()
{
    Hash = FnvOffset;
}

void FStateHasher::AddUInt32(uint32 Value)
{
    Hash = Mix(Hash, Value);
}

void FStateHasher::AddFloat(float Value)
{
    uint32 Bits = 0;
    static_assert(sizeof(Bits) == sizeof(Value), "Float must be 32 bit");
    FMemory::Memcpy(&Bits, &Value, sizeof(Bits));
    AddUInt32(Bits);
}

void FStateHasher::AddVector(const FVector& Value)
{
    AddFloat(static_cast<float>(Value.X));
    AddFloat(static_cast<float>(Value.Y));
    AddFloat(static_cast<float>(Value.Z));
}

void FStateHasher::AddSample(const FDeterminismSample& Sample)
{
    Hash = Mix(Hash, Sample.Step);
    AddVector(Sample.PositionCm);
    AddVector(Sample.VelocityCmPerSec);
    AddFloat(Sample.Durability);
    AddUInt32(Sample.StateBits);
}

uint64 FStateHasher::HashSamples(TConstArrayView<FDeterminismSample> Samples)
{
    FStateHasher Hasher;
    for (const FDeterminismSample& Sample : Samples)
    {
        Hasher.AddSample(Sample);
    }
    return Hasher.GetHash();
}

FDeterminismComparison FDeterminismVerifier::Compare(TConstArrayView<FDeterminismSample> Baseline,
    TConstArrayView<FDeterminismSample> Candidate, float PositionToleranceCm, float MaxDeviationFraction,
    bool bRequireHashMatch)
{
    FDeterminismComparison Result;
    Result.Samples = FMath::Min(Baseline.Num(), Candidate.Num());
    Result.bSameStepCount = Baseline.Num() == Candidate.Num();
    Result.bHashEqual = FStateHasher::HashSamples(Baseline) == FStateHasher::HashSamples(Candidate);

    const float Tolerance = FMath::Max(0.0f, PositionToleranceCm);
    for (int32 Index = 0; Index < Result.Samples; ++Index)
    {
        const FDeterminismSample& A = Baseline[Index];
        const FDeterminismSample& B = Candidate[Index];
        const float PositionDeviation = static_cast<float>(FVector::Dist(A.PositionCm, B.PositionCm));
        Result.MaxPositionDeviationCm = FMath::Max(Result.MaxPositionDeviationCm, PositionDeviation);
        const bool bStepMismatch = A.Step != B.Step;
        const bool bStateMismatch = A.StateBits != B.StateBits;
        const float DurabilityDeviation = FMath::Abs(A.Durability - B.Durability);
        const float DurabilityScale = FMath::Max(1.0f, FMath::Abs(A.Durability));
        const bool bDurabilityMismatch = DurabilityDeviation / DurabilityScale > MaxDeviationFraction;
        if (bStepMismatch || bStateMismatch || bDurabilityMismatch || PositionDeviation > Tolerance)
        {
            ++Result.MismatchedSamples;
        }
    }

    Result.DeviationFraction = Result.Samples > 0
        ? static_cast<float>(Result.MismatchedSamples) / static_cast<float>(Result.Samples)
        : 1.0f;
    Result.bWithinTolerance = Result.bSameStepCount && (!bRequireHashMatch || Result.bHashEqual) &&
        Result.DeviationFraction <= MaxDeviationFraction;
    return Result;
}
}
