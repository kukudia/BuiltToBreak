// Exploration world hosting, player spawn and the streaming/edit smoke.
#include "Gameplay/BTBWorldGameMode.h"
#include "BTBAudioSubsystem.h"
#include "Engine/GameInstance.h"

#include "Camera/CameraActor.h"
#include "Build/BuildLibrary.h"
#include "Components/PrimitiveComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gameplay/Tests/StructureBlastSmoke.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/BTBWorldPlayerController.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Base64.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Salvage/BTBSalvageSession.h"
#include "Serialization/JsonSerializer.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/BTBStructureActor.h"
#include "Siege/UI/BTBSiegeHUD.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "UnrealClient.h"
#include "Weather/BTBMeteor.h"
#include "Weather/BTBTornado.h"
#include "World/BTBWorldColumnActor.h"
#include "World/BTBWorldStage.h"


namespace
{
const TCHAR* ExplorationMap = TEXT("/Game/BTB/Maps/L_Exploration");
const TCHAR* ExplorationScene = TEXT("/Game/BTB/Maps/L_ExplorationOutpost");

void RequestModeLevelUnload(ULevelStreamingDynamic* Level)
{
    if (IsValid(Level))
    {
        Level->SetShouldBeVisible(false);
        Level->SetShouldBeLoaded(false);
    }
}

bool TerrainCollisionAt(UWorld& World, const ABTBVehicle& Vehicle, FVector Point, double ExpectedZ)
{
    FHitResult Hit;
    const FVector Above = Point + FVector(0.0, 0.0, 2000.0);
    const FVector Below = Point - FVector(0.0, 0.0, 4000.0);
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(BTBWorldEditSmoke), false, &Vehicle);
    return World.LineTraceSingleByChannel(Hit, Above, Below, ECC_Visibility, Params) &&
        Cast<ABTBWorldColumnActor>(Hit.GetActor()) != nullptr && FMath::IsNearlyEqual(Hit.ImpactPoint.Z, ExpectedZ, 1.0);
}

FString ModeStateName(BTB::Sim::EGameModeState State)
{
    switch (State)
    {
    case BTB::Sim::EGameModeState::Building:
        return TEXT("Building");
    case BTB::Sim::EGameModeState::Choosing:
        return TEXT("Choosing");
    case BTB::Sim::EGameModeState::Loading:
        return TEXT("Loading");
    case BTB::Sim::EGameModeState::Exploring:
        return TEXT("Exploring");
    case BTB::Sim::EGameModeState::Siege:
        return TEXT("Siege");
    case BTB::Sim::EGameModeState::Returning:
        return TEXT("Returning");
    case BTB::Sim::EGameModeState::Failed:
        return TEXT("Failed");
    default:
        return TEXT("Unknown");
    }
}
}

ABTBWorldGameMode::ABTBWorldGameMode()
{
    DefaultPawnClass = nullptr;
    PlayerControllerClass = ABTBWorldPlayerController::StaticClass();
    HUDClass = ABTBSiegeHUD::StaticClass();
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ABTBWorldGameMode::OpenFromMenu(const UObject* WorldContext, const FString& DesignPath,
    BTB::Sim::EGameModeTarget Target, const FString& BasePath)
{
    // A URL-safe value keeps spaces, Unicode and URL delimiters in player filenames intact.
    FString Options = TEXT("game=/Script/BuiltToBreak.BTBWorldGameMode");
    Options += Target == BTB::Sim::EGameModeTarget::Siege ? TEXT("?BTBMode=Siege") : TEXT("?BTBMode=Exploration");
    if (!DesignPath.IsEmpty())
    {
        Options += TEXT("?BTBDesign=") + FBase64::Encode(DesignPath, EBase64Mode::UrlSafe);
    }
    if (!BasePath.IsEmpty())
    {
        Options += TEXT("?BTBBase=") + FBase64::Encode(BasePath, EBase64Mode::UrlSafe);
    }
    UGameplayStatics::OpenLevel(WorldContext, FName(ExplorationMap), true, Options);
}

void ABTBWorldGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    WeatherView.Clear();
    Weather.Clear();
    Super::EndPlay(EndPlayReason);
}

void ABTBWorldGameMode::StartPlay()
{
    Super::StartPlay();
    const bool bWorldSmoke = FParse::Param(FCommandLine::Get(), TEXT("BTBWorldSmoke"));
    bWeatherSmoke = FParse::Param(FCommandLine::Get(), TEXT("BTBWeatherSmoke"));
    bModeSmoke = FParse::Param(FCommandLine::Get(), TEXT("BTBModeSmoke"));
    bM9Smoke = FParse::Param(FCommandLine::Get(), TEXT("BTBM9Smoke"));
    bSmoke = bWorldSmoke || bWeatherSmoke || bModeSmoke || bM9Smoke ||
        FParse::Param(FCommandLine::Get(), TEXT("BTBStructureBlastSmoke"));

    if (bSmoke)
    {
        OutputPath = FPaths::ProjectSavedDir() /
            (bModeSmoke ? TEXT("BTBMode/mode-smoke.json")
                        : bWeatherSmoke ? TEXT("BTBWeather/weather-smoke.json")
                        : bM9Smoke ? TEXT("BTBM9/m9-world.json")
                                   : TEXT("BTBWorld/world-smoke.json"));
        FString Override;
        const TCHAR* ReportParam = bModeSmoke ? TEXT("ModeReport=")
            : bWeatherSmoke ? TEXT("WeatherReport=")
            : bM9Smoke ? TEXT("M9Report=") : TEXT("WorldReport=");
        if (FParse::Value(FCommandLine::Get(), ReportParam, Override) && !Override.IsEmpty())
        {
            OutputPath = FPaths::ConvertRelativePathToFull(Override);
        }
        FParse::Value(FCommandLine::Get(), TEXT("WorldScreenshot="), ScreenshotPath);
        FParse::Value(FCommandLine::Get(), TEXT("WorldOpeningScreenshot="), OpeningScreenshotPath);
        SmokeStartedAt = GetWorld()->GetTimeSeconds();
        StepStartedAt = SmokeStartedAt;
    }

    const FString EncodedDesign = UGameplayStatics::ParseOption(OptionsString, TEXT("BTBDesign"));
    if (!EncodedDesign.IsEmpty() && !FBase64::Decode(EncodedDesign, DesignPath, EBase64Mode::UrlSafe))
    {
        CommandStatus = TEXT("The selected design could not be read. Return to the main menu and choose it again.");
        return;
    }
    const FString EncodedBase = UGameplayStatics::ParseOption(OptionsString, TEXT("BTBBase"));
    if (!EncodedBase.IsEmpty() && !FBase64::Decode(EncodedBase, SiegeBasePath, EBase64Mode::UrlSafe))
    {
        CommandStatus = TEXT("The selected siege base could not be read. Return to the main menu and choose it again.");
        return;
    }
    const auto Target = !bSmoke && UGameplayStatics::ParseOption(OptionsString, TEXT("BTBMode")) == TEXT("Siege")
        ? BTB::Sim::EGameModeTarget::Siege : BTB::Sim::EGameModeTarget::Exploration;
    StartSelectedMode(Target);
}

void ABTBWorldGameMode::StartSelectedMode(BTB::Sim::EGameModeTarget Target)
{
    FString Reason;
    BTB::Sim::FModeSelectRequest Request;
    Request.Target = Target;
    Request.bCanStartPlay = true;
    if ((!ModeFlow.ShowSelection(false, Reason) && ModeFlow.GetState() != BTB::Sim::EGameModeState::Failed) ||
        !ModeFlow.Select(Request, Reason))
    {
        CommandStatus = Reason;
        return;
    }
    CommandStatus.Reset();
    if (Target == BTB::Sim::EGameModeTarget::Siege)
    {
        StartSiegeLoad();
        return;
    }
    bool bSuccess = false;
    ExplorationStreamingLevel = ULevelStreamingDynamic::LoadLevelInstance(this, ExplorationScene,
        FVector::ZeroVector, FRotator::ZeroRotator, bSuccess,
        FString::Printf(TEXT("BTBExplorationMode_%d"), ++ModeSerial));
    if (!bSuccess || !ExplorationStreamingLevel)
    {
        FailExplorationLoad(TEXT("The exploration outpost level could not be opened."));
        return;
    }
    ModeLoadStartedAt = GetWorld()->GetTimeSeconds();
}

void ABTBWorldGameMode::FinishExplorationLoad()
{
    ULevel* VisibleLevel = ExplorationStreamingLevel->GetLoadedLevel();
    for (AActor* Actor : VisibleLevel->Actors)
    {
        if (ABTBWorldStage* WorldStage = Cast<ABTBWorldStage>(Actor); IsValid(WorldStage))
        {
            Stage = WorldStage;
            break;
        }
    }
    FString Reason;
    if (!Stage || !CreateExplorationWorld(Reason))
    {
        FailExplorationLoad(Reason.IsEmpty() ? TEXT("Exploration outpost is missing its world stage.") : Reason);
        return;
    }
    ModeFlow.NotifyLoadSucceeded();

    if (bSmoke)
    {
        StepStartedAt = GetWorld()->GetTimeSeconds();
        UE_LOG(LogTemp, Display, TEXT("BTBWorldSmoke: ready (columns=%d, generated=%d)"),
            Stage->GetLoadedColumnCount(), Stage->GetGeneratedColumnCount());
    }
    else
    {
        Weather.StartExploration(GetWorld()->GetTimeSeconds(), Stage->GetSeed());
    }
}

void ABTBWorldGameMode::FailExplorationLoad(const FString& Reason)
{
    ReleaseExplorationWorld();
    RequestModeLevelUnload(ExplorationStreamingLevel);
    if (IsValid(ExplorationStreamingLevel))
    {
        ExplorationStreamingLevel->SetIsRequestingUnloadAndRemoval(true);
    }
    ExplorationStreamingLevel = nullptr;
    ModeFlow.NotifyLoadFailed(Reason);
    ModeFlow.NotifyReturnFinished();
    CommandStatus = Reason;
    if (bSmoke)
    {
        FinishSmoke(false, Reason);
    }
}

bool ABTBWorldGameMode::CreateExplorationWorld(FString& OutError)
{
    if (!Stage->InitializeWorld(OutError))
    {
        OutError = OutError.IsEmpty() ? TEXT("The exploration world did not initialize.") : OutError;
        return false;
    }

    SpawnPlayer();
    if (!IsValid(PlayerVehicle))
    {
        OutError = TEXT("The exploration vehicle did not spawn.");
        return false;
    }
    Guard = MakeUnique<BTB::World::FPlayerStreamingGuard>(Stage->GetSettings());

    if (auto* Controller = Cast<ABTBWorldPlayerController>(GetWorld()->GetFirstPlayerController()))
    {
        Controller->ResetExplorationPointer();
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
    return true;
}

void ABTBWorldGameMode::ReleaseExplorationWorld()
{
    WeatherView.Clear();
    MeteorSpawnBaseline = WeatherView.GetTotalMeteors();
    MeteorPeak = 0;
    bWarningObserved = false;
    bTornadoSpawned = false;
    Weather.Clear();

    if (IsValid(PlayerVehicle))
    {
        PlayerVehicle->Destroy();
    }
    PlayerVehicle = nullptr;
    if (IsValid(Stage))
    {
        Stage->Destroy();
    }
    Stage = nullptr;
    Guard.Reset();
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
    const bool bHadTornado = IsValid(WeatherView.GetTornado());
    WeatherView.Apply(*this, Weather, Frame);
    bWarningObserved |= Frame.WarningSeconds > 0;
    if (!bHadTornado && IsValid(WeatherView.GetTornado()))
    {
        bTornadoSpawned = true;
        if (!ScreenshotPath.IsEmpty())
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(ScreenshotPath), true, false);
            ScreenshotPath.Reset();
        }
    }
    MeteorPeak = FMath::Max(MeteorPeak, GetMeteorCount());
}

int32 ABTBWorldGameMode::GetMeteorCount() const
{
    return WeatherView.GetMeteorCount();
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
    // Keep the long-lived test meteors clear of terrain until the event ends.
    const FVector MeteorFocus = Focus + FVector(0.0, 0.0, 100000.0);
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
        Settings.MeteorLifetimeSeconds = 10.0f;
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
        ProcessWeatherFrame(Weather.Tick(Now, MeteorFocus));
        if (Now < Weather.GetStartsAt() && GetWeatherBanner() != TEXT("METEOR SHOWER  /  IN 01s"))
        {
            FinishSmoke(false, TEXT("The exploration HUD missed the meteor countdown."));
            return;
        }
        if (Now >= Weather.GetStartsAt() + 0.2)
        {
            if (GetWeatherBanner() != TEXT("METEOR SHOWER  /  ACTIVE"))
            {
                FinishSmoke(false, TEXT("The exploration HUD missed the active meteor event."));
                return;
            }
            if (GetMeteorCount() <= 0)
            {
                FinishSmoke(false, TEXT("The meteor shower spawned no meteors."));
                return;
            }
            FHitResult Surface;
            const FVector ProbeOrigin = Focus + FVector(1600.0, 0.0, 0.0);
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBMeteorImpactSmoke), false, PlayerVehicle);
            if (!GetWorld()->LineTraceSingleByChannel(Surface, ProbeOrigin + FVector(0.0, 0.0, 1000.0),
                    ProbeOrigin - FVector(0.0, 0.0, 15000.0), ECC_Visibility, Query) ||
                !Cast<ABTBWorldColumnActor>(Surface.GetActor()))
            {
                FinishSmoke(false, TEXT("No streamed terrain surface for a controlled meteor impact."));
                return;
            }
            BTB::Weather::FWeatherFrame ImpactFrame;
            WeatherImpactSurface = Surface.ImpactPoint;
            ImpactFrame.WarningSeconds = 0;
            BTB::Weather::FMeteorSpawn& Spawn = ImpactFrame.Meteors.AddDefaulted_GetRef();
            Spawn.LaunchCm = Surface.ImpactPoint + FVector(0.0, 0.0, 1400.0);
            Spawn.VelocityCmPerSec = FVector(0.0, 0.0, -4500.0);
            Spawn.MassKg = 25.0f;
            ProcessWeatherFrame(ImpactFrame);
            WeatherImpactProbe = WeatherView.GetLastMeteor();
            const auto* Body = WeatherImpactProbe.IsValid()
                ? Cast<UPrimitiveComponent>(WeatherImpactProbe->GetRootComponent()) : nullptr;
            if (!Body || Body->IsGravityEnabled())
            {
                FinishSmoke(false, TEXT("The meteor probe must launch with no gravity."));
                return;
            }
            WeatherStep = 2;
            StepStartedAt = Now;
        }
        break;
    }
    case 2:
    {
        const int32 LiveMeteorsBeforeTick = GetMeteorCount();
        const TWeakObjectPtr<ABTBMeteor> MeteorBeforeTick = WeatherView.GetLastMeteor();
        ProcessWeatherFrame(Weather.Tick(Now, MeteorFocus));
        if (WeatherImpactObservedAt == 0.0 && WeatherImpactProbe.IsValid() && WeatherImpactProbe->HasImpacted())
        {
            const auto* Body = CastChecked<UPrimitiveComponent>(WeatherImpactProbe->GetRootComponent());
            if (!Body->IsSimulatingPhysics() || WeatherImpactProbe->GetLifeSpan() < 4.7f)
            {
                FinishSmoke(false, TEXT("A first impact must leave a physical body for five seconds."));
                return;
            }
            WeatherImpactObservedAt = Now;
        }
        if (!Weather.HasEvent())
        {
            if (!GetWeatherBanner().IsEmpty())
            {
                FinishSmoke(false, TEXT("The exploration HUD retained the finished meteor banner."));
                return;
            }
            if (LiveMeteorsBeforeTick < 2 || GetMeteorCount() != 1 || MeteorBeforeTick.IsValid() ||
                !WeatherImpactProbe.IsValid() || WeatherImpactObservedAt == 0.0)
            {
                FinishSmoke(false, TEXT("Event end must retire in-flight meteors and keep the impact remnant."));
                return;
            }
            // The remnant can block a trace, so exclude it when checking the rebuilt terrain.
            FHitResult Crater;
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBMeteorCraterSmoke), false, WeatherImpactProbe.Get());
            GetWorld()->LineTraceSingleByChannel(Crater, WeatherImpactSurface + FVector(0.0, 0.0, 50.0),
                WeatherImpactSurface - FVector(0.0, 0.0, 600.0), ECC_Visibility, Query);
            if (Crater.bBlockingHit && FMath::Abs(Crater.ImpactPoint.Z - WeatherImpactSurface.Z) < 50.0)
            {
                FinishSmoke(false, TEXT("The meteor impact did not remove the original terrain surface."));
                return;
            }
            UE_LOG(LogTemp, Display, TEXT("BTBWeatherImpact: removed the streamed terrain surface at the impact."));
            UE_LOG(LogTemp, Display, TEXT("BTBWeatherCleanup: retired %d live meteors on the ending tick."),
                LiveMeteorsBeforeTick - 1);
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
            if (GetWeatherBanner() != TEXT("TORNADO  /  IN 01s"))
            {
                FinishSmoke(false, TEXT("The exploration HUD missed the tornado countdown."));
            }
            break;
        }
        if (GetWeatherBanner() != TEXT("TORNADO  /  ACTIVE"))
        {
            FinishSmoke(false, TEXT("The exploration HUD missed the active tornado event."));
            return;
        }
        if (!IsValid(WeatherView.GetTornado()))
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
        const TWeakObjectPtr<ABTBTornado> TornadoBeforeTick = WeatherView.GetTornado();
        const bool bHadTornado = TornadoBeforeTick.IsValid();
        ProcessWeatherFrame(Weather.Tick(Now, Focus));
        if (!Weather.HasEvent() && bHadTornado && !TornadoBeforeTick.IsValid() && !IsValid(WeatherView.GetTornado()))
        {
            const bool bBannerCleared = GetWeatherBanner().IsEmpty();
            if (!bBannerCleared)
            {
                FinishSmoke(false, TEXT("The exploration HUD retained the finished tornado banner."));
                return;
            }
            WeatherStep = 5;
        }
        else if (Now - StepStartedAt > 8.0)
        {
            FinishSmoke(false, TEXT("The tornado did not finish and clean up."));
        }
        break;
    }
    case 5:
        if (!WeatherImpactProbe.IsValid() || Now - WeatherImpactObservedAt > 5.5)
        {
            const bool bExpiredOnTime = !WeatherImpactProbe.IsValid() &&
                Now - WeatherImpactObservedAt >= 4.7 && Now - WeatherImpactObservedAt <= 5.5;
            UE_LOG(LogTemp, Display, TEXT("BTBWeatherImpact: simulated remnant expired %.2fs after impact."),
                Now - WeatherImpactObservedAt);
            FinishSmoke(bExpiredOnTime, bExpiredOnTime ? FString()
                : TEXT("The meteor remnant did not expire five seconds after impact."));
        }
        break;
    default:
        break;
    }
}

bool ABTBWorldGameMode::EnterSiege(FString& OutError)
{
    if (bExplorationLost)
    {
        OutError = TEXT("Respawn or return to the workshop first.");
        return false;
    }
    if (ModeFlow.GetState() != BTB::Sim::EGameModeState::Exploring)
    {
        OutError = TEXT("Siege can only start from exploration.");
        return false;
    }
    if (!SettleExplorationCargo(OutError) || !PrepareSiegeDesign(OutError))
    {
        return false;
    }
    if (ModeFlow.RequestReturn() != BTB::Sim::EModeReturnRequest::EndExploration)
    {
        OutError = TEXT("Exploration did not hand off to the return path.");
        return false;
    }
    ModeFlow.NotifyExplorationEnded();

    PreviousWorldStage = Stage.Get();
    PreviousPlayerVehicle = PlayerVehicle.Get();
    ReleaseExplorationWorld();
    RequestModeLevelUnload(ExplorationStreamingLevel);
    OutError.Reset();
    return true;
}

bool ABTBWorldGameMode::PrepareSiegeDesign(FString& OutError)
{
    if (bSmoke || !SiegeDesignPath.IsEmpty())
    {
        return true;
    }
    return PrepareWritableDesign(ExplorationReturnPath.IsEmpty() ? DesignPath : ExplorationReturnPath,
        TEXT("Siege"), SiegeDesignPath, OutError);
}

bool ABTBWorldGameMode::PrepareWritableDesign(const FString& SourcePath, const FString& CopyLabel,
    FString& OutPath, FString& OutError) const
{
    const FString Source = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), SourcePath);
    const BTB::Build::FBuildLibrary Library;
    const auto Kind = BTB::Build::EBuildTargetKind::PlayerDesign;
    if (FPaths::IsUnderDirectory(Source, Library.GetDirectory(Kind)))
    {
        OutPath = Source;
        return true;
    }
    const FString Directory = Library.GetDirectory(Kind);
    if (!IFileManager::Get().DirectoryExists(*Directory) &&
        !IFileManager::Get().MakeDirectory(*Directory, true))
    {
        OutError = TEXT("Could not create the workshop design directory.");
        return false;
    }
    // A bundled example is read-only. Give this run a stable named copy in the workshop library: one
    // writable design per source and mission, not a fresh GUID copy for every sortie.
    FString Name = FPaths::GetCleanFilename(Source);
    Name.RemoveFromEnd(TEXT(".design.json"));
    const FString Copy = Library.GetPath(Kind, Name + TEXT(" ") + CopyLabel);
    if (IFileManager::Get().Copy(*Copy, *Source, true, true) != COPY_OK)
    {
        OutError = TEXT("Could not copy the selected design into the workshop library.");
        return false;
    }
    OutPath = Copy;
    return true;
}

bool ABTBWorldGameMode::SettleExplorationCargo(FString& OutError)
{
    OutError.Reset();
    if (bSmoke || !IsValid(Stage) || !IsValid(PlayerVehicle) || Stage->GetSalvage().GetHoldCount() == 0)
    {
        return true;
    }
    if (ExplorationReturnPath.IsEmpty() &&
        !PrepareWritableDesign(DesignPath, TEXT("Exploration"), ExplorationReturnPath, OutError))
    {
        return false;
    }

    const auto& Salvage = Stage->GetSalvage();
    FString Detail;
    if (!BTB::Salvage::SaveReturnCargo(ExplorationReturnPath, PlayerVehicle->GetCatalog(),
        Salvage.IsOwnerOperational(), Salvage.CaptureReturnRecords(), OutError, Detail))
    {
        if (!Detail.IsEmpty())
        {
            UE_LOG(LogTemp, Warning, TEXT("Exploration cargo return: %s"), *Detail);
        }
        return false;
    }
    // Mode travel must reload the same writable design used by the cargo settlement.
    DesignPath = ExplorationReturnPath;
    return true;
}

bool ABTBWorldGameMode::SettleSiegeCargo()
{
    ABTBSiegeStage* ActiveSiege = SiegeStage.Get();
    if (!ActiveSiege || !ActiveSiege->IsSalvageEnabled() || ActiveSiege->GetSalvageHoldCount() == 0 ||
        ActiveSiege->SaveReturnCargoNow(ActiveSiege->GetMatch().GetPhase() != BTB::Siege::EPhase::Defeat))
    {
        return true;
    }
    CommandStatus = ActiveSiege->GetReturnCargoFailure();
    return false;
}

bool ABTBWorldGameMode::ReturnToMenu()
{
    FString Error;
    if (!SettleExplorationCargo(Error))
    {
        CommandStatus = Error;
        return false;
    }
    if (!SettleSiegeCargo())
    {
        return false;
    }
    UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/BTB/Maps/L_FinchPreview")), true);
    return true;
}

bool ABTBWorldGameMode::ReturnToWorkshop()
{
    if (!IsValid(Stage) || !IsValid(PlayerVehicle))
    {
        return false;
    }
    FString Error;
    if (!SettleExplorationCargo(Error))
    {
        CommandStatus = Error;
        return false;
    }
    FString WorkshopPath;
    if (!PrepareWritableDesign(DesignPath, TEXT("Exploration"), WorkshopPath, Error))
    {
        CommandStatus = Error;
        return false;
    }
    FString Name = FPaths::GetCleanFilename(WorkshopPath);
    Name.RemoveFromEnd(TEXT(".design.json"));
    UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/BTB/Maps/L_BuildWorkshop")), true,
        TEXT("game=/Script/BuiltToBreak.BTBBuildGameMode?BTBWorkshopDesign=") + FBase64::Encode(Name, EBase64Mode::UrlSafe));
    return true;
}

bool ABTBWorldGameMode::RestartFromPause()
{
    if (ABTBSiegeStage* Siege = SiegeStage.Get(); Siege && Siege->IsStageReady())
    {
        RestartSiege();
        return true;
    }
    if (bExplorationLost)
    {
        return RestartExploration();
    }
    FString Error;
    if (!SettleExplorationCargo(Error))
    {
        CommandStatus = Error;
        return false;
    }
    OpenFromMenu(this, DesignPath, BTB::Sim::EGameModeTarget::Exploration, SiegeBasePath);
    return true;
}

bool ABTBWorldGameMode::RestartExploration()
{
    if (!bExplorationLost)
    {
        return false;
    }
    FString Error;
    if (!SettleExplorationCargo(Error))
    {
        CommandStatus = Error;
        return false;
    }
    OpenFromMenu(this, DesignPath, BTB::Sim::EGameModeTarget::Exploration, SiegeBasePath);
    return true;
}

void ABTBWorldGameMode::RestartSiege()
{
    if (SettleSiegeCargo())
    {
        OpenFromMenu(this, SiegeDesignPath, BTB::Sim::EGameModeTarget::Siege, SiegeBasePath);
    }
}

void ABTBWorldGameMode::StartSiegeLoad()
{
    FString Error;
    if (!PrepareSiegeDesign(Error))
    {
        FailSiegeLoad(Error);
        return;
    }
    bool bSuccess = false;
    SiegeStreamingLevel = ULevelStreamingDynamic::LoadLevelInstance(this,
        TEXT("/Game/BTB/Maps/L_MeridianSiege"), FVector::ZeroVector, FRotator::ZeroRotator, bSuccess,
        FString::Printf(TEXT("BTBSiegeMode_%d"), ++ModeSerial));
    if (!bSuccess || !SiegeStreamingLevel)
    {
        FailSiegeLoad(TEXT("The siege level instance could not be created."));
        return;
    }

    SiegeStreamingLevel->OnLevelLoaded.AddDynamic(this, &ABTBWorldGameMode::HandleSiegeLevelLoaded);
    ModeLoadStartedAt = GetWorld()->GetTimeSeconds();
    if (SiegeStreamingLevel->IsLevelLoaded())
    {
        HandleSiegeLevelLoaded();
    }
}

void ABTBWorldGameMode::FailSiegeLoad(const FString& Error)
{
    CommandStatus = Error;
    if (IsValid(SiegeStreamingLevel))
    {
        SiegeStreamingLevel->SetShouldBeVisible(false);
        SiegeStreamingLevel->SetShouldBeLoaded(false);
        SiegeStreamingLevel->SetIsRequestingUnloadAndRemoval(true);
        SiegeStreamingLevel = nullptr;
    }
    ModeFlow.NotifyLoadFailed(Error);
    ModeFlow.NotifyReturnFinished();
}

void ABTBWorldGameMode::HandleSiegeLevelLoaded()
{
    if (ModeFlow.GetState() != BTB::Sim::EGameModeState::Loading)
    {
        return;
    }

    ABTBSiegeStage* Found = nullptr;
    for (TActorIterator<ABTBSiegeStage> It(GetWorld()); It; ++It)
    {
        Found = *It;
        break;
    }
    FString Error;
    if (!Found)
    {
        UE_LOG(LogTemp, Verbose, TEXT("BTBWorldSmoke: streamed siege level has no stage yet"));
        return;
    }
    if (!bSmoke)
    {
        Found->DefenderDesignFile.FilePath = SiegeDesignPath;
        Found->BaseDesignFile.FilePath = SiegeBasePath.IsEmpty()
            ? FPaths::ProjectContentDir() / TEXT("Demo/Bases/Harbor.json") : SiegeBasePath;
        FString DesignName = FPaths::GetCleanFilename(DesignPath);
        DesignName.RemoveFromEnd(TEXT(".design.json"));
        Found->SetDefenderDisplayName(MoveTemp(DesignName));
        Found->SetSalvageEnabled(true);
        Found->SetReturnDesignPath(SiegeDesignPath);
    }
    if (!Found->InitializeStage(Error))
    {
        FailSiegeLoad(Error.IsEmpty() ? TEXT("The Meridian siege stage could not initialize.") : Error);
        return;
    }

    SiegeStage = Found;
    ModeFlow.NotifyLoadSucceeded();
    if (!ScreenshotPath.IsEmpty())
    {
        FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(ScreenshotPath), true, false);
        ScreenshotPath.Reset();
    }
    if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
    {
        if (auto* WorldPC = Cast<ABTBWorldPlayerController>(Controller))
        {
            WorldPC->ResetSiegePointer();
        }
        bool bCameraBound = false;
        for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
        {
            if (It->ActorHasTag(TEXT("SiegeOverview")))
            {
                Controller->SetViewTarget(*It);
                bCameraBound = true;
                break;
            }
        }
        if (!bCameraBound)
        {
            Controller->SetViewTarget(Found);
        }
    }
    UE_LOG(LogTemp, Display, TEXT("BTBWorldSmoke: siege level loaded"));
}

bool ABTBWorldGameMode::ExitSiege(FString& OutError)
{
    if (ModeFlow.GetState() != BTB::Sim::EGameModeState::Siege)
    {
        OutError = TEXT("Siege can only end while it is active.");
        return false;
    }
    if (!SettleSiegeCargo())
    {
        OutError = CommandStatus;
        return false;
    }
    if (ModeFlow.RequestReturn() != BTB::Sim::EModeReturnRequest::Returning)
    {
        OutError = TEXT("Siege did not start the return path.");
        return false;
    }

    if (IsValid(SiegeStreamingLevel))
    {
        SiegeStreamingLevel->SetShouldBeVisible(false);
        SiegeStreamingLevel->SetShouldBeLoaded(false);
    }
    else
    {
        HandleSiegeLevelUnloaded();
    }
    OutError.Reset();
    return true;
}

void ABTBWorldGameMode::HandleSiegeLevelUnloaded()
{
    if (ModeFlow.GetState() != BTB::Sim::EGameModeState::Returning)
    {
        return;
    }

    SiegeStage = nullptr;
    if (IsValid(SiegeStreamingLevel))
    {
        SiegeStreamingLevel->SetIsRequestingUnloadAndRemoval(true);
    }
    SiegeStreamingLevel = nullptr;
    ModeFlow.NotifyReturnFinished();

    StartSelectedMode(BTB::Sim::EGameModeTarget::Exploration);
}

void ABTBWorldGameMode::RunModeSmoke()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - SmokeStartedAt > 90.0)
    {
        FinishSmoke(false, FString::Printf(TEXT("Mode smoke timed out in step %d."), ModeStep));
        return;
    }

    FString Error;
    switch (ModeStep)
    {
    case 0:
    {
        if (ModeFlow.GetState() != BTB::Sim::EGameModeState::Exploring || !IsValid(Stage) ||
            !IsValid(PlayerVehicle))
        {
            FinishSmoke(false, TEXT("The mode smoke did not start in exploration."));
            return;
        }
        PreviousWorldStage = Stage.Get();
        PreviousPlayerVehicle = PlayerVehicle.Get();
        Weather.GetMutableSettings().WarningSeconds = 0.0f;
        if (!Weather.BeginEvent(BTB::Weather::EWeatherEvent::Tornado, Now))
        {
            FinishSmoke(false, TEXT("Could not start the weather fixture before switching modes."));
            return;
        }
        ProcessWeatherFrame(Weather.Tick(Now, PlayerVehicle->GetActorLocation()));
        const TWeakObjectPtr<ABTBTornado> ActiveTornado = WeatherView.GetTornado();
        if (!ActiveTornado.IsValid())
        {
            FinishSmoke(false, TEXT("The transition fixture has no live tornado."));
            return;
        }
        if (!EnterSiege(Error))
        {
            FinishSmoke(false, FString::Printf(TEXT("EnterSiege failed: %s"), *Error));
            return;
        }
        if (ActiveTornado.IsValid() || IsValid(WeatherView.GetTornado()) || Weather.HasEvent())
        {
            FinishSmoke(false, TEXT("The tornado or schedule survived the exploration-to-siege handoff."));
            return;
        }
        // The forced zero-warning setting belongs to the outgoing fixture only.
        Weather.GetMutableSettings().WarningSeconds = BTB::Weather::FWeatherSettings{}.WarningSeconds;
        UE_LOG(LogTemp, Display, TEXT("BTBWeatherCleanup: retired an active tornado on the siege handoff."));
        ModeStep = 1;
        StepStartedAt = Now;
        break;
    }
    case 1:
    {
        if (ModeFlow.GetState() == BTB::Sim::EGameModeState::Siege)
        {
            if (IsValid(Stage) || !IsValid(SiegeStage.Get()) || !IsValid(SiegeStreamingLevel) ||
                !SiegeStreamingLevel->IsLevelLoaded())
            {
                FinishSmoke(false, TEXT("The Siege state is missing its stage or still owns the world stage."));
                return;
            }
            if (ModeFlow.GetLoadedModeSceneCount() != 1)
            {
                FinishSmoke(false, TEXT("Siege did not own exactly one mode scene."));
                return;
            }
            ModeStep = 2;
            StepStartedAt = Now;
        }
        else if (ModeFlow.GetState() == BTB::Sim::EGameModeState::Failed || Now - StepStartedAt > 45.0)
        {
            FinishSmoke(false, FString::Printf(TEXT("Siege did not load; state %s."),
                *ModeStateName(ModeFlow.GetState())));
        }
        break;
    }
    case 2:
    {
        if (!ExitSiege(Error))
        {
            FinishSmoke(false, FString::Printf(TEXT("ExitSiege failed: %s"), *Error));
            return;
        }
        ModeStep = 3;
        StepStartedAt = Now;
        break;
    }
    case 3:
    {
        if (ModeFlow.GetState() == BTB::Sim::EGameModeState::Exploring)
        {
            if (!IsValid(Stage) || !IsValid(PlayerVehicle) || IsValid(SiegeStage.Get()) ||
                IsValid(SiegeStreamingLevel))
            {
                FinishSmoke(false, TEXT("Returning left the siege level or missed the exploration actors."));
                return;
            }
            if (PreviousWorldStage.IsValid() || PreviousPlayerVehicle.IsValid())
            {
                FinishSmoke(false, TEXT("The previous exploration actors were not released."));
                return;
            }
            if (ModeFlow.GetLoadedModeSceneCount() != 1)
            {
                FinishSmoke(false, TEXT("Exploration did not own exactly one mode scene after return."));
                return;
            }
            FinishSmoke(true, FString());
        }
        else if (Now - StepStartedAt > 45.0)
        {
            FinishSmoke(false, FString::Printf(TEXT("Exploration did not return; state %s."),
                *ModeStateName(ModeFlow.GetState())));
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
    PlayerVehicle->DesignFile.FilePath = DesignPath;
    PlayerVehicle->bIsPlayerVehicle = true;
    FString Error;
    if (!PlayerVehicle->InitializeVehicle(Error))
    {
        UE_LOG(LogTemp, Error, TEXT("BTB world could not assemble the player: %s"), *Error);
        PlayerVehicle->Destroy();
        PlayerVehicle = nullptr;
        return;
    }
    PlayerVehicle->SetHoverRequested(true);
    Stage->GetSalvage().BindCarrier(*PlayerVehicle, 10000.0f);
}

void ABTBWorldGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    // Once streaming has detached the old actors, it is safe to rebuild the exploration world.
    if (ModeFlow.GetState() == BTB::Sim::EGameModeState::Returning)
    {
        if (IsValid(ExplorationStreamingLevel))
        {
            if (!ExplorationStreamingLevel->IsLevelLoaded())
            {
                ExplorationStreamingLevel->SetIsRequestingUnloadAndRemoval(true);
                ExplorationStreamingLevel = nullptr;
                ModeFlow.NotifyReturnFinished();
                StartSelectedMode(BTB::Sim::EGameModeTarget::Siege);
            }
        }
        else if (!IsValid(SiegeStreamingLevel) || !SiegeStreamingLevel->IsLevelLoaded())
        {
            HandleSiegeLevelUnloaded();
        }
    }
    if (ModeFlow.GetState() == BTB::Sim::EGameModeState::Loading && IsValid(ExplorationStreamingLevel))
    {
        if (ExplorationStreamingLevel->IsLevelVisible())
        {
            FinishExplorationLoad();
        }
        else if (GetWorld()->GetTimeSeconds() - ModeLoadStartedAt > 30.0)
        {
            FailExplorationLoad(TEXT("Timed out loading the exploration outpost."));
        }
    }
    if (ModeFlow.GetState() == BTB::Sim::EGameModeState::Loading && IsValid(SiegeStreamingLevel) &&
        GetWorld()->GetTimeSeconds() - ModeLoadStartedAt > 30.0)
    {
        FailSiegeLoad(TEXT("Timed out loading Meridian. Return to the main menu to try again."));
    }
    if (ModeFlow.GetState() == BTB::Sim::EGameModeState::Loading && IsValid(SiegeStreamingLevel) &&
        SiegeStreamingLevel->IsLevelLoaded() && !IsValid(SiegeStage.Get()))
    {
        // Level instances report loaded before their actors finish registering; retry until the stage is there.
        HandleSiegeLevelLoaded();
    }
    if (!bSmoke && !bExplorationLost && IsValid(PlayerVehicle) && PlayerVehicle->IsCockpitDestroyed())
    {
        bExplorationLost = true;
        if (auto* Audio = GetGameInstance()->GetSubsystem<UBTBAudioSubsystem>())
        {
            Audio->SetScene(BTB::Audio::EScene::Defeat);
        }
        CommandStatus.Reset();
        PlayerVehicle->ReleaseDestroyedHull();
        PlayerVehicle->SetActorHiddenInGame(true);
        PlayerVehicle->SetActorEnableCollision(false);
        PlayerVehicle->SetActorTickEnabled(false);
        if (auto* Hull = PlayerVehicle->GetHull())
        {
            Hull->SetSimulatePhysics(false);
        }
        Weather.Clear();
        WeatherView.Clear();
        if (auto* Controller = GetWorld()->GetFirstPlayerController())
        {
            Controller->bShowMouseCursor = true;
            Controller->bEnableClickEvents = true;
            Controller->SetInputMode(FInputModeGameAndUI());
        }
    }
    if (Stage && IsValid(PlayerVehicle) && !bExplorationLost)
    {
        UBTBHullBody* Hull = PlayerVehicle->GetHull();
        const FVector Position = PlayerVehicle->GetActorLocation();
        const FVector Velocity = Hull ? Hull->GetPhysicsLinearVelocity() : FVector::ZeroVector;
        if (auto* Audio = GetGameInstance()->GetSubsystem<UBTBAudioSubsystem>())
        {
            Audio->SetScene(BTB::Audio::EScene::Exploration, Velocity.Size());
        }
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
    if (bSmoke && !bFinished && (Stage || (bModeSmoke && ModeStep > 0)))
    {
        if (bModeSmoke)
        {
            RunModeSmoke();
        }
        else if (bWeatherSmoke)
        {
            RunWeatherSmoke();
        }
        else if (bM9Smoke)
        {
            RunM9Smoke();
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
    if (bExplorationLost || !IsValid(PlayerVehicle) || !Stage)
    {
        return false;
    }
    const FVector Aim = PlayerVehicle->GetActorLocation() + PlayerVehicle->GetActorForwardVector() * 1400.0f;
    const bool bEdited = Stage->EditTerrainAt(Aim, 1, bBuild ? 1 : -1) > 0;
    using BTB::Audio::EBTBSfx;
    if (!bEdited)
    {
        UBTBAudioSubsystem::Notify(this, EBTBSfx::BuildError);
    }
    else if (auto* Audio = GetGameInstance()->GetSubsystem<UBTBAudioSubsystem>())
    {
        Audio->PlaySfx(bBuild ? EBTBSfx::Fill : EBTBSfx::Dig, Aim);
    }
    return bEdited;
}

void ABTBWorldGameMode::RunM9Smoke()
{
    if (!IsValid(Stage) || !IsValid(PlayerVehicle))
    {
        FinishSmoke(false, TEXT("The M9 exploration world or vehicle disappeared."));
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - SmokeStartedAt > 30.0)
    {
        FinishSmoke(false, FString::Printf(TEXT("M9 smoke timed out in step %d."), M9Step));
        return;
    }

    if (M9Step == 0)
    {
        if (Stage->GetFarPatrolCount() < 4)
        {
            FinishSmoke(false, FString::Printf(TEXT("M9 far patrol has %d ships."), Stage->GetFarPatrolCount()));
            return;
        }
        if (!Stage->IsFarPatrolAbstracted())
        {
            FinishSmoke(false, TEXT("The far patrol did not start on the statistical path."));
            return;
        }
        M9StartPosition = Stage->GetFarPatrolLocation(0);
        bM9AbstractedSeen = true;
        M9Step = 1;
        StepStartedAt = Now;
        return;
    }

    if (M9Step == 1 && Now - StepStartedAt >= 2.0)
    {
        if (!Stage->IsFarPatrolAbstracted())
        {
            FinishSmoke(false, TEXT("The far patrol left the statistical path while still far."));
            return;
        }
        // The patrol moves at 400 cm/s; two seconds must advance it by roughly 800 cm.
        M9TravelCm = FVector::Dist(Stage->GetFarPatrolLocation(0), M9StartPosition);
        if (Stage->GetFarPatrolSteps() <= 0)
        {
            FinishSmoke(false, TEXT("The statistical path never advanced."));
            return;
        }
        const FVector First = Stage->GetFarPatrolLocation(0);
        TeleportPlayer(First + FVector(12000.0f, 0.0f, 2500.0f));
        M9Step = 2;
        StepStartedAt = Now;
        return;
    }

    if (M9Step == 2 && Now - StepStartedAt >= 1.5)
    {
        if (Stage->IsFarPatrolAbstracted())
        {
            FinishSmoke(false, TEXT("The far patrol did not resume when the player approached."));
            return;
        }
        bM9Resumed = true;
        FinishSmoke(true, FString());
        return;
    }
}

void ABTBWorldGameMode::RunSmoke()
{
    if (!IsValid(Stage) || !IsValid(PlayerVehicle))
    {
        FinishSmoke(false, TEXT("The exploration world or vehicle disappeared."));
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    if (FParse::Param(FCommandLine::Get(), TEXT("BTBStructureBlastSmoke")))
    {
        if (Step == 0)
        {
            const auto& Settings = Stage->GetSettings();
            const auto& Templates = Stage->GetBuildingLibrary().GetTemplates();
            const BTB::World::FWorldBuildingSites Sites(Settings, Templates);
            // The opening ring can be empty by design. Fly to a site from the production planner.
            for (int32 Radius = Settings.SpawnClearRadius + 1;
                !Templates.IsEmpty() && Radius <= Settings.WorldRadiusInChunks; ++Radius)
            {
                for (int32 Y = -Radius; Y <= Radius; ++Y)
                {
                    for (int32 X = -Radius; X <= Radius; ++X)
                    {
                        if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Radius)
                        {
                            continue;
                        }
                        if (const auto Site = Sites.Select(FIntPoint(X, Y)))
                        {
                            TeleportPlayer(Site->FootprintCm.GetCenter() + FVector(0, 0, 1500.0));
                            StepStartedAt = Now;
                            Step = 1;
                            return;
                        }
                    }
                }
            }
            FinishSmoke(false, TEXT("The packaged world did not plan an authored building site."));
            return;
        }
        if (Step == 2)
        {
            return;
        }
        if (Step == 3)
        {
            if (Now - StepStartedAt >= 0.5)
            {
                FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(ScreenshotPath), true, false);
                ScreenshotPath.Reset();
                Step = 1;
                StepStartedAt = Now;
            }
            return;
        }
        for (TActorIterator<ABTBStructureActor> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner() == Stage && !It->IsHidden() && It->GetModuleCount() >= 2)
            {
                if (!ScreenshotPath.IsEmpty())
                {
                    // Frame the live streamed structure and give its HUD marker time to fade in.
                    const FVector Center = It->GetComponentsBoundingBox(false).GetCenter();
                    const FVector Eye = Center + FVector(-4500, -4500, 3200);
                    auto* Camera = GetWorld()->SpawnActor<ACameraActor>(Eye, (Center - Eye).Rotation());
                    GetWorld()->GetFirstPlayerController()->SetViewTarget(Camera);
                    TeleportPlayer(Center + FVector(3200, -3200, 1600));
                    if (FParse::Param(FCommandLine::Get(), TEXT("BTBCaptureStructureStatus")))
                    {
                        if (auto* HUD = GetWorld()->GetFirstPlayerController()->GetHUD<ABTBSiegeHUD>())
                        {
                            HUD->ToggleDiagnostics();
                            HUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 3));
                            HUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 4));
                            It->ApplyModuleBlast(Center, 450.0, 4.0);
                        }
                    }
                    Step = 3;
                    StepStartedAt = Now;
                    return;
                }
                Step = 2;
                BTB::Tests::RunStructureBlastSmoke(**It,
                    [this](bool bPassed, const FString& Error) { FinishSmoke(bPassed, Error); });
                return;
            }
        }
        if (Now - StepStartedAt > 30.0)
        {
            FinishSmoke(false, TEXT("No authored building streamed into the exploration area."));
        }
        return;
    }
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
        if (!OpeningScreenshotPath.IsEmpty())
        {
            if (Now - StepStartedAt < 2.0)
            {
                return;
            }
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(OpeningScreenshotPath), true, false);
            OpeningScreenshotPath.Reset();
            // Leave the opening view in place for this rendered frame.
            return;
        }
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
        // Center the brush on the first cell across a seam so both neighboring collision meshes must update.
        const FVector Origin = PlayerVehicle->GetActorLocation();
        const FIntVector EditCell((NewColumn.X + 1) * Settings.ChunkSize,
            FMath::FloorToInt((Origin.Y + 1000.0f) / Settings.CellSizeCm), 0);
        const int32 Surface = Stage->GetSurfaceZAt(EditCell.X, EditCell.Y);
        if (Surface < 0)
        {
            FinishSmoke(false, TEXT("No terrain surface under the edit point."));
            return;
        }
        EditPoint = FVector((EditCell.X + 0.5f) * Settings.CellSizeCm, (EditCell.Y + 0.5f) * Settings.CellSizeCm,
            (Surface + 0.5f) * Settings.CellSizeCm);
        const int32 NeighborSurface = Stage->GetSurfaceZAt(EditCell.X - 1, EditCell.Y);
        const FVector NeighborPoint = EditPoint - FVector(Settings.CellSizeCm, 0.0, 0.0);
        if (NeighborSurface < 1 || Surface < 1 ||
            !TerrainCollisionAt(*GetWorld(), *PlayerVehicle, EditPoint, (Surface + 1) * Settings.CellSizeCm) ||
            !TerrainCollisionAt(*GetWorld(), *PlayerVehicle, NeighborPoint, (NeighborSurface + 1) * Settings.CellSizeCm))
        {
            FinishSmoke(false, TEXT("The seam probe did not hit the original terrain surfaces."));
            return;
        }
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
        if (!TerrainCollisionAt(*GetWorld(), *PlayerVehicle, EditPoint, Surface * Settings.CellSizeCm) ||
            !TerrainCollisionAt(*GetWorld(), *PlayerVehicle, NeighborPoint, NeighborSurface * Settings.CellSizeCm))
        {
            FinishSmoke(false, TEXT("A seam collision surface did not update after digging."));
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
            if (!TerrainCollisionAt(*GetWorld(), *PlayerVehicle, EditPoint, EditPoint.Z - Settings.CellSizeCm * 0.5))
            {
                FinishSmoke(false, TEXT("The reloaded collision did not retain the excavated surface."));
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
        Report->SetNumberField(TEXT("distanceTerrainTriangles"), Stage->GetDistanceTerrainTriangles());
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
        Report->SetNumberField(TEXT("meteorSpawned"), WeatherView.GetTotalMeteors() - MeteorSpawnBaseline);
        Report->SetNumberField(TEXT("meteorPeak"), MeteorPeak);
        Report->SetBoolField(TEXT("tornadoSpawned"), bTornadoSpawned);
        Report->SetNumberField(TEXT("lastWarningSeconds"), WeatherView.GetWarningSeconds());
        Report->SetBoolField(TEXT("warningObserved"), bWarningObserved);
        Report->SetBoolField(TEXT("weatherActive"), Weather.HasEvent());
    }
    if (bModeSmoke)
    {
        Report->SetBoolField(TEXT("modeSmoke"), true);
        Report->SetStringField(TEXT("modeState"), ModeStateName(ModeFlow.GetState()));
        Report->SetNumberField(TEXT("modeScenes"), ModeFlow.GetLoadedModeSceneCount());
        Report->SetBoolField(TEXT("worldStageValid"), IsValid(Stage));
        Report->SetBoolField(TEXT("playerVehicleValid"), IsValid(PlayerVehicle));
        Report->SetBoolField(TEXT("siegeStageValid"), IsValid(SiegeStage.Get()));
        Report->SetBoolField(TEXT("siegeLevelValid"), IsValid(SiegeStreamingLevel));
    }
    if (bM9Smoke)
    {
        Report->SetBoolField(TEXT("m9Smoke"), true);
        Report->SetNumberField(TEXT("m9Patrol"), IsValid(Stage) ? Stage->GetFarPatrolCount() : 0);
        Report->SetBoolField(TEXT("m9Abstracted"), IsValid(Stage) ? Stage->IsFarPatrolAbstracted() : false);
        Report->SetBoolField(TEXT("m9AbstractedAtStart"), bM9AbstractedSeen);
        Report->SetBoolField(TEXT("m9Resumed"), bM9Resumed);
        Report->SetNumberField(TEXT("m9Steps"), IsValid(Stage) ? Stage->GetFarPatrolSteps() : 0);
        Report->SetNumberField(TEXT("m9TravelCm"), M9TravelCm);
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
