
// Runs one P0 benchmark scenario and writes its JSON report.
#include "Migration/BTBBenchGameMode.h"

#include "BenchChaos.h"
#include "BenchCluster.h"
#include "BenchDesign.h"
#include "BenchFleet.h"
#include "BenchGpu.h"
#include "BenchQuery.h"
#include "Budget/BudgetGuard.h"
#include "Misc/Parse.h"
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
#include "Sim/BTBVehicle.h"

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
	bool bStrict = false;
	FString BudgetCsv;
	double WorstFrameMs = 0.0;
	double WorstFrameAtSeconds = 0.0;
	int32 WorstFrameIndex = -1;
	double GpuBudgetMs = 14.0;
	double VramBudgetMB = 6500.0;
	double AssemblyBudgetMs = 300.0;
	BTB::Budget::FGuard Budget;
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

double ReadNumber(const TSharedRef<FJsonObject>& Object, const TCHAR* Field, double Fallback)
{
	const TSharedPtr<FJsonValue>* Value = Object->Values.Find(Field);
	double Number = 0.0;
	if (Value && Value->IsValid() && (*Value)->TryGetNumber(Number))
	{
		return Number;
	}
	return Fallback;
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
	Run->bStrict = FParse::Param(FCommandLine::Get(), TEXT("BTBStrict"));
	Run->BudgetCsv = FPaths::ProjectSavedDir() / TEXT("BTBBench") / (Run->Scenario + TEXT("-budget.csv"));
	FParse::Value(FCommandLine::Get(), TEXT("BudgetCsv="), Run->BudgetCsv);
	Run->BudgetCsv = FPaths::ConvertRelativePathToFull(Run->BudgetCsv);
	Run->Report->SetStringField(TEXT("budgetCsv"), Run->BudgetCsv);
	Run->Report->SetBoolField(TEXT("strict"), Run->bStrict);
	Run->Budget.SetBudget(TEXT("frame"), 16.67);
	Run->Budget.SetBudget(TEXT("instanceUpdate"), 0.5);
	double FrameBudgetMs = 16.67;
	FParse::Value(FCommandLine::Get(), TEXT("BudgetFrameMs="), FrameBudgetMs);
	Run->Budget.SetBudget(TEXT("frame"), FrameBudgetMs);
	FParse::Value(FCommandLine::Get(), TEXT("BudgetGpuMs="), Run->GpuBudgetMs);
	FParse::Value(FCommandLine::Get(), TEXT("BudgetVramMB="), Run->VramBudgetMB);
	FParse::Value(FCommandLine::Get(), TEXT("BudgetAssemblyMs="), Run->AssemblyBudgetMs);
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
		Finish(false, TEXT("SplitShips requires a Chaos scenario and must be between 1 and Ships"), 4);
		return;
	}

	if (Run->Scenario == TEXT("load"))
	{
		const FString CatalogPath = FPaths::ProjectDir() / TEXT("Config/DesignParts.json");
		const FString DesignPath = FPaths::IsRelative(Fixture) ? FPaths::ProjectDir() / Fixture : Fixture;
		const double ParseStart = FPlatformTime::Seconds();
		BTB::Design::FDesignCatalog Catalog;
		BTB::Design::FDesignDocument Design;
		FString LoadError;
		const bool bParsed = BTB::Design::FDesignStore::LoadCatalog(CatalogPath, Catalog, LoadError) &&
			BTB::Design::FDesignStore::Load(DesignPath, Catalog, Design, LoadError);
		const double ParseMs = (FPlatformTime::Seconds() - ParseStart) * 1000.0;
		Run->Report->SetNumberField(TEXT("fixtureReadParseConvertMs"), ParseMs);
		Run->Report->SetStringField(TEXT("fixture"), DesignPath);
		if (!bParsed)
		{
			Run->Report->SetStringField(TEXT("error"), LoadError);
			Finish(false, LoadError, 4);
			return;
		}
		Run->Report->SetNumberField(TEXT("parts"), Design.Parts.Num());

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABTBVehicle* Vehicle = GetWorld()->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(),
			FVector(0.0, 0.0, 6000.0), FRotator::ZeroRotator, Params);
		if (!Vehicle)
		{
			Finish(false, TEXT("Load test could not spawn a vehicle"), 4);
			return;
		}
		Vehicle->DesignFile.FilePath = DesignPath;
		Vehicle->PartCatalogFile.FilePath = CatalogPath;
		const double InitializeStart = FPlatformTime::Seconds();
		const bool bInitialized = Vehicle->InitializeVehicle(LoadError);
		const double InitializeMs = (FPlatformTime::Seconds() - InitializeStart) * 1000.0;
		Run->Report->SetNumberField(TEXT("vehicleInitializeMs"), InitializeMs);
		Run->Report->SetNumberField(TEXT("assemblyMs"), InitializeMs);
		Run->Report->SetNumberField(TEXT("totalLoadMs"), ParseMs + InitializeMs);
		Run->Report->SetNumberField(TEXT("loadBudgetMs"), 10000.0);
		Run->Report->SetNumberField(TEXT("registeredParts"),
			bInitialized ? Vehicle->GetRetainedPartCount() : 0);
		Run->Report->SetBoolField(TEXT("fixtureUsesGrayboxAssetsOnly"), true);
		const bool bPassed = bInitialized && ParseMs + InitializeMs <= 10000.0;
		if (!bInitialized)
		{
			Run->Report->SetStringField(TEXT("error"), LoadError);
		}
		Finish(bPassed, bInitialized ? (bPassed ? FString() : TEXT("Load exceeded 10 seconds")) : LoadError, bPassed ? 0 : 2);
		return;
	}

	if (Run->Scenario == TEXT("cluster"))
	{
		const FString CatalogPath = FPaths::ProjectDir() / TEXT("Config/DesignParts.json");
		const FString DesignPath = FPaths::IsRelative(Fixture) ? FPaths::ProjectDir() / Fixture : Fixture;
		const bool bPassed = RunClusterProbe(DesignPath, CatalogPath, *Run->Report);
		Finish(bPassed, bPassed ? FString() : TEXT("Cluster probe failed"), bPassed ? 0 : 1);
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
				Finish(false, TEXT("QueryVersion requires v0 or v1 and 40 ships"), 4);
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
		Finish(bPassed, bPassed ? FString() : TEXT("Query parity check failed"), 3);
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
		Finish(false, TEXT("Invalid scenario, ship count or timing options"), 4);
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
		const double FrameMs = (Now - Run->LastTick) * 1000;
		const double UpdateMs = (FPlatformTime::Seconds() - Now) * 1000;
		Run->TickMs.Add(FrameMs);
		Run->UpdateMs.Add(UpdateMs);
		Run->MaxAsyncTrees = FMath::Max(Run->MaxAsyncTrees, Run->Fleet.CountAsyncTrees());
		if (FrameMs > Run->WorstFrameMs)
		{
			Run->WorstFrameMs = FrameMs;
			Run->WorstFrameAtSeconds = Elapsed - Run->Warmup;
			Run->WorstFrameIndex = Run->TickMs.Num() - 1;
		}
		Run->Budget.BeginFrame();
		Run->Budget.AddScope(TEXT("instanceUpdate"), UpdateMs);
		Run->Budget.EndFrame(FrameMs);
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
		Run->Report->SetNumberField(TEXT("worstFrameMs"), Run->WorstFrameMs);
		Run->Report->SetNumberField(TEXT("worstFrameAtSeconds"), Run->WorstFrameAtSeconds);
		Run->Report->SetNumberField(TEXT("worstFrameIndex"), Run->WorstFrameIndex);
		Finish(!Run->TickMs.IsEmpty(), Run->TickMs.IsEmpty() ? TEXT("No fleet samples collected") : TEXT(""));
	}
}

void ABTBBenchGameMode::Finish(bool bSuccess, const FString& Error, int32 ExitCode)
{
	Run->bFinished = true;
	SetActorTickEnabled(false);

	int32 Code = ExitCode >= 0 ? ExitCode : (bSuccess ? 0 : 1);

	if (Run->bStrict && bSuccess)
	{
		TArray<BTB::Budget::FViolation> Violations = Run->Budget.Evaluate();
		const double GpuMs = ReadNumber(Run->Report, TEXT("gpuFrameMs"), -1.0);
		if (GpuMs > Run->GpuBudgetMs)
		{
			Violations.Add(BTB::Budget::FViolation{TEXT("gpuFrameMs"), Run->GpuBudgetMs, GpuMs});
		}
		const double VramMB = ReadNumber(Run->Report, TEXT("vramMB"), -1.0);
		if (VramMB > Run->VramBudgetMB)
		{
			Violations.Add(BTB::Budget::FViolation{TEXT("vramMB"), Run->VramBudgetMB, VramMB});
		}
		const double AssemblyMs = ReadNumber(Run->Report, TEXT("totalAssemblyMs"), -1.0);
		if (Run->Scenario == TEXT("assembly") && AssemblyMs > Run->AssemblyBudgetMs)
		{
			Violations.Add(BTB::Budget::FViolation{TEXT("totalAssemblyMs"), Run->AssemblyBudgetMs, AssemblyMs});
		}

		TArray<TSharedPtr<FJsonValue>> JsonViolations;
		for (const BTB::Budget::FViolation& Violation : Violations)
		{
			const auto Entry = MakeShared<FJsonObject>();
			Entry->SetStringField(TEXT("name"), Violation.Name);
			Entry->SetNumberField(TEXT("budgetMs"), Violation.BudgetMs);
			Entry->SetNumberField(TEXT("measuredP95Ms"), Violation.MeasuredMs);
			JsonViolations.Add(MakeShared<FJsonValueObject>(Entry));
		}
		Run->Report->SetArrayField(TEXT("budgetViolations"), JsonViolations);
		if (Run->Budget.NumFrames() > 0 && Run->Budget.WriteCsv(Run->BudgetCsv))
		{
			UE_LOG(LogBTBBench, Display, TEXT("Budget CSV: %s"), *Run->BudgetCsv);
		}
		if (!Violations.IsEmpty())
		{
			Code = 2;
			UE_LOG(LogBTBBench, Warning, TEXT("Strict budget check failed: %d violation(s)"), Violations.Num());
		}
	}

	Run->Report->SetNumberField(TEXT("exitCode"), Code);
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
	UE_LOG(LogBTBBench, Display, TEXT("BTBBench %s | %s | %s | exit %d"),
		bSuccess && bSaved ? TEXT("PASS") : TEXT("FAIL"),
		*FPaths::ConvertRelativePathToFull(Run->Output), *Error, Code);
	FPlatformMisc::RequestExitWithStatus(false, bSaved || Code != 0 ? Code : 1);
}
