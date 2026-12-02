
#include "Migration/BenchQuery.h"

#include "Dom/JsonObject.h"
#include "HAL/PlatformTime.h"

namespace BTB::Migration
{
namespace
{
struct FPair
{
	int32 Query;
	int32 Candidate;
};

struct FQueryResult
{
	int32 Winner = INDEX_NONE;
	double Depth = 0;
};

void TestPair(FPair Pair, const TArray<FBox>& Queries, const TArray<FBox>& Candidates, FQueryResult& Result)
{
	const FBox& A = Queries[Pair.Query];
	const FBox& B = Candidates[Pair.Candidate];
	const FVector Extent = A.Max.ComponentMin(B.Max) - A.Min.ComponentMax(B.Min);
	const double Depth = Extent.GetMin();
	if (Depth > 0 && (Depth > Result.Depth || (Depth == Result.Depth && Pair.Candidate < Result.Winner)))
	{
		Result = {Pair.Candidate, Depth};
	}
}
}

bool RunQueryProbe(FJsonObject& Report)
{
	const TArray<FBox> Queries = {
		FBox(FVector(0), FVector(10)),
		FBox(FVector(95), FVector(105)),
		FBox(FVector(10000), FVector(10010))
	};
	TArray<FBox> Candidates = {
		FBox(FVector(3), FVector(9)), FBox(FVector(2), FVector(8)),
		FBox(FVector(-100), FVector(1)), FBox(FVector(98), FVector(104))
	};
	for (int32 Index = 0; Index < 1024; ++Index)
	{
		const FVector Position(90 + Index % 20, 90 + Index % 20, 90 + Index % 20);
		Candidates.Emplace(Position, Position + FVector(2));
	}
	for (int32 Index = 0; Index < 4096; ++Index)
	{
		const FVector Position(500 + Index * 20, 0, 0);
		Candidates.Emplace(Position, Position + FVector(5));
	}

	TArray<FQueryResult> Exhaustive;
	Exhaustive.SetNum(Queries.Num());
	const double ExhaustiveStart = FPlatformTime::Seconds();
	for (int32 Query = 0; Query < Queries.Num(); ++Query)
	{
		for (int32 Candidate = 0; Candidate < Candidates.Num(); ++Candidate)
		{
			TestPair({Query, Candidate}, Queries, Candidates, Exhaustive[Query]);
		}
	}
	const int32 ExhaustiveTests = Queries.Num() * Candidates.Num();
	Report.SetNumberField(TEXT("exhaustiveTests"), ExhaustiveTests);
	Report.SetNumberField(TEXT("exhaustiveMs"), (FPlatformTime::Seconds() - ExhaustiveStart) * 1000);

	const double BroadStart = FPlatformTime::Seconds();
	TArray<int32> SweepOrder;
	SweepOrder.Reserve(Candidates.Num());
	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		SweepOrder.Add(Index);
	}
	SweepOrder.Sort([&Candidates](int32 A, int32 B) { return Candidates[A].Min.X < Candidates[B].Min.X; });
	TArray<FPair> Pending;
	int32 SweepChecks = 0;
	for (int32 Query = 0; Query < Queries.Num(); ++Query)
	{
		const FBox& Bounds = Queries[Query];
		for (int32 Candidate : SweepOrder)
		{
			++SweepChecks;
			const FBox& Box = Candidates[Candidate];
			if (Box.Min.X >= Bounds.Max.X)
			{
				break;
			}
			if (Box.Max.X > Bounds.Min.X)
			{
				Pending.Add({Query, Candidate});
			}
		}
	}
	Report.SetNumberField(TEXT("sweepChecks"), SweepChecks);
	Report.SetNumberField(TEXT("sweepBuildMs"), (FPlatformTime::Seconds() - BroadStart) * 1000);

	TArray<FQueryResult> Filtered;
	Filtered.SetNum(Queries.Num());
	constexpr int32 BatchSize = 32;
	const double NarrowStart = FPlatformTime::Seconds();
	for (int32 Offset = 0; Offset < Pending.Num(); Offset += BatchSize)
	{
		for (int32 Index = Offset; Index < FMath::Min(Offset + BatchSize, Pending.Num()); ++Index)
		{
			TestPair(Pending[Index], Queries, Candidates, Filtered[Pending[Index].Query]);
		}
	}
	Report.SetNumberField(TEXT("filteredTests"), Pending.Num());
	Report.SetNumberField(TEXT("filteredNarrowMs"), (FPlatformTime::Seconds() - NarrowStart) * 1000);
	Report.SetNumberField(TEXT("remainingAfterFirstBatch"), FMath::Max(0, Pending.Num() - BatchSize));
	Report.SetNumberField(TEXT("batches"), FMath::DivideAndRoundUp(Pending.Num(), BatchSize));
	bool bPassed = Exhaustive[0].Winner == 0 && Exhaustive[1].Winner == 3 &&
		Exhaustive[2].Winner == INDEX_NONE && Pending.Num() > BatchSize && Pending.Num() < ExhaustiveTests;
	for (int32 Query = 0; Query < Queries.Num(); ++Query)
	{
		bPassed &= Filtered[Query].Winner == Exhaustive[Query].Winner && Filtered[Query].Depth == Exhaustive[Query].Depth;
	}
	return bPassed;
}
}
