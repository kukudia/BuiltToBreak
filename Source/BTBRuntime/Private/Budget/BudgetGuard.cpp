// Implements the budget recorder used by the P0 probes and later by the runtime.
#include "Budget/BudgetGuard.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace BTB::Budget
{
void FGuard::SetBudget(const FString& InName, double BudgetMs)
{
	Budgets.Add(InName, BudgetMs);
}

void FGuard::BeginFrame()
{
	Current = FFrameSample();
	bFrameOpen = true;
}

void FGuard::AddScope(const FString& InName, double Ms)
{
	if (!bFrameOpen)
	{
		return;
	}
	Current.Scopes.FindOrAdd(InName) += Ms;
}

void FGuard::EndFrame(double FrameMs)
{
	if (!bFrameOpen)
	{
		return;
	}
	Current.FrameMs = FrameMs;
	Frames.Add(Current);
	Current = FFrameSample();
	bFrameOpen = false;
}

void FGuard::Reset()
{
	Frames.Reset();
	Current = FFrameSample();
	bFrameOpen = false;
}

TArray<FString> FGuard::GetScopeNames() const
{
	TSet<FString> Unique;
	for (const FFrameSample& Frame : Frames)
	{
		for (const TPair<FString, double>& Pair : Frame.Scopes)
		{
			Unique.Add(Pair.Key);
		}
	}
	TArray<FString> Names = Unique.Array();
	Names.Sort();
	return Names;
}

double FGuard::Percentile95(TArray<double> Values)
{
	if (Values.IsEmpty())
	{
		return 0.0;
	}
	Values.Sort();
	const int32 Index = FMath::Clamp(FMath::CeilToInt(0.95 * Values.Num()) - 1, 0, Values.Num() - 1);
	return Values[Index];
}

TArray<FViolation> FGuard::Evaluate() const
{
	TArray<FViolation> Violations;
	if (Frames.IsEmpty())
	{
		return Violations;
	}

	TArray<FString> Names;
	Budgets.GetKeys(Names);
	Names.Sort();

	for (const FString& Name : Names)
	{
		const double Limit = Budgets[Name];
		TArray<double> Samples;
		Samples.Reserve(Frames.Num());
		for (const FFrameSample& Frame : Frames)
		{
			if (Name == TEXT("frame"))
			{
				Samples.Add(Frame.FrameMs);
			}
			else if (const double* Value = Frame.Scopes.Find(Name))
			{
				Samples.Add(*Value);
			}
		}
		if (Samples.IsEmpty())
		{
			continue;
		}
		const double P95 = Percentile95(Samples);
		if (P95 > Limit)
		{
			FViolation Violation;
			Violation.Name = Name;
			Violation.BudgetMs = Limit;
			Violation.MeasuredMs = P95;
			Violations.Add(Violation);
		}
	}
	return Violations;
}

bool FGuard::WriteCsv(const FString& Path) const
{
	const FString Directory = FPaths::GetPath(Path);
	if (!Directory.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*Directory, true);
	}

	const TArray<FString> Scopes = GetScopeNames();
	FString Csv = TEXT("frame,frameMs");
	for (const FString& Scope : Scopes)
	{
		Csv += TEXT(",");
		Csv += Scope;
	}
	Csv += TEXT("\n");

	for (int32 Index = 0; Index < Frames.Num(); ++Index)
	{
		const FFrameSample& Frame = Frames[Index];
		Csv += FString::Printf(TEXT("%d,%.3f"), Index, Frame.FrameMs);
		for (const FString& Scope : Scopes)
		{
			const double* Value = Frame.Scopes.Find(Scope);
			Csv += FString::Printf(TEXT(",%.3f"), Value ? *Value : 0.0);
		}
		Csv += TEXT("\n");
	}
	return FFileHelper::SaveStringToFile(Csv, *Path);
}
}
