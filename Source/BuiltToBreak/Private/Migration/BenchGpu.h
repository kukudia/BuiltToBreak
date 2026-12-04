// Samples completed RHI frame timings and process-local video memory for performance fixtures.
#pragma once

#include "CoreMinimal.h"
#include "GPUProfiler.h"

class FJsonObject;

namespace BTB::Migration
{
class FBenchGpu
{
public:
	void Initialize(FJsonObject& Report);
	void ReserveFrameSamples(int32 Capacity);
	void Sample(double Now, bool bInWindow);
	void WriteReport(FJsonObject& Report);

private:
	FRHIGPUFrameTimeHistory::FState TimingReader;
	TArray<double> FrameMs;
	TFunction<TOptional<uint64>()> QueryLocalMemory;
	uint64 PeakLocalBytes = 0;
	int32 MemorySamples = 0;
	int32 Discontinuities = 0;
	int32 ReservedFrameSamples = 0;
	double LastMemorySample = -1;
};
}
