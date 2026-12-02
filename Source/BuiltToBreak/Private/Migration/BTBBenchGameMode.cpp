
// Runs one P0 benchmark scenario and writes its JSON report.
#include "Migration/BTBBenchGameMode.h"

#include "BenchChaos.h"
#include "BenchDesign.h"
#include "BenchFleet.h"
#include "BenchGpu.h"
#include "BenchQuery.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

using namespace BTB::Migration;

DEFINE_LOG_CATEGORY_STATIC(LogBTBBench, Log, All);

struct FBTBBenchRun
{
	TSharedRef<FJsonObject> Report = MakeShared<FJsonObject>();
	TArray<FDesignPart> Parts;
	FBenchFleet Fleet;
	FBenchGpu Gpu;
	FBenchChaos Chaos;
	FString Scenario;
	FString Output;
	double Warmup = 6.0;
	double Duration = 22.0;
	double Start = 0;
	double LastTick = 0;
	uint64 StartCycles = 0;
	double PhysicsSeconds = 0;
	TArray<double> TickMs;
	TArray<double> UpdateMs;
	int32 MaxAsyncTrees = 0;
	int32 SplitShips = 1;
	bool bFinished = false;
};

namespace
{
TSharedRef<FJsonObject> Summarize(TArray<double>& Values)
{
	Values.Sort();
	const auto Result = MakeShared<FJsonObject>();
	Result->SetNumberField(TEXT("samples"), Values.Num());
	if (!Values.IsEmpty())
	{
		const auto Percentile = [&Values](double Fraction)
		{
			return Values[FMath::CeilToInt(Fraction * Values.Num()) - 1];
		};
		Result->SetNumberField(TEXT("p50"), Percentile(0.50));
		Result->SetNumberField(TEXT("p95"), Percentile(0.95));
		Result->SetNumberField(TEXT("p99"), Percentile(0.99));
		Result->SetNumberField(TEXT("max"), Values.Last());
	}
	return Result;
}

void ConfigureGraybox(FJsonObject& Report)
{
	const TPair<const TCHAR*, float> Settings[] = {
		{TEXT("r.VSync"), 0}, {TEXT("t.MaxFPS"), 0}, {TEXT("r.DynamicRes.OperationMode"), 0},
		{TEXT("r.ScreenPercentage"), 100}, {TEXT("r.Nanite"), 0}, {TEXT("r.Shadow.Virtual.Enable"), 0},
		{TEXT("r.DynamicGlobalIlluminationMethod"), 0}, {TEXT("r.ReflectionMethod"), 0},
		{TEXT("r.AntiAliasingMethod"), 0}, {TEXT("r.DefaultFeature.AutoExposure"), 0}
	};
	const auto Actual = MakeShared<FJsonObject>();
	for (const auto& Setting : Settings)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Setting.Key))
		{
			Variable->Set(Setting.Value, ECVF_SetByCode);
			Actual->SetNumberField(Setting.Key, Variable->GetFloat());
		}
	}
	GEngine->bSmoothFrameRate = false;
	Report.SetObjectField(TEXT("cvars"), Actual);
	Report.SetBoolField(TEXT("smoothFrameRate"), GEngine->bSmoothFrameRate);
}
}

ABTBBenchGameMode::ABTBBenchGameMode()
{
	DefaultPawnClass = nullptr;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

ABTBBenchGameMode::~ABTBBenchGameMode() = default;

void ABTBBenchGameMode::StartPlay()
{
	Super::StartPlay();
	SetActorTickEnabled(false);
	if (!FParse::Value(FCommandLine::Get(), TEXT("BTBBench="), (Run = MakeShared<FBTBBenchRun>())->Scenario))
	{
		return;
	}

	FString Fixture = FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json");
	FParse::Value(FCommandLine::Get(), TEXT("Fixture="), Fixture);
	Run->Output = FPaths::ProjectSavedDir() / TEXT("BTBBench") / (Run->Scenario + TEXT(".json"));
	FParse::Value(FCommandLine::Get(), TEXT("BenchReport="), Run->Output);
	FParse::Value(FCommandLine::Get(), TEXT("Warmup="), Run->Warmup);
	FParse::Value(FCommandLine::Get(), TEXT("Duration="), Run->Duration);
	int32 Ships = 2;
	int32 Seed = 4721;
	FParse::Value(FCommandLine::Get(), TEXT("Ships="), Ships);
	FParse::Value(FCommandLine::Get(), TEXT("Seed="), Seed);
	Run->Report->SetNumberField(TEXT("schemaVersion"), 1);
	Run->Report->SetStringField(TEXT("scenario"), Run->Scenario);
	Run->Report->SetStringField(TEXT("engine"), FEngineVersion::Current().ToString());
	Run->Report->SetNumberField(TEXT("ships"), Ships);
	Run->Report->SetNumberField(TEXT("seed"), Seed);
	for (const TCHAR* Field : {TEXT("gpuFrameMs"), TEXT("vramMB"), TEXT("totalAssemblyMs")})
	{
		Run->Report->SetField(Field, MakeShared<FJsonValueNull>());
	}

	const bool bDense = Run->Scenario == TEXT("chaos-dense");
	const bool bChaos = bDense || Run->Scenario == TEXT("chaos-sparse");
	const bool bHasSplitOption = FParse::Value(FCommandLine::Get(), TEXT("SplitShips="), Run->SplitShips);
	if (bHasSplitOption && (!bChaos || Run->SplitShips < 1 || Run->SplitShips > Ships))
	{
		Finish(false, TEXT("SplitShips requires a Chaos scenario and must be between 1 and Ships"));
		return;
	}

	if (Run->Scenario == TEXT("query"))
	{
		bool bPassed;
		FString Version;
		if (FParse::Value(FCommandLine::Get(), TEXT("QueryVersion="), Version))
		{
			if ((Version != TEXT("v0") && Version != TEXT("v1")) || Ships != 40)
			{
				Finish(false, TEXT("QueryVersion requires v0 or v1 and 40 ships"));
				return;
			}
			FString Hash;
			FString Error;
			if (!LoadBenchDesign(Fixture, Run->Parts, Hash, Error))
			{
				Finish(false, Error);
				return;
			}
			FBox Hull(ForceInit);
			for (const FDesignPart& Part : Run->Parts)
			{
				Hull += FBox(FVector(-50), FVector(50)).TransformBy(Part.LocalTransform);
			}
			Run->Report->SetStringField(TEXT("fixtureMd5"), Hash);
			Run->Report->SetNumberField(TEXT("partsPerShip"), Run->Parts.Num());
			bPassed = RunFleetQueryProbe(*Run->Report, Hull, Ships, Version == TEXT("v1"));
		}
		else
		{
			bPassed = RunQueryProbe(*Run->Report);
		}
		Finish(bPassed, bPassed ? FString() : TEXT("Query parity check failed"));
		return;
	}

	const TMap<FString, EFleetPath> FleetPaths = {
		{TEXT("static-hism"), EFleetPath::StaticHism}, {TEXT("root-ism"), EFleetPath::RootIsm},
		{TEXT("root-hism"), EFleetPath::RootHism}, {TEXT("batch-ism"), EFleetPath::BatchIsm}
	};
	const EFleetPath* Path = FleetPaths.Find(Run->Scenario);
	const bool bAssembly = Run->Scenario == TEXT("assembly");
	if ((!Path && !bChaos && !bAssembly) || Ships < 2 || Ships > 40 || Ships % 2 ||
		!FMath::IsFinite(Run->Duration) || !FMath::IsFinite(Run->Warmup) || Run->Duration <= 0 ||
		Run->Duration > 120 || Run->Warmup < 0 || Run->Warmup > 120)
	{
		Finish(false, TEXT("Invalid scenario, ship count or timing options"));
		return;
	}
	FString Hash;
	FString Error;
	const double LoadStart = FPlatformTime::Seconds();
	if (!LoadBenchDesign(Fixture, Run->Parts, Hash, Error))
	{
		Finish(false, Error);
		return;
	}
	Run->Report->SetNumberField(TEXT("fixtureReadParseConvertMs"), (FPlatformTime::Seconds() - LoadStart) * 1000);
	Run->Report->SetStringField(TEXT("fixtureMd5"), Hash);
	Run->Report->SetNumberField(TEXT("partsPerShip"), Run->Parts.Num());
	if (bAssembly)
	{
		const double AssemblyStart = FPlatformTime::Seconds();
		const int32 Assembled = AssembleBenchRecords(Run->Parts, *Run->Report);
		Run->Report->SetNumberField(TEXT("totalAssemblyMs"), (FPlatformTime::Seconds() - AssemblyStart) * 1000);
		const bool bPassed = Assembled == Run->Parts.Num();
		Finish(bPassed, bPassed ? FString() : TEXT("Record assembly count mismatch"));
		return;
	}
	if (Path)
	{
		ConfigureGraybox(*Run->Report);
		const FVector Eye(-15500, 0, 10400);
		const FRotator View = (FVector(0, 0, 2000) - Eye).Rotation();
		auto* Camera = GetWorld()->SpawnActor<ACameraActor>(Eye, View);
		Camera->GetCameraComponent()->SetFieldOfView(96);
		Camera->GetCameraComponent()->SetAspectRatio(16.0f / 9.0f);
		Camera->GetCameraComponent()->bConstrainAspectRatio = true;
		if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
		{
			Controller->SetViewTarget(Camera);
		}
		GetWorld()->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-55, -35, 0));
		const double AssemblyStart = FPlatformTime::Seconds();
		if (!Run->Fleet.Create(*GetWorld(), Run->Parts, Ships, Seed, *Path, *Run->Report))
		{
			Finish(false, TEXT("Fleet mesh initialization failed"));
			return;
		}
		Run->Report->SetNumberField(TEXT("totalAssemblyMs"), (FPlatformTime::Seconds() - AssemblyStart) * 1000);
		Run->Gpu.Initialize(*Run->Report);
	}
	else if (!Run->Chaos.Create(*GetWorld(), Run->Parts, Ships, bDense))
	{
		Finish(false, TEXT("Chaos compound body registration failed"));
		return;
	}

	Run->Report->SetNumberField(TEXT("warmupSeconds"), Path ? Run->Warmup : 0);
	Run->Report->SetNumberField(TEXT("requestedSeconds"), Run->Duration);
	Run->Start = FPlatformTime::Seconds();
	Run->StartCycles = FPlatformTime::Cycles64();
	SetActorTickEnabled(true);
}

void ABTBBenchGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Run || Run->bFinished)
	{
		return;
	}

	if (Run->Scenario.StartsWith(TEXT("chaos-")))
	{
		Run->PhysicsSeconds += DeltaSeconds;
		if (Run->PhysicsSeconds >= Run->Duration)
		{
			Run->Report->SetNumberField(TEXT("worldTickSeconds"), Run->PhysicsSeconds);
			const bool bPassed = Run->Chaos.Finish(*Run->Report, Run->SplitShips);
			Finish(bPassed, bPassed ? FString() : TEXT("Chaos contact or split invariant failed"));
		}
		return;
	}

	const double Now = FPlatformTime::Seconds();
	const double Elapsed = Now - Run->Start;
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(BTBBench_InstanceUpdate);
		if (!Run->Fleet.Update(Elapsed))
		{
			Finish(false, TEXT("Instance upload enqueue failed"));
			return;
		}
	}
	const bool bInWindow = Run->LastTick >= Run->Start + Run->Warmup && Elapsed <= Run->Warmup + Run->Duration;
	Run->Gpu.Sample(Now, bInWindow);
	if (bInWindow)
	{
		Run->TickMs.Add((Now - Run->LastTick) * 1000);
		Run->UpdateMs.Add((FPlatformTime::Seconds() - Now) * 1000);
		Run->MaxAsyncTrees = FMath::Max(Run->MaxAsyncTrees, Run->Fleet.CountAsyncTrees());
	}
	Run->LastTick = Now;
	if (Elapsed >= Run->Warmup + Run->Duration)
	{
		// Windows Cycles64 uses QPC. Store ticks as strings to preserve integer precision in JSON.
		const double CyclesPerSecond = 1.0 / FPlatformTime::GetSecondsPerCycle64();
		const uint64 Begin = Run->StartCycles + static_cast<uint64>(Run->Warmup * CyclesPerSecond);
		const uint64 End = Begin + static_cast<uint64>(Run->Duration * CyclesPerSecond);
		Run->Report->SetStringField(TEXT("presentWindowBeginQpc"), LexToString(Begin));
		Run->Report->SetStringField(TEXT("presentWindowEndQpc"), LexToString(End));
		Run->Report->SetObjectField(TEXT("worldTickIntervalMs"), Summarize(Run->TickMs));
		Run->Gpu.WriteReport(*Run->Report);
		Run->Report->SetObjectField(TEXT("gameThreadInstanceUpdateMs"), Summarize(Run->UpdateMs));
		Run->Report->SetNumberField(TEXT("peakSampledAsyncTrees"), Run->MaxAsyncTrees);
		Finish(!Run->TickMs.IsEmpty(), Run->TickMs.IsEmpty() ? TEXT("No fleet samples collected") : TEXT(""));
	}
}

void ABTBBenchGameMode::Finish(bool bSuccess, const FString& Error)
{
	Run->bFinished = true;
	SetActorTickEnabled(false);
	Run->Report->SetBoolField(TEXT("passed"), bSuccess);
	Run->Report->SetStringField(TEXT("error"), Error);
	FString Json;
	const auto Writer = TJsonWriterFactory<>::Create(&Json);
	const FString OutputDirectory = FPaths::GetPath(Run->Output);
	if (!OutputDirectory.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*OutputDirectory, true);
	}
	const bool bSaved = FJsonSerializer::Serialize(Run->Report, Writer) && FFileHelper::SaveStringToFile(Json, *Run->Output);
	UE_LOG(LogBTBBench, Display, TEXT("BTBBench %s | %s | %s"), bSuccess && bSaved ? TEXT("PASS") : TEXT("FAIL"),
		*FPaths::ConvertRelativePathToFull(Run->Output), *Error);
	FPlatformMisc::RequestExitWithStatus(false, bSuccess && bSaved ? 0 : 1);
}
