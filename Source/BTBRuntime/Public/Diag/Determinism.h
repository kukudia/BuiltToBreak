// Ports the P2 determinism verifier: stable state hashing plus the same-state/N-step comparison gate.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Diag
{
struct BTBRUNTIME_API FDeterminismSample
{
    uint64 Step = 0;
    FVector PositionCm = FVector::ZeroVector;
    FVector VelocityCmPerSec = FVector::ZeroVector;
    float Durability = 0.0f;
    uint32 StateBits = 0;
};

// FNV-1a over the raw IEEE bits so identical replays hash identically across runs.
class BTBRUNTIME_API FStateHasher
{
public:
    void Reset();
    void AddUInt32(uint32 Value);
    void AddFloat(float Value);
    void AddVector(const FVector& Value);
    void AddSample(const FDeterminismSample& Sample);
    uint64 GetHash() const { return Hash; }

    static uint64 HashSamples(TConstArrayView<FDeterminismSample> Samples);

private:
    uint64 Hash = 1469598103934665603ull;
};

struct BTBRUNTIME_API FDeterminismComparison
{
    bool bSameStepCount = false;
    bool bHashEqual = false;
    int32 Samples = 0;
    int32 MismatchedSamples = 0;
    float MaxPositionDeviationCm = 0.0f;
    float DeviationFraction = 0.0f;
    // Fails when the step count differs, the hash differs at any sampled step, or the fraction of
    // samples outside tolerance exceeds the configured maximum (default 5%).
    bool bWithinTolerance = false;
};

class BTBRUNTIME_API FDeterminismVerifier
{
public:
    static constexpr float DefaultPositionToleranceCm = 1.0f;
    static constexpr float DefaultMaxDeviationFraction = 0.05f;

    static FDeterminismComparison Compare(TConstArrayView<FDeterminismSample> Baseline,
        TConstArrayView<FDeterminismSample> Candidate,
        float PositionToleranceCm = DefaultPositionToleranceCm,
        float MaxDeviationFraction = DefaultMaxDeviationFraction,
        bool bRequireHashMatch = true);
};
}
