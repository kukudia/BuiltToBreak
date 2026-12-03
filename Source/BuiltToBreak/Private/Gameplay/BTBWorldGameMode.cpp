// Exploration world hosting, player spawn and the streaming/edit smoke.
#include "Gameplay/BTBWorldGameMode.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/BTBWorldPlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "UnrealClient.h"
#include "Weather/BTBMeteor.h"
#include "Weather/BTBTornado.h"
#include "World/BTBWorldStage.h"

ABTBWorldGameMode::ABTBWorldGameMode()
{
    DefaultPawnClass = nullptr;
    PlayerControllerClass = ABTBWorldPlayerController::StaticClass();
    HUDClass = nullptr;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ABTBWorldGameMode::StartPlay()
{
    Super::StartPlay();
    const bool bWorldSmoke = FParse::Param(FCommandLine::Get(), TEXT("BTBWorldSmoke"));
    bWeatherSmoke = FParse::Param(FCommandLine::Get(), TEXT("BTBWeatherSmoke"));
    bSmoke = bWorldSmoke || bWeatherSmoke;

    for (TActorIterator<ABTBWorldStage> It(GetWorld()); It; ++It)
    {
        Stage = *It;
        break;
    }
    if (!Stage)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Stage = GetWorld()->SpawnActor<ABTBWorldStage>(ABTBWorldStage::StaticClass(), FVector::ZeroVector,
            FRotator::ZeroRotator, Params);
    }

    FString Error;
    if (!Stage || !Stage->InitializeWorld(Error))
    {
        CommandStatus = Error.IsEmpty() ? TEXT("The exploration world did not initialize.") : Error;
        if (bSmoke)
        {
            FinishSmoke(false, CommandStatus);
        }
        return;
    }
    SpawnWorldLighting();

    SpawnPlayer();
    if (!IsValid(PlayerVehicle))
    {
        CommandStatus = TEXT("The exploration vehicle did not spawn.");
        if (bSmoke)
        {
            FinishSmoke(false, CommandStatus);
        }
        return;
    }
    Guard = MakeUnique<BTB::World::FPlayerStreamingGuard>(Stage->GetSettings());

    if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
    {
        Controller->SetViewTarget(PlayerVehicle);
    }
    Stage->SetFocus(PlayerVehicle->GetActorLocation());

    // Collision probe: the opening ring must answer a downward trace before physics relies on it.
    const FVector Probe = Stage->GetSpawnPositionCm() + FVector(0.0f, 0.0f, 3000.0f);
    FHitResult ProbeHit;
    if (GetWorld()->LineTraceSingleByChannel(ProbeHit, Probe, Probe - FVector(0.0f, 0.0f, 8000.0f),
        ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(BTBWorldProbe), false, PlayerVehicle)))
    {
        UE_LOG(LogTemp, Display, TEXT("BTBWorldSmoke: terrain probe hit %s at %.0f cm"),
            *GetNameSafe(ProbeHit.GetActor()), ProbeHit.ImpactPoint.Z);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("BTBWorldSmoke: terrain probe missed"));
    }

    if (bSmoke)
    {
        OutputPath = FPaths::ProjectSavedDir() /
            (bWeatherSmoke ? TEXT("BTBWeather/weather-smoke.json") : TEXT("BTBWorld/world-smoke.json"));
        FString Override;
        const TCHAR* ReportParam = bWeatherSmoke ? TEXT("WeatherReport=") : TEXT("WorldReport=");
        if (FParse::Value(FCommandLine::Get(), ReportParam, Override) && !Override.IsEmpty())
        {
            OutputPath = FPaths::ConvertRelativePathToFull(Override);
        }
        FParse::Value(FCommandLine::Get(), TEXT("WorldScreenshot="), ScreenshotPath);
        SmokeStartedAt = GetWorld()->GetTimeSeconds();
        StepStartedAt = SmokeStartedAt;
        UE_LOG(LogTemp, Display, TEXT("BTBWorldSmoke: ready (columns=%d, generated=%d)"),
            Stage->GetLoadedColumnCount(), Stage->GetGeneratedColumnCount());
    }
    else
    {
        Weather.StartExploration(GetWorld()->GetTimeSeconds(), Stage->GetSeed());
    }
}

void ABTBWorldGameMode::SpawnWorldLighting()
{
    bool bHasSun = false;
    bool bHasSkyAtmosphere = false;
    bool bHasSkyLight = false;
    for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
    {
        bHasSun = true;
        break;
    }
    for (TActorIterator<ASkyAtmosphere> It(GetWorld()); It; ++It)
    {
        bHasSkyAtmosphere = true;
        break;
    }
    for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
    {
        bHasSkyLight = true;
        break;
    }

    if (!bHasSkyAtmosphere)
    {
        GetWorld()->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
    }
    if (!bHasSun)
    {
        ADirectionalLight* Sun = GetWorld()->SpawnActor<ADirectionalLight>(FVector(0.0f, 0.0f, 10000.0f),
            FRotator(-42.0f, 35.0f, 0.0f));
        if (Sun && Sun->GetComponent())
        {
            UDirectionalLightComponent* Light = Sun->GetComponent();
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetIntensity(2.8f);
            Light->SetLightColor(FLinearColor(1.0f, 0.94f, 0.84f));
            Light->bAtmosphereSunLight = true;
            Light->ForwardShadingPriority = 1;
        }
    }
    if (!bHasSkyLight)
    {
        ASkyLight* Sky = GetWorld()->SpawnActor<ASkyLight>(FVector(0.0f, 0.0f, 5000.0f), FRotator::ZeroRotator);
        if (Sky && Sky->GetLightComponent())
        {
            Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
            Sky->GetLightComponent()->SourceType = ESkyLightSourceType::SLS_CapturedScene;
            Sky->GetLightComponent()->bRealTimeCapture = true;
            Sky->GetLightComponent()->SetIntensity(3.0f);
        }
    }
}

void ABTBWorldGameMode::TickWeather(double NowSeconds)
{
    if (!IsValid(PlayerVehicle))
    {
        return;
    }
    ProcessWeatherFrame(Weather.TickExploration(NowSeconds, PlayerVehicle->GetActorLocation()));
}

void ABTBWorldGameMode::ProcessWeatherFrame(const BTB::Weather::FWeatherFrame& Frame)
{
    for (const BTB::Weather::FMeteorSpawn& Spawn : Frame.Meteors)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        ABTBMeteor* Meteor = GetWorld()->SpawnActor<ABTBMeteor>(ABTBMeteor::StaticClass(), Spawn.LaunchCm,
            FRotator::ZeroRotator, Params);
        if (Meteor)
        {
            Meteor->Initialize(Spawn, Weather.GetSettings().MeteorLifetimeSeconds);
            Meteors.Add(Meteor);
            ++MeteorSpawnTotal;
        }
    }

    if (Frame.Tornado.IsSet() && !IsValid(Tornado))
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Tornado = GetWorld()->SpawnActor<ABTBTornado>(ABTBTornado::StaticClass(), Frame.Tornado->FocusCm,
            FRotator::ZeroRotator, Params);
        if (Tornado)
        {
            Tornado->Initialize(Frame.Tornado.GetValue());
            bTornadoSpawned = true;
            if (!ScreenshotPath.IsEmpty())
            {
                FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(ScreenshotPath), true, false);
                ScreenshotPath.Reset();
            }
        }
    }

    if (Frame.WarningSeconds != INDEX_NONE)
    {
        LastWarningSeconds = Frame.WarningSeconds;
        if (Frame.WarningSeconds > 0)
        {
            bWarningObserved = true;
        }
        if (Frame.WarningSeconds > 0 && GEngine)
        {
            const TCHAR* Name = Weather.GetCurrentEvent() == BTB::Weather::EWeatherEvent::Tornado
                ? TEXT("Tornado") : TEXT("Meteor shower");
            GEngine->AddOnScreenDebugMessage(77, 1.0f, FColor::Orange,
                FString::Printf(TEXT("%s in %d s"), Name, Frame.WarningSeconds));
        }
    }

    if (!Weather.HasEvent() && IsValid(Tornado))
    {
        Tornado->Destroy();
        Tornado = nullptr;
    }

    for (int32 Index = Meteors.Num() - 1; Index >= 0; --Index)
    {
        if (!IsValid(Meteors[Index]))
        {
            Meteors.RemoveAt(Index);
        }
    }
    MeteorPeak = FMath::Max(MeteorPeak, GetMeteorCount());
}

int32 ABTBWorldGameMode::GetMeteorCount() const
{
    int32 Count = 0;
    for (const ABTBMeteor* Meteor : Meteors)
    {
        Count += IsValid(Meteor) ? 1 : 0;
    }
    return Count;
}

void ABTBWorldGameMode::RunWeatherSmoke()
{
    if (!IsValid(Stage) || !IsValid(PlayerVehicle))
    {
        FinishSmoke(false, TEXT("The weather world or vehicle disappeared."));
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - SmokeStartedAt > 60.0)
    {
        FinishSmoke(false, FString::Printf(TEXT("Weather smoke timed out in step %d."), WeatherStep));
        return;
    }

    const FVector Focus = PlayerVehicle->GetActorLocation();
    switch (WeatherStep)
    {
    case 0:
    {
        Weather.Clear();
        BTB::Weather::FWeatherSettings& Settings = Weather.GetMutableSettings();
        Settings.WarningSeconds = 1.0f;
        Settings.MeteorDurationSeconds = 2.0f;
        Settings.MeteorIntervalSeconds = 0.1f;
        Settings.MeteorFlightSeconds = 0.5f;
        Settings.MeteorLaunchHeightCm = 3000.0f;
        Settings.MeteorLifetimeSeconds = 0.8f;
        Settings.MeteorRadiusCm = 2000.0f;
        Settings.MeteorMinScale = 1.6f;
        Settings.MeteorMaxScale = 2.0f;
        Settings.TornadoDurationSeconds = 2.0f;
        Weather.StartExploration(Now, Stage->GetSeed());
        if (!Weather.BeginEvent(BTB::Weather::EWeatherEvent::MeteorShower, Now))
        {
            FinishSmoke(false, TEXT("The forced meteor event did not start."));
            return;
        }
        WeatherStep = 1;
        StepStartedAt = Now;
        break;
    }
    case 1:
    {
        ProcessWeatherFrame(Weather.Tick(Now, Focus));
        if (Now >= Weather.GetStartsAt() + 0.2)
        {
            if (GetMeteorCount() <= 0)
            {
                FinishSmoke(false, TEXT("The meteor shower spawned no meteors."));
                return;
            }
            WeatherStep = 2;
            StepStartedAt = Now;
        }
        break;
    }
    case 2:
    {
        ProcessWeatherFrame(Weather.Tick(Now, Focus));
        if (!Weather.HasEvent())
        {
            if (GetMeteorCount() > 0)
            {
                break;
            }
            if (!Weather.BeginEvent(BTB::Weather::EWeatherEvent::Tornado, Now))
            {
                FinishSmoke(false, TEXT("The forced tornado event did not start."));
                return;
            }
            WeatherStep = 3;
            StepStartedAt = Now;
        }
        else if (Now - StepStartedAt > 8.0)
        {
            FinishSmoke(false, TEXT("The meteor event did not finish."));
        }
        break;
    }
    case 3:
    {
        ProcessWeatherFrame(Weather.Tick(Now, Focus));
        if (Now < Weather.GetStartsAt())
        {
            break;
        }
        if (!IsValid(Tornado))
        {
            FinishSmoke(false, TEXT("The tornado event spawned no tornado."));
            return;
        }
        bTornadoSpawned = true;
        if (Now >= Weather.GetStartsAt() + 0.2)
        {
            WeatherStep = 4;
            StepStartedAt = Now;
        }
        break;
    }
    case 4:
    {
        ProcessWeatherFrame(Weather.Tick(Now, Focus));
        if (!Weather.HasEvent() && !IsValid(Tornado))
        {
            FinishSmoke(true, FString());
        }
        else if (Now - StepStartedAt > 8.0)
        {
            FinishSmoke(false, TEXT("The tornado did not finish and clean up."));
        }
        break;
    }
    default:
        break;
    }
}

void ABTBWorldGameMode::SpawnPlayer()
{
    const FVector Spawn = Stage->GetSpawnPositionCm() + FVector(0.0f, 0.0f, 200.0f);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    PlayerVehicle = GetWorld()->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), Spawn, FRotator::ZeroRotator,
        Params);
    if (!PlayerVehicle)
    {
        return;
    }
    PlayerVehicle->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    PlayerVehicle->PartCatalogFile.FilePath = TEXT("Config/DesignParts.json");
    PlayerVehicle->bIsPlayerVehicle = true;
    PlayerVehicle->bEnableFracture = false;
    FString Error;
    if (!PlayerVehicle->InitializeVehicle(Error))
    {
        UE_LOG(LogTemp, Error, TEXT("BTB world could not assemble the player: %s"), *Error);
        PlayerVehicle->Destroy();
        PlayerVehicle = nullptr;
        return;
    }
    PlayerVehicle->SetHoverRequested(true);
}

void ABTBWorldGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Stage && IsValid(PlayerVehicle))
    {
        UBTBHullBody* Hull = PlayerVehicle->GetHull();
        const FVector Position = PlayerVehicle->GetActorLocation();
        const FVector Velocity = Hull ? Hull->GetPhysicsLinearVelocity() : FVector::ZeroVector;
        const FBox Bounds = PlayerVehicle->GetAssembly().BoundsCm;
        const FVector Extents = Bounds.IsValid ? Bounds.GetExtent() : FVector(400.0f, 400.0f, 300.0f);

        BTB::World::FStreamingGuardOutput GuardOutput;
        if (Guard)
        {
            GuardOutput = Guard->Tick(Position, Velocity, Extents, DeltaSeconds,
                [this](const FBox& Area) { return Stage->GetAreaReadiness(Area); });
            Stage->SetFocus(GuardOutput.Focus);
        }
        else
        {
            Stage->SetFocus(Position);
        }

        if (Guard && GuardOutput.bHold)
        {
            if (Hull)
            {
                Hull->SetPhysicsLinearVelocity(FVector::ZeroVector);
                Hull->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
                if (Hull->IsSimulatingPhysics())
                {
                    Hull->SetSimulatePhysics(false);
                }
            }
            const FVector Safe = Guard->GetLastSafePosition();
            if (!Position.Equals(Safe, 1.0f))
            {
                PlayerVehicle->SetActorLocation(Safe, false, nullptr, ETeleportType::TeleportPhysics);
            }
        }
        else if (Guard)
        {
            if (GuardOutput.bTeleport)
            {
                PlayerVehicle->SetActorLocation(GuardOutput.Position, false, nullptr, ETeleportType::TeleportPhysics);
            }
            if (Hull)
            {
                if (!Hull->IsSimulatingPhysics())
                {
                    Hull->SetSimulatePhysics(true);
                }
                Hull->SetPhysicsLinearVelocity(GuardOutput.Velocity);
            }
        }
    }
    if (bSmoke && !bFinished)
    {
        if (bWeatherSmoke)
        {
            RunWeatherSmoke();
        }
        else
        {
            RunSmoke();
        }
    }
    else if (!bSmoke)
    {
        TickWeather(GetWorld()->GetTimeSeconds());
    }
}

FIntVector ABTBWorldGameMode::ColumnOf(const FVector& Location) const
{
    const float Span = Stage->GetSettings().GetColumnSpanCm();
    return FIntVector(FMath::FloorToInt(Location.X / Span), FMath::FloorToInt(Location.Y / Span), 0);
}

void ABTBWorldGameMode::TeleportPlayer(const FVector& Location)
{
    if (!IsValid(PlayerVehicle))
    {
        return;
    }
    PlayerVehicle->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
    if (UBTBHullBody* Hull = PlayerVehicle->GetHull())
    {
        Hull->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Hull->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    }
    Stage->SetFocus(Location);
}

bool ABTBWorldGameMode::EditTerrainAtVehicle(bool bBuild)
{
    if (!IsValid(PlayerVehicle) || !Stage)
    {
        return false;
    }
    const FVector Aim = PlayerVehicle->GetActorLocation() + PlayerVehicle->GetActorForwardVector() * 1400.0f;
    return Stage->EditTerrainAt(Aim, 1, bBuild ? 1 : -1) > 0;
}

void ABTBWorldGameMode::RunSmoke()
{
    if (!IsValid(Stage) || !IsValid(PlayerVehicle))
    {
        FinishSmoke(false, TEXT("The exploration world or vehicle disappeared."));
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - SmokeStartedAt > 120.0)
    {
        FinishSmoke(false, FString::Printf(TEXT("World smoke timed out in step %d."), Step));
        return;
    }

    const BTB::World::FWorldGenerationSettings& Settings = Stage->GetSettings();
    const float Span = Settings.GetColumnSpanCm();
    const int32 ExpectedColumns = (Settings.LoadRadius * 2 + 1) * (Settings.LoadRadius * 2 + 1);
    FString Error;
    switch (Step)
    {
    case 0:
    {
        if (Stage->GetLoadedColumnCount() < ExpectedColumns ||
            Stage->GetColumnActorCount() < ExpectedColumns)
        {
            FinishSmoke(false, FString::Printf(TEXT("Initial ring incomplete: loaded %d, actors %d, expected %d."),
                Stage->GetLoadedColumnCount(), Stage->GetColumnActorCount(), ExpectedColumns));
            return;
        }
        GeneratedAtStart = Stage->GetGeneratedColumnCount();
        StartColumn = ColumnOf(PlayerVehicle->GetActorLocation());
        const FVector Target = PlayerVehicle->GetActorLocation() + FVector(Span * 8.0f, 0.0f, 0.0f);
        const FIntVector TargetCell(FMath::FloorToInt(Target.X / Settings.CellSizeCm),
            FMath::FloorToInt(Target.Y / Settings.CellSizeCm), 0);
        const int32 Surface = Stage->EnsureSurfaceZAt(TargetCell.X, TargetCell.Y);
        TeleportPlayer(FVector(Target.X, Target.Y, (Surface + 2) * Settings.CellSizeCm + 200.0f));
        Step = 1;
        StepStartedAt = Now;
        break;
    }
    case 1:
    {
        NewColumn = ColumnOf(PlayerVehicle->GetActorLocation());
        if (Stage->GetGeneratedColumnCount() >= GeneratedAtStart + 8 && !Stage->HasColumnActor(StartColumn) &&
            Stage->HasColumnActor(NewColumn) && Stage->GetLoadedColumnCount() >= ExpectedColumns && Guard && !Guard->IsWaiting())
        {
            // Collision must have held the vehicle above the new terrain during the streaming wait.
            const FVector Location = PlayerVehicle->GetActorLocation();
            const FIntVector Cell(FMath::FloorToInt(Location.X / Settings.CellSizeCm),
                FMath::FloorToInt(Location.Y / Settings.CellSizeCm), 0);
            const int32 Surface = Stage->GetSurfaceZAt(Cell.X, Cell.Y);
            if (Surface >= 0 && Location.Z < (Surface + 1) * Settings.CellSizeCm)
            {
                FinishSmoke(false, FString::Printf(TEXT("The vehicle fell through the terrain (z %.0f, surface %d)."),
                    Location.Z, Surface));
                return;
            }
            GeneratedAtMove = Stage->GetGeneratedColumnCount();
            Step = 2;
            StepStartedAt = Now;
        }
        else if (Now - StepStartedAt > 30.0)
        {
            FinishSmoke(false, FString::Printf(
                TEXT("Streaming did not settle: old actor %d, new actor %d, loaded %d, generated %d."),
                Stage->HasColumnActor(StartColumn) ? 1 : 0, Stage->HasColumnActor(NewColumn) ? 1 : 0,
                Stage->GetLoadedColumnCount(), Stage->GetGeneratedColumnCount()));
        }
        break;
    }
    case 2:
    {
        // Edit one surface cell near the player, then move eight columns away to unload its column.
        const FVector Origin = PlayerVehicle->GetActorLocation();
        const FIntVector EditCell(FMath::FloorToInt((Origin.X + 1000.0f) / Settings.CellSizeCm),
            FMath::FloorToInt((Origin.Y + 1000.0f) / Settings.CellSizeCm), 0);
        const int32 Surface = Stage->GetSurfaceZAt(EditCell.X, EditCell.Y);
        if (Surface < 0)
        {
            FinishSmoke(false, TEXT("No terrain surface under the edit point."));
            return;
        }
        EditPoint = FVector((EditCell.X + 0.5f) * Settings.CellSizeCm, (EditCell.Y + 0.5f) * Settings.CellSizeCm,
            (Surface + 0.5f) * Settings.CellSizeCm);
        EditBefore = Stage->GetCellAt(EditPoint);
        if (Stage->EditTerrainAt(EditPoint, 1, -1) <= 0)
        {
            FinishSmoke(false, TEXT("Terrain edit changed no cells."));
            return;
        }
        EditAfter = Stage->GetCellAt(EditPoint);
        if (EditAfter == EditBefore)
        {
            FinishSmoke(false, TEXT("Terrain edit did not change the sampled cell."));
            return;
        }
        EditedColumn = FIntVector(FMath::FloorToInt(static_cast<float>(EditCell.X) / Settings.ChunkSize),
            FMath::FloorToInt(static_cast<float>(EditCell.Y) / Settings.ChunkSize), 0);
        EditedColumnGeneration = Stage->GetColumnGenerationSerial(EditedColumn);

        const FVector Far = Origin - FVector(Span * 8.0f, 0.0f, 0.0f);
        const FIntVector FarCell(FMath::FloorToInt(Far.X / Settings.CellSizeCm),
            FMath::FloorToInt(Far.Y / Settings.CellSizeCm), 0);
        const int32 FarSurface = Stage->EnsureSurfaceZAt(FarCell.X, FarCell.Y);
        if (!ScreenshotPath.IsEmpty())
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(ScreenshotPath), true, false);
            ScreenshotPath.Reset();
        }
        TeleportPlayer(FVector(Far.X, Far.Y, (FarSurface + 2) * Settings.CellSizeCm + 200.0f));
        Step = 3;
        StepStartedAt = Now;
        break;
    }
    case 3:
    {
        if (!Stage->HasColumnActor(EditedColumn) && Guard && !Guard->IsWaiting() &&
            Stage->GetLoadedColumnCount() >= ExpectedColumns)
        {
            GeneratedBeforeReturn = Stage->GetGeneratedColumnCount();
            TeleportPlayer(EditPoint + FVector(0.0f, 0.0f, 300.0f));
            Step = 4;
            StepStartedAt = Now;
        }
        else if (Now - StepStartedAt > 30.0)
        {
            FinishSmoke(false, TEXT("The edited column did not unload."));
        }
        break;
    }
    case 4:
    {
        if (Stage->HasColumnActor(EditedColumn) && Guard && !Guard->IsWaiting() &&
            Stage->GetLoadedColumnCount() >= ExpectedColumns)
        {
            const uint8 Reloaded = Stage->GetCellAt(EditPoint);
            if (Reloaded != EditAfter)
            {
                FinishSmoke(false, FString::Printf(TEXT("The edit did not survive reload: %d then %d."),
                    EditAfter, Reloaded));
                return;
            }
            if (Stage->GetColumnGenerationSerial(EditedColumn) != EditedColumnGeneration)
            {
                FinishSmoke(false, FString::Printf(TEXT("Reload regenerated the edited column (serial %d then %d)."),
                    EditedColumnGeneration, Stage->GetColumnGenerationSerial(EditedColumn)));
                return;
            }
            FinishSmoke(true, FString());
        }
        else if (Now - StepStartedAt > 30.0)
        {
            FinishSmoke(false, TEXT("The edited column did not stream back in."));
        }
        break;
    }
    default:
        break;
    }
}

void ABTBWorldGameMode::FinishSmoke(bool bPassed, const FString& Error)
{
    if (bFinished)
    {
        return;
    }
    bFinished = true;
    SetActorTickEnabled(false);

    TSharedPtr<FJsonObject> Report = MakeShared<FJsonObject>();
    Report->SetNumberField(TEXT("schemaVersion"), 1);
    Report->SetBoolField(TEXT("passed"), bPassed);
    Report->SetStringField(TEXT("error"), Error);
    if (IsValid(Stage))
    {
        const BTB::World::FWorldGenerationSettings& Settings = Stage->GetSettings();
        Report->SetNumberField(TEXT("seed"), Stage->GetSeed());
        Report->SetNumberField(TEXT("cellSizeCm"), Settings.CellSizeCm);
        Report->SetNumberField(TEXT("chunkSize"), Settings.ChunkSize);
        Report->SetNumberField(TEXT("worldHeight"), Settings.WorldHeight);
        Report->SetNumberField(TEXT("loadRadius"), Settings.LoadRadius);
        Report->SetNumberField(TEXT("unloadRadius"), Settings.UnloadRadius);
        Report->SetNumberField(TEXT("loadedColumns"), Stage->GetLoadedColumnCount());
        Report->SetNumberField(TEXT("generatedColumns"), Stage->GetGeneratedColumnCount());
        Report->SetNumberField(TEXT("columnActors"), Stage->GetColumnActorCount());
        Report->SetNumberField(TEXT("generatedAtStart"), GeneratedAtStart);
        Report->SetNumberField(TEXT("generatedAtMove"), GeneratedAtMove);
        Report->SetNumberField(TEXT("generatedBeforeReturn"), GeneratedBeforeReturn);
        Report->SetNumberField(TEXT("editedColumnGeneration"), EditedColumnGeneration);
        Report->SetNumberField(TEXT("editBefore"), EditBefore);
        Report->SetNumberField(TEXT("editAfter"), EditAfter);
        Report->SetArrayField(TEXT("editedColumn"), {MakeShared<FJsonValueNumber>(EditedColumn.X),
            MakeShared<FJsonValueNumber>(EditedColumn.Y), MakeShared<FJsonValueNumber>(EditedColumn.Z)});
        Report->SetNumberField(TEXT("elapsedSeconds"), Stage->GetElapsedSeconds());
        Report->SetStringField(TEXT("status"), bPassed ? TEXT("streaming and edits verified") : Error);
    }
    if (bWeatherSmoke)
    {
        Report->SetBoolField(TEXT("weather"), true);
        Report->SetNumberField(TEXT("meteorSpawned"), MeteorSpawnTotal);
        Report->SetNumberField(TEXT("meteorPeak"), MeteorPeak);
        Report->SetBoolField(TEXT("tornadoSpawned"), bTornadoSpawned);
        Report->SetNumberField(TEXT("lastWarningSeconds"), LastWarningSeconds);
        Report->SetBoolField(TEXT("warningObserved"), bWarningObserved);
        Report->SetBoolField(TEXT("weatherActive"), Weather.HasEvent());
    }
    Report->SetStringField(TEXT("commandStatus"), CommandStatus);

    FString Json;
    const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
    FJsonSerializer::Serialize(Report.ToSharedRef(), Writer);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputPath), true);
    const bool bSaved = FFileHelper::SaveStringToFile(Json, *OutputPath);
    UE_LOG(LogTemp, Display, TEXT("BTBWorldSmoke: %s | %s | %s"),
        bPassed && bSaved ? TEXT("PASS") : TEXT("FAIL"), *OutputPath, *Error);
    FPlatformMisc::RequestExitWithStatus(false, bPassed && bSaved ? 0 : 1);
}
