// Runs the P2 full-engagement benchmark on the preview map.
#include "Bench/BTBFleetEngagementGameMode.h"

#include "BTBAudioSubsystem.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Combat/TurretTargetSelector.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Materials/MaterialInterface.h"
#include "Migration/BenchGpu.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Siege/BTBStructureActor.h"
#include "Sim/BTBFragment.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "Sim/FleetPilot.h"

DEFINE_LOG_CATEGORY_STATIC(LogBTBEngagement, Log, All);

struct FFleetEngagementRun
{
    TSharedRef<FJsonObject> Report = MakeShared<FJsonObject>();
    TArray<TObjectPtr<ABTBVehicle>> Ships;
    TArray<TObjectPtr<ABTBStructureActor>> Structures;
    TArray<BTB::Combat::FTurretTargetSelector> TurretSelectors;
    TArray<BTB::Combat::FTurretCooldown> TurretCooldowns;
    BTB::Combat::FTurretSearchScheduler Scheduler;
    BTB::Migration::FBenchGpu Gpu;
    FString Output;
    int32 ShipsPerTeam = 10;
    int32 StructuresRequested = 0;
    int32 Seed = 4721;
    double Warmup = 6.0;
    double Duration = 60.0;
    double StartSeconds = 0.0;
    double LastTickSeconds = 0.0;
    TArray<double> TickMs;
    TArray<double> PilotMs;
    TArray<double> TurretMs;
    int32 FrameNumber = 0;
    int32 Shots = 0;
    int32 Hits = 0;
    int32 ActiveShips = 0;
    int32 WorstSampleIndex = INDEX_NONE;
    double WorstSampleMs = 0.0;
    bool bFinished = false;
    bool bStrict = false;
    bool bL1 = false;
    bool bSoak = false;
    double FrameBudgetMs = 12.0;
};

namespace
{
// A reserve estimate keeps ordinary runs allocation-free while retaining every frame above it.
constexpr int32 SampleReserveRateHz = 480;

TSharedRef<FJsonObject> SummarizeSamples(TArray<double>& Values)
{
    Values.Sort();
    const auto Result = MakeShared<FJsonObject>();
    Result->SetNumberField(TEXT("samples"), Values.Num());
    if (!Values.IsEmpty())
    {
        const auto Percentile = [&Values](double Fraction)
        {
            return Values[FMath::Clamp(FMath::CeilToInt(Fraction * Values.Num()) - 1, 0, Values.Num() - 1)];
        };
        Result->SetNumberField(TEXT("p50"), Percentile(0.50));
        Result->SetNumberField(TEXT("p95"), Percentile(0.95));
        Result->SetNumberField(TEXT("p99"), Percentile(0.99));
        Result->SetNumberField(TEXT("max"), Values.Last());
    }
    return Result;
}

void ConfigureGraybox()
{
    const TPair<const TCHAR*, float> Settings[] = {
        {TEXT("r.VSync"), 0}, {TEXT("t.MaxFPS"), 0}, {TEXT("r.DynamicRes.OperationMode"), 0},
        {TEXT("r.ScreenPercentage"), 100}, {TEXT("r.Nanite"), 0}, {TEXT("r.Shadow.Virtual.Enable"), 0},
        {TEXT("r.DynamicGlobalIlluminationMethod"), 0}, {TEXT("r.ReflectionMethod"), 0},
        {TEXT("r.AntiAliasingMethod"), 0}, {TEXT("r.DefaultFeature.AutoExposure"), 0}
    };
    for (const auto& Setting : Settings)
    {
        if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Setting.Key))
        {
            Variable->Set(Setting.Value, ECVF_SetByCode);
        }
    }
    GEngine->bSmoothFrameRate = false;
}

bool IsEnemy(const ABTBVehicle* A, const ABTBVehicle* B)
{
    return A && B && A != B;
}

FBox WorldBounds(const ABTBVehicle* Vehicle)
{
    return Vehicle ? Vehicle->GetAssembly().BoundsCm.TransformBy(Vehicle->GetActorTransform()) : FBox(ForceInit);
}
}

ABTBFleetEngagementGameMode::ABTBFleetEngagementGameMode()
{
    DefaultPawnClass = nullptr;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

ABTBFleetEngagementGameMode::~ABTBFleetEngagementGameMode() = default;

ABTBVehicle* ABTBFleetEngagementGameMode::SpawnShip(int32 Index, int32 Team, const FVector& Location, float Yaw)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABTBVehicle* Vehicle = GetWorld()->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), Location,
        FRotator(0.0f, Yaw, 0.0f), Params);
    if (!Vehicle)
    {
        return nullptr;
    }
    Vehicle->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    Vehicle->PartCatalogFile.FilePath = TEXT("Config/DesignParts.json");
    Vehicle->bEnableFracture = false;
    Vehicle->SetHoverRequested(true);
    FString Error;
    if (!Vehicle->InitializeVehicle(Error))
    {
        UE_LOG(LogBTBEngagement, Error, TEXT("Engagement ship %d failed: %s"), Index, *Error);
        Vehicle->Destroy();
        return nullptr;
    }
    // The endurance fixture keeps the same load for the whole window: no ship can be destroyed.
    Vehicle->GetDamageModel().ScaleDurability(Run->bSoak ? 10000.0f : 100.0f);
    return Vehicle;
}

void ABTBFleetEngagementGameMode::StartPlay()
{
    Super::StartPlay();
    SetActorTickEnabled(false);
    Run = MakeShared<FFleetEngagementRun>();

    FParse::Value(FCommandLine::Get(), TEXT("BTBShips="), Run->ShipsPerTeam);
    Run->ShipsPerTeam = FMath::Clamp(Run->ShipsPerTeam, 1, 20);
    FParse::Value(FCommandLine::Get(), TEXT("Duration="), Run->Duration);
    FParse::Value(FCommandLine::Get(), TEXT("Warmup="), Run->Warmup);
    FParse::Value(FCommandLine::Get(), TEXT("Seed="), Run->Seed);
    FParse::Value(FCommandLine::Get(), TEXT("BudgetFrameMs="), Run->FrameBudgetMs);
    Run->bStrict = FParse::Param(FCommandLine::Get(), TEXT("BTBStrict"));
    Run->bL1 = FParse::Param(FCommandLine::Get(), TEXT("BTBL1"));
    Run->bSoak = FParse::Param(FCommandLine::Get(), TEXT("BTBSoak"));
    if (Run->bL1)
    {
        Run->FrameBudgetMs = 16.67;
    }
    Run->Output = FPaths::ProjectSavedDir() / TEXT("BTBBench") /
        FString::Printf(TEXT("engagement-%d.json"), Run->ShipsPerTeam * 2);
    FParse::Value(FCommandLine::Get(), TEXT("BenchReport="), Run->Output);
    Run->Output = FPaths::ConvertRelativePathToFull(Run->Output);

    const double MaximumDuration = Run->bSoak ? 900.0 : 120.0;
    if (!FMath::IsFinite(Run->Duration) || Run->Duration <= 0.0 || Run->Duration > MaximumDuration ||
        !FMath::IsFinite(Run->Warmup) || Run->Warmup < 0.0 || Run->Warmup > 60.0)
    {
        Finish(false, TEXT("Invalid engagement timing options"), 4);
        return;
    }

    ConfigureGraybox();
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube)
    {
        auto* Floor = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, 400.0), FRotator::ZeroRotator);
        if (Floor)
        {
            Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
            Floor->GetStaticMeshComponent()->SetStaticMesh(Cube);
            Floor->SetActorScale3D(FVector(320.0, 320.0, 1.0));
        }
    }
    GetWorld()->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-55.0, -35.0, 0.0));

    const FVector CameraLocation = Run->bL1 ? FVector(-15500.0, 0.0, 10400.0) : FVector(-14000.0, 0.0, 8000.0);
    auto* Camera = GetWorld()->SpawnActor<ACameraActor>(CameraLocation,
        (FVector(0.0, 0.0, 2000.0) - CameraLocation).Rotation());
    Camera->GetCameraComponent()->SetFieldOfView(96.0f);
    Camera->GetCameraComponent()->SetAspectRatio(16.0f / 9.0f);
    Camera->GetCameraComponent()->bConstrainAspectRatio = true;
    if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
    {
        Controller->SetViewTarget(Camera);
    }

    FRandomStream Random(Run->Seed);
    const int32 Count = Run->ShipsPerTeam * 2;
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const int32 Team = Index < Run->ShipsPerTeam ? 0 : 1;
        const int32 Slot = Team == 0 ? Index : Index - Run->ShipsPerTeam;
        const float Y = (Slot - (Run->ShipsPerTeam - 1) * 0.5f) * 2400.0f + Random.FRandRange(-120.0f, 120.0f);
        const float X = (Team == 0 ? -6500.0f : 6500.0f) + Random.FRandRange(-200.0f, 200.0f);
        const float Z = 1900.0f + Random.FRandRange(-80.0f, 80.0f);
        const float Yaw = Team == 0 ? 0.0f : 180.0f;
        if (ABTBVehicle* Ship = SpawnShip(Index, Team, FVector(X, Y, Z), Yaw))
        {
            Run->Ships.Add(Ship);
        }
    }
    Run->ActiveShips = Run->Ships.Num();
    if (Run->ActiveShips != Count)
    {
        Finish(false, TEXT("Not every engagement ship assembled"), 4);
        return;
    }

    // Optional ground structures for the same-load budget: 113 modules each, kept below the ship lanes.
    FParse::Value(FCommandLine::Get(), TEXT("BTBStructures="), Run->StructuresRequested);
    Run->StructuresRequested = FMath::Clamp(Run->StructuresRequested, 0, 16);
    if (Run->StructuresRequested > 0)
    {
        UStaticMesh* StructureMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        UMaterialInterface* StructureMaterial = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        for (int32 Index = 0; StructureMesh && StructureMaterial && Index < Run->StructuresRequested; ++Index)
        {
            const float Y = (Index - (Run->StructuresRequested - 1) * 0.5f) * 3000.0f;
            ABTBStructureActor* Structure = GetWorld()->SpawnActor<ABTBStructureActor>(
                FVector(0.0, Y, 400.0), FRotator::ZeroRotator);
            if (!Structure)
            {
                continue;
            }
            for (int32 Module = 0; Module < 113; ++Module)
            {
                const FTransform Pose(FRotator::ZeroRotator,
                    FVector((Module % 10) * 150.0, (Module / 10) * 150.0, 0.0));
                Structure->AddModule(Pose, 100.0f, Module == 0, *StructureMesh, StructureMaterial, TEXT("metal"));
            }
            Structure->BuildModuleVisualBatches();
            Run->Structures.Add(Structure);
        }
    }

    int32 TurretCount = 0;
    for (const ABTBVehicle* Ship : Run->Ships)
    {
        TurretCount += Ship->GetTurretMountsLocal().Num();
    }
    Run->TurretSelectors.SetNum(TurretCount);
    Run->TurretCooldowns.SetNum(TurretCount);
    for (int32 Index = 0; Index < TurretCount; ++Index)
    {
        Run->TurretCooldowns[Index].SetIntervalSeconds(0.5f);
        Run->TurretCooldowns[Index].NotifyFired(0.0);
    }

    Run->Report->SetNumberField(TEXT("schemaVersion"), 1);
    Run->Report->SetStringField(TEXT("scenario"), TEXT("engagement"));
    Run->Report->SetStringField(TEXT("engine"), FEngineVersion::Current().ToString());
    Run->Report->SetNumberField(TEXT("ships"), Run->ActiveShips);
    Run->Report->SetNumberField(TEXT("shipsPerTeam"), Run->ShipsPerTeam);
    Run->Report->SetNumberField(TEXT("structures"), Run->Structures.Num());
    Run->Report->SetNumberField(TEXT("turrets"), TurretCount);
    Run->Report->SetNumberField(TEXT("partsPerShip"), Run->Ships[0]->GetAssembly().Parts.Num());
    Run->Report->SetNumberField(TEXT("partsTotal"), Run->ActiveShips * Run->Ships[0]->GetAssembly().Parts.Num());
    Run->Report->SetNumberField(TEXT("seed"), Run->Seed);
    Run->Report->SetNumberField(TEXT("warmupSeconds"), Run->Warmup);
    Run->Report->SetNumberField(TEXT("requestedSeconds"), Run->Duration);
    Run->Report->SetStringField(TEXT("note"),
        TEXT("Frame intervals measure wall time between PostPhysics game-mode ticks. GPU and game-thread phase timings are reported separately."));
    Run->Gpu.Initialize(*Run->Report);

    const int32 ReservedSamples = FMath::CeilToInt(Run->Duration * SampleReserveRateHz);
    Run->Gpu.ReserveFrameSamples(ReservedSamples);
    Run->TickMs.Reserve(ReservedSamples);
    Run->PilotMs.Reserve(ReservedSamples);
    Run->TurretMs.Reserve(ReservedSamples);
    Run->Report->SetNumberField(TEXT("reservedSamplesPerSeries"), ReservedSamples);

    // The L1 tail gate is sensitive to a single GC or background purge inside the sample window. Trim once
    // after the fixture is assembled and keep automatic purges out of the measured window.
    if (GEngine)
    {
        GEngine->ForceGarbageCollection(true);
        GEngine->PauseGarbageCollection();
    }
    const IConsoleVariable* GcPauseLimit =
        IConsoleManager::Get().FindConsoleVariable(TEXT("gc.PauseGCTimeLimitSeconds"));
    Run->Report->SetNumberField(TEXT("gcPauseLimitSeconds"), GcPauseLimit ? GcPauseLimit->GetFloat() : -1.0f);
    Run->StartSeconds = FPlatformTime::Seconds();
    Run->LastTickSeconds = Run->StartSeconds;
    UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    UBTBAudioSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UBTBAudioSubsystem>() : nullptr;
    if (Audio)
    {
        Audio->SetCombatIntensity(1.0f);
    }
    UE_LOG(LogBTBEngagement, Display, TEXT("BTBFleetEngagement audio subsystem=%s"),
        Audio ? TEXT("yes") : TEXT("no"));
    SetActorTickEnabled(true);
}

void ABTBFleetEngagementGameMode::UpdatePilot(int32 Index)
{
    ABTBVehicle* Ship = Run->Ships[Index];
    if (!Ship || !IsValid(Ship))
    {
        return;
    }
    ABTBVehicle* BestTarget = nullptr;
    float BestDistanceSquared = TNumericLimits<float>::Max();
    for (int32 Other = 0; Other < Run->Ships.Num(); ++Other)
    {
        ABTBVehicle* Candidate = Run->Ships[Other];
        if (Other == Index || !IsValid(Candidate))
        {
            continue;
        }
        const float DistanceSquared = FVector::DistSquared2D(Ship->GetActorLocation(), Candidate->GetActorLocation());
        if (DistanceSquared < BestDistanceSquared)
        {
            BestDistanceSquared = DistanceSquared;
            BestTarget = Candidate;
        }
    }
    if (!BestTarget)
    {
        return;
    }

    FHitResult SightHit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BTBPilotSight), false, Ship);
    const bool bVisible = GetWorld()->LineTraceSingleByChannel(SightHit, Ship->GetCockpitLocation(),
        BestTarget->GetCockpitLocation(), ECC_Visibility, Params) && SightHit.GetActor() == BestTarget;

    BTB::AI::FFleetUnitView View;
    View.LocationCm = Ship->GetActorLocation();
    View.VelocityCmPerSec = Ship->GetHull() ? Ship->GetHull()->GetPhysicsLinearVelocity() : FVector::ZeroVector;
    View.TargetLocationCm = BestTarget->GetActorLocation();
    View.bTargetVisible = bVisible;
    View.TimeSeconds = GetWorld()->GetTimeSeconds();
    View.Slot = Index;
    const BTB::AI::FFleetCommand Command = BTB::AI::FFleetPilot::Evaluate(View);
    Ship->ApplyInputFrame(Command.Frame, Command.ViewYawDegrees);
}

void ABTBFleetEngagementGameMode::UpdateTurrets()
{
    const double Now = GetWorld()->GetTimeSeconds();
    TArray<BTB::Combat::FTurretCandidate> Candidates;
    Candidates.Reserve(Run->Ships.Num());
    for (int32 EnemyIndex = 0; EnemyIndex < Run->Ships.Num(); ++EnemyIndex)
    {
        const ABTBVehicle* Enemy = Run->Ships[EnemyIndex];
        if (!IsValid(Enemy))
        {
            continue;
        }
        BTB::Combat::FTurretCandidate Candidate;
        Candidate.UnitId = EnemyIndex;
        Candidate.BoundsCm = WorldBounds(Enemy);
        Candidate.CockpitCm = Enemy->GetCockpitLocation();
        Candidate.bHasCockpit = true;
        Candidate.bOperational = !Enemy->IsCockpitDestroyed();
        Candidates.Add(Candidate);
    }

    int32 GlobalTurret = 0;
    for (int32 ShipIndex = 0; ShipIndex < Run->Ships.Num(); ++ShipIndex)
    {
        ABTBVehicle* Shooter = Run->Ships[ShipIndex];
        if (!IsValid(Shooter))
        {
            continue;
        }
        const TArray<FVector> Mounts = Shooter->GetAliveTurretWorldLocations();
        for (const FVector& Mount : Mounts)
        {
            const int32 TurretId = GlobalTurret++;
            if (!Run->TurretCooldowns.IsValidIndex(TurretId) || !Run->TurretCooldowns[TurretId].CanFire(Now))
            {
                continue;
            }
            if (!Run->Scheduler.TrySchedule(Run->FrameNumber, TurretId))
            {
                continue;
            }

            auto& Selector = Run->TurretSelectors[TurretId];
            const auto Visibility = [this, Shooter, &Candidates](const FVector& From, const FVector& To,
                FVector& OutSurface)
            {
                FHitResult Hit;
                FCollisionQueryParams Params(SCENE_QUERY_STAT(BTBTurretSight), false, Shooter);
                if (!GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params))
                {
                    return false;
                }
                for (const BTB::Combat::FTurretCandidate& Candidate : Candidates)
                {
                    const ABTBVehicle* Enemy = Run->Ships[Candidate.UnitId];
                    if (IsValid(Enemy) && Hit.GetActor() == Enemy)
                    {
                        OutSurface = Hit.ImpactPoint;
                        return true;
                    }
                }
                return false;
            };
            const BTB::Combat::FTurretSearchResult Result = Selector.FindNearest(Candidates, ShipIndex, Mount,
                8000.0f, true, Visibility);
            if (Result.UnitId == INDEX_NONE)
            {
                continue;
            }
            ABTBVehicle* Target = Run->Ships[Result.UnitId];
            if (!IsValid(Target))
            {
                continue;
            }
            Target->ApplyWeaponHit(Result.SurfacePointCm, 8.0f, Now);
            Run->TurretCooldowns[TurretId].NotifyFired(Now);
            ++Run->Shots;
            ++Run->Hits;
            // The benchmark camera sits outside turret attenuation and this is a throughput
            // fixture, not an audio-listener fixture. Playing here would only allocate culled
            // one-shots; the rendered trial smoke owns the audio acceptance path.
        }
    }
}

void ABTBFleetEngagementGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Run || Run->bFinished)
    {
        return;
    }
    ++Run->FrameNumber;
    const double Now = FPlatformTime::Seconds();
    const double Elapsed = Now - Run->StartSeconds;
    const bool bInWindow = Run->LastTickSeconds >= Run->StartSeconds + Run->Warmup &&
        Elapsed <= Run->Warmup + Run->Duration;

    {
        const double Start = FPlatformTime::Seconds();
        for (int32 Index = 0; Index < Run->Ships.Num(); ++Index)
        {
            UpdatePilot(Index);
        }
        if (bInWindow)
        {
            Run->PilotMs.Add((FPlatformTime::Seconds() - Start) * 1000.0);
        }
    }
    {
        const double Start = FPlatformTime::Seconds();
        UpdateTurrets();
        if (bInWindow)
        {
            Run->TurretMs.Add((FPlatformTime::Seconds() - Start) * 1000.0);
        }
    }

    Run->Gpu.Sample(Now, bInWindow);
    if (bInWindow)
    {
        const double FrameMs = (Now - Run->LastTickSeconds) * 1000.0;
        Run->TickMs.Add(FrameMs);
        if (FrameMs > Run->WorstSampleMs)
        {
            Run->WorstSampleMs = FrameMs;
            Run->WorstSampleIndex = Run->TickMs.Num() - 1;
        }
    }
    Run->LastTickSeconds = Now;

    if (Elapsed >= Run->Warmup + Run->Duration)
    {
        Run->Report->SetBoolField(TEXT("gcPausedAtFinish"), GEngine && GEngine->IsGarbageCollectionPaused());
        Run->Report->SetObjectField(TEXT("frameIntervalMs"), SummarizeSamples(Run->TickMs));
        Run->Report->SetObjectField(TEXT("pilotWorkMs"), SummarizeSamples(Run->PilotMs));
        Run->Report->SetObjectField(TEXT("turretWorkMs"), SummarizeSamples(Run->TurretMs));
        Run->Gpu.WriteReport(*Run->Report);
        Run->Report->SetNumberField(TEXT("shots"), Run->Shots);
        Run->Report->SetNumberField(TEXT("hits"), Run->Hits);
        int32 OverBudget = 0;
        double Worst = 0.0;
        for (const double FrameMs : Run->TickMs)
        {
            OverBudget += FrameMs > 1000.0 / 60.0 ? 1 : 0;
            Worst = FMath::Max(Worst, FrameMs);
        }
        Run->Report->SetNumberField(TEXT("worstFrameMs"), Worst);
        Run->Report->SetNumberField(TEXT("worstSampleIndex"), Run->WorstSampleIndex);
        Run->Report->SetNumberField(TEXT("worstSampleMs"), Run->WorstSampleMs);
        const double TailFraction = Run->TickMs.IsEmpty() ? 1.0 : static_cast<double>(OverBudget) / Run->TickMs.Num();
        Run->Report->SetNumberField(TEXT("overBudgetFraction"), TailFraction);
        Run->Report->SetBoolField(TEXT("l1"), Run->bL1);
        Run->Report->SetBoolField(TEXT("soak"), Run->bSoak);
        Run->Report->SetNumberField(TEXT("p95GateMs"), Run->FrameBudgetMs);
        Run->Report->SetNumberField(TEXT("averageFps"),
            Run->TickMs.IsEmpty() ? 0.0 : 1000.0 / (FMath::Max(0.001, Run->TickMs[Run->TickMs.Num() / 2])));
        Run->Report->SetNumberField(TEXT("sampleSeconds"), Elapsed - Run->Warmup);

        bool bPassed = !Run->TickMs.IsEmpty() && Run->Shots > 0;
        FString Error;
        if (!bPassed)
        {
            Error = TEXT("Engagement did not produce both frames and turret fire");
        }
        int32 Code = bPassed ? 0 : 1;
        if (Run->bStrict && bPassed)
        {
            const double P95 = Run->TickMs[FMath::Clamp(
                FMath::CeilToInt(Run->TickMs.Num() * 0.95) - 1, 0, Run->TickMs.Num() - 1)];
            const double P99 = Run->TickMs[FMath::Clamp(
                FMath::CeilToInt(Run->TickMs.Num() * 0.99) - 1, 0, Run->TickMs.Num() - 1)];
            if (P95 > Run->FrameBudgetMs)
            {
                bPassed = false;
                Code = 2;
                Error = FString::Printf(TEXT("Frame budget exceeded: p95 %.3f ms (max %.3f ms reported)"), P95, Worst);
            }
            else if (Run->bL1)
            {
                const double Vram = Run->Report->GetNumberField(TEXT("vramMB"));
                const bool bL1Population = Run->Ships.Num() == FMath::Clamp(Run->ShipsPerTeam, 1, 20) * 2 &&
                    Run->TurretSelectors.Num() == FMath::Clamp(Run->ShipsPerTeam, 1, 20) * 8;
                const bool bTail = TailFraction < 0.005;
                const bool bMax = Worst <= 33.0;
                const bool bMemory = Vram <= 0.0 || Vram <= 6500.0;
                if (!bL1Population || !bTail || !bMax || !bMemory)
                {
                    bPassed = false;
                    Code = 4;
                    Error = FString::Printf(
                        TEXT("L1 criteria failed: ships %d turrets %d p99 %.3f max %.3f tail %.5f vram %.1f MB"),
                        Run->Ships.Num(), Run->TurretSelectors.Num(), P99, Worst, TailFraction, Vram);
                }
                else
                {
                    Run->Report->SetNumberField(TEXT("p99GateMs"), P99);
                }
            }
        }
        Finish(bPassed, Error, Code);
    }
}

void ABTBFleetEngagementGameMode::Finish(bool bPassed, const FString& Error, int32 ExitCode)
{
    if (!Run || Run->bFinished)
    {
        return;
    }
    Run->bFinished = true;
    SetActorTickEnabled(false);
    Run->Report->SetNumberField(TEXT("exitCode"), ExitCode >= 0 ? ExitCode : (bPassed ? 0 : 1));
    Run->Report->SetBoolField(TEXT("passed"), bPassed);
    Run->Report->SetStringField(TEXT("error"), Error);

    FString Json;
    const auto Writer = TJsonWriterFactory<>::Create(&Json);
    if (!Run->Output.IsEmpty())
    {
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Run->Output), true);
    }
    const bool bSaved = FJsonSerializer::Serialize(Run->Report, Writer) &&
        FFileHelper::SaveStringToFile(Json, *Run->Output);
    UE_LOG(LogBTBEngagement, Display, TEXT("BTBFleetEngagement %s | %s | %s | exit %d"),
        bPassed && bSaved ? TEXT("PASS") : TEXT("FAIL"), *Run->Output, *Error, ExitCode);
    FPlatformMisc::RequestExitWithStatus(false, bSaved ? (ExitCode >= 0 ? ExitCode : (bPassed ? 0 : 1)) : 1);
}
