// Binds the Windows memory query to the adapter used by the active D3D12 device.
#include "Migration/BenchGpu.h"

#include "Dom/JsonObject.h"
#include "DynamicRHI.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <d3d12.h>
#include <dxgi1_4.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace BTB::Migration
{
void FBenchGpu::Initialize(FJsonObject& Report)
{
	Report.SetStringField(TEXT("rhi"), GDynamicRHI ? GDynamicRHI->GetName() : TEXT("Unavailable"));
	Report.SetStringField(TEXT("gpuAdapter"), GRHIAdapterName);
	Report.SetStringField(TEXT("gpuDriver"), GRHIAdapterUserDriverVersion);
#if PLATFORM_WINDOWS
	if (!GDynamicRHI || GDynamicRHI->GetInterfaceType() != ERHIInterfaceType::D3D12)
	{
		return;
	}
	auto* Device = static_cast<ID3D12Device*>(GDynamicRHI->RHIGetNativeDevice());
	TRefCountPtr<IDXGIFactory4> Factory;
	TRefCountPtr<IDXGIAdapter3> Adapter;
	if (Device && SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(Factory.GetInitReference()))) &&
		SUCCEEDED(Factory->EnumAdapterByLuid(Device->GetAdapterLuid(), IID_PPV_ARGS(Adapter.GetInitReference()))))
	{
		QueryLocalMemory = [Adapter]() -> TOptional<uint64>
		{
			DXGI_QUERY_VIDEO_MEMORY_INFO Info{};
			if (SUCCEEDED(Adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &Info)))
			{
				return Info.CurrentUsage;
			}
			return {};
		};
	}
#endif
}

void FBenchGpu::Sample(double Now, bool bInWindow)
{
	// Drain outside the window too so startup frames do not accumulate in the history.
	uint64 Cycles = 0;
	for (auto Result = TimingReader.PopFrameCycles(Cycles); Result != FRHIGPUFrameTimeHistory::EResult::Empty;
		Result = TimingReader.PopFrameCycles(Cycles))
	{
		if (bInWindow)
		{
			Discontinuities += Result == FRHIGPUFrameTimeHistory::EResult::Disjoint;
			if (Cycles > 0)
			{
				FrameMs.Add(FPlatformTime::ToMilliseconds64(Cycles));
			}
		}
	}
	if (bInWindow && QueryLocalMemory && (LastMemorySample < 0 || Now - LastMemorySample >= 0.25))
	{
		LastMemorySample = Now;
		if (const auto Usage = QueryLocalMemory(); Usage.IsSet())
		{
			PeakLocalBytes = FMath::Max(PeakLocalBytes, Usage.GetValue());
			++MemorySamples;
		}
	}
}

void FBenchGpu::ReserveFrameSamples(int32 Capacity)
{
	ReservedFrameSamples = FMath::Max(0, Capacity);
	FrameMs.Reserve(ReservedFrameSamples);
}

void FBenchGpu::WriteReport(FJsonObject& Report)
{
	Report.SetNumberField(TEXT("gpuFrameSamples"), FrameMs.Num());
	Report.SetNumberField(TEXT("gpuFrameReserve"), ReservedFrameSamples);
	Report.SetNumberField(TEXT("gpuTimingDiscontinuities"), Discontinuities);
	Report.SetNumberField(TEXT("vramSamples"), MemorySamples);
	if (!FrameMs.IsEmpty())
	{
		FrameMs.Sort();
		Report.SetNumberField(TEXT("gpuFrameMs"), FrameMs[FMath::CeilToInt(FrameMs.Num() * 0.95) - 1]);
	}
	if (MemorySamples > 0)
	{
		Report.SetNumberField(TEXT("vramMB"), double(PeakLocalBytes) / 1'000'000);
	}
}
}
