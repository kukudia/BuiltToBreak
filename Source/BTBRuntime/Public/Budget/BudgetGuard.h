// Collects per-frame phase timings and evaluates them against declared budgets.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Budget
{
/** One budget breach. */
struct BTBRUNTIME_API FViolation
{
	FString Name;
	double BudgetMs = 0.0;
	double MeasuredMs = 0.0;
};

/**
 * Frame-scoped timing recorder with a fixed budget per metric.
 *
 * Samples are kept in memory for a single run; Evaluate() compares the p95 of each
 * metric against its budget. WriteCsv() emits one row per frame so a breach can be
 * traced back to the frame that caused it.
 */
class BTBRUNTIME_API FGuard
{
public:
	void SetBudget(const FString& InName, double BudgetMs);
	void BeginFrame();
	void AddScope(const FString& InName, double Ms);
	void EndFrame(double FrameMs);
	void Reset();

	int32 NumFrames() const { return Frames.Num(); }
	TArray<FString> GetScopeNames() const;
	TArray<FViolation> Evaluate() const;
	bool WriteCsv(const FString& Path) const;

private:
	struct FFrameSample
	{
		double FrameMs = 0.0;
		TMap<FString, double> Scopes;
	};

	static double Percentile95(TArray<double> Values);

	TArray<FFrameSample> Frames;
	TMap<FString, double> Budgets;
	FFrameSample Current;
	bool bFrameOpen = false;
};
}
