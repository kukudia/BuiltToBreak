// Runs the menu/combat flow and keeps the mission actors repeatable.
#include "Gameplay/BTBPlayableGameMode.h"

#include "VFX/BTBWorldVfx.h"
#include "BTBAudioSubsystem.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Gameplay/BTBPlayableHUD.h"
#include "Gameplay/BTBGameSettings.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "Sim/BTBFragment.h"
#include "Tests/TrialSmoke.h"
#include "UI/BTBMainMenuWidget.h"
#include "Components/Button.h"
#include "UI/BTBLanguage.h"
#include "UnrealClient.h"

ABTBPlayableGameMode::ABTBPlayableGameMode()
{
    DefaultPawnClass = nullptr;
    PlayerControllerClass = ABTBPlayablePlayerController::StaticClass();
    // P2 UI is UMG; the Canvas HUD class is retained only as historical code.
    HUDClass = AHUD::StaticClass();
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

FString ABTBPlayableGameMode::GetDefaultDesignPath()
{
    return TEXT("Content/Demo/Vehicles/02 Vanguard.design.json");
}

void ABTBPlayableGameMode::StartPlay()
{
    Super::StartPlay();
    // Apply the persisted master volume before the menu or trial produces audio.
    if (UBTBGameSettings* Settings = UBTBGameSettings::LoadOrCreate())
    {
        Settings->Apply(GetWorld());
    }
    // The preview level has no floor. Give ships somewhere to land when hover is off.
    if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
    {
        auto* Floor = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, 400.0), FRotator::ZeroRotator);
        if (Floor)
        {
            Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
            Floor->GetStaticMeshComponent()->SetStaticMesh(Mesh);
            Floor->SetActorScale3D(FVector(240.0, 240.0, 1.0));
        }
    }
    MissionController = GetWorld()->GetFirstPlayerController();
    MissionDesignPath = GetDefaultDesignPath();

    FString ShotMode;
    if (FParse::Value(FCommandLine::Get(), TEXT("BTBShot="), ShotMode))
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("BTBChinese")))
        {
            BTB::UI::ApplyLanguage(TEXT("zh-Hans"));
        }
        if (ShotMode.Equals(TEXT("SiegeMenu"), ESearchCase::IgnoreCase))
        {
            OpenMenu();
            auto* Controller = CastChecked<ABTBPlayablePlayerController>(GetWorld()->GetFirstPlayerController());
            CastChecked<UButton>(Controller->GetMenuWidget()->GetWidgetFromName(TEXT("SiegeMode")))->OnClicked.Broadcast();
        }
        else if (ShotMode.Equals(TEXT("Settings"), ESearchCase::IgnoreCase))
        {
            OpenMenu();
            auto* Controller = CastChecked<ABTBPlayablePlayerController>(GetWorld()->GetFirstPlayerController());
            CastChecked<UButton>(Controller->GetMenuWidget()->GetWidgetFromName(TEXT("SettingsButton")))->OnClicked.Broadcast();
        }
        else if (ShotMode.Equals(TEXT("Menu"), ESearchCase::IgnoreCase))
        {
            OpenMenu();
        }
        else
        {
            StartMission(MissionDesignPath);
        }
        ScheduleScreenshot(ShotMode);
        return;
    }

    // Automation and demo entry points skip the menu so their fixed scripts stay deterministic.
    if (FParse::Param(FCommandLine::Get(), TEXT("BTBTrialSmoke")) ||
        FParse::Param(FCommandLine::Get(), TEXT("BTBDemo")) ||
        FParse::Param(FCommandLine::Get(), TEXT("BTBFractureSmoke")) ||
        FParse::Param(FCommandLine::Get(), TEXT("BTBCollisionSmoke")) ||
        FParse::Param(FCommandLine::Get(), TEXT("BTBNavigationSmoke")))
    {
        StartMission(MissionDesignPath);
#if WITH_DEV_AUTOMATION_TESTS
        if (FParse::Param(FCommandLine::Get(), TEXT("BTBTrialSmoke")))
        {
            RunTrialSmoke(*this);
        }
#endif
        if (FParse::Param(FCommandLine::Get(), TEXT("BTBCollisionSmoke")))
        {
            RunCollisionSmoke();
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("BTBFractureSmoke")))
        {
            RunFractureSmoke();
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("BTBNavigationSmoke")))
        {
            RunNavigationSmoke();
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("BTBDemo")))
        {
            StartDemo();
        }
        return;
    }
    OpenMenu();
    if (FParse::Param(FCommandLine::Get(), TEXT("BTBMenuSmoke")))
    {
        RunMenuSmoke();
    }
}

ABTBVehicle* ABTBPlayableGameMode::SpawnVehicle(const FVector& Location, const FString& DesignPath)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Vehicle = GetWorld()->SpawnActor<ABTBVehicle>(Location, FRotator::ZeroRotator, Params);
    if (!Vehicle)
    {
        return nullptr;
    }

    Vehicle->DesignFile.FilePath = DesignPath.IsEmpty() ? GetDefaultDesignPath() : DesignPath;
    FString Error;
    if (!Vehicle->InitializeVehicle(Error))
    {
        UE_LOG(LogTemp, Error, TEXT("BTB could not assemble %s: %s"), *Vehicle->DesignFile.FilePath, *Error);
        Vehicle->Destroy();
        return nullptr;
    }
    Vehicle->SetHoverRequested(true);
    return Vehicle;
}

void ABTBPlayableGameMode::SpawnMenuShowcase()
{
    if (ShowcaseVehicle || !GetWorld())
    {
        return;
    }
    ShowcaseVehicle = SpawnVehicle(FVector(0.0, 0.0, 2200.0), MissionDesignPath);
    if (!ShowcaseVehicle)
    {
        return;
    }
    if (MissionController)
    {
        MissionController->SetViewTarget(ShowcaseVehicle);
    }
}

void ABTBPlayableGameMode::SpawnMissionActors()
{
    if (!GetWorld() || !MissionController)
    {
        return;
    }

    if (auto* Vfx = GetWorld()->GetSubsystem<UBTBWorldVfx>())
    {
        Vfx->WarmExplosions();
    }
    PlayerVehicle = SpawnVehicle(FVector(-4500.0, 0.0, 1800.0), MissionDesignPath);
    if (!PlayerVehicle)
    {
        UE_LOG(LogTemp, Error, TEXT("BTB playable slice could not spawn the player vehicle"));
        return;
    }
    PlayerVehicle->bIsPlayerVehicle = true;

    MissionController->SetViewTarget(PlayerVehicle);
    SpawnNextTarget();
    GetWorldTimerManager().SetTimer(ReturnFireTimer, this, &ABTBPlayableGameMode::ApplyReturnFire, 4.0f, true);
}

void ABTBPlayableGameMode::SpawnNextTarget()
{
    if (!GetWorld() || !PlayerVehicle)
    {
        return;
    }

    const FVector SpawnLocation = PlayerVehicle->GetActorLocation() + FVector(3200.0, 0.0, 0.0);
    TargetVehicle = SpawnVehicle(SpawnLocation, MissionDesignPath);
    if (!TargetVehicle)
    {
        UE_LOG(LogTemp, Error, TEXT("BTB playable slice could not spawn the target vehicle"));
    }
}

void ABTBPlayableGameMode::StartMission(const FString& DesignPath)
{
    GetWorldTimerManager().ClearTimer(TargetRespawnTimer);
    GetWorldTimerManager().ClearTimer(ReturnFireTimer);
    if (IsValid(TargetVehicle))
    {
        TargetVehicle->Destroy();
    }
    if (IsValid(PlayerVehicle))
    {
        PlayerVehicle->Destroy();
    }
    if (IsValid(ShowcaseVehicle))
    {
        ShowcaseVehicle->Destroy();
    }
    PlayerVehicle = nullptr;
    TargetVehicle = nullptr;
    ShowcaseVehicle = nullptr;
    TargetsDestroyed = 0;
    MissionDesignPath = DesignPath.IsEmpty() ? GetDefaultDesignPath() : DesignPath;

    SetFlow(EBTBGameFlow::Playing);
    if (ABTBPlayablePlayerController* Controller = Cast<ABTBPlayablePlayerController>(MissionController))
    {
        Controller->ShowGameplayUI();
    }
    SpawnMissionActors();
    if (IsValid(ResultCamera))
    {
        ResultCamera->Destroy();
        ResultCamera = nullptr;
    }
    if (!IsValid(PlayerVehicle) || !IsValid(TargetVehicle))
    {
        EndMissionLost();
    }
}

void ABTBPlayableGameMode::OpenMenu()
{
    if (Flow != EBTBGameFlow::Menu)
    {
        SuspendedFlow = Flow;
    }
    GetWorldTimerManager().PauseTimer(TargetRespawnTimer);
    GetWorldTimerManager().PauseTimer(ReturnFireTimer);
    if (SuspendedFlow == EBTBGameFlow::Menu)
    {
        SpawnMenuShowcase();
    }
    SetFlow(EBTBGameFlow::Menu);
    if (ABTBPlayablePlayerController* Controller = Cast<ABTBPlayablePlayerController>(MissionController))
    {
        Controller->ShowMenu(/*bPaused=*/SuspendedFlow != EBTBGameFlow::Menu);
    }
}

void ABTBPlayableGameMode::ResumeMission()
{
    if (!IsMenuOpen())
    {
        return;
    }
    if (SuspendedFlow != EBTBGameFlow::Menu)
    {
        SetFlow(SuspendedFlow);
        if (ABTBPlayablePlayerController* Controller = Cast<ABTBPlayablePlayerController>(MissionController))
        {
            Controller->ShowGameplayUI();
        }
        GetWorldTimerManager().UnPauseTimer(TargetRespawnTimer);
        GetWorldTimerManager().UnPauseTimer(ReturnFireTimer);
    }
    else
    {
        StartMission(MissionDesignPath);
    }
}

void ABTBPlayableGameMode::SetFlow(EBTBGameFlow NewFlow)
{
    Flow = NewFlow;
    if (UBTBAudioSubsystem* Audio = GetAudio())
    {
        using BTB::Audio::EScene;
        Audio->SetScene(NewFlow == EBTBGameFlow::Playing ? EScene::Battle :
            NewFlow == EBTBGameFlow::Won ? EScene::Victory :
            NewFlow == EBTBGameFlow::Lost ? EScene::Defeat : EScene::Menu);
    }
}

UBTBAudioSubsystem* ABTBPlayableGameMode::GetAudio() const
{
    UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    return GameInstance ? GameInstance->GetSubsystem<UBTBAudioSubsystem>() : nullptr;
}

void ABTBPlayableGameMode::RunCollisionSmoke()
{
    GetWorldTimerManager().ClearTimer(ReturnFireTimer);
    ABTBVehicle* Player = PlayerVehicle;
    if (!Player)
    {
        UE_LOG(LogTemp, Error, TEXT("BTBCollisionSmoke: no player vehicle"));
        FPlatformMisc::RequestExitWithStatus(false, 1);
        return;
    }
    Player->bEnableFracture = false;
    Player->SetHoverRequested(false);
    if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
    {
        const FVector WallLocation = Player->GetActorLocation() + FVector(3000.0, 0.0, 0.0);
        auto* Wall = GetWorld()->SpawnActor<AStaticMeshActor>(WallLocation, FRotator::ZeroRotator);
        if (Wall)
        {
            Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
            Wall->GetStaticMeshComponent()->SetStaticMesh(Mesh);
            Wall->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
            Wall->SetActorScale3D(FVector(0.5, 20.0, 20.0));
        }
    }
    Player->GetHull()->SetPhysicsLinearVelocity(FVector(2500.0, 0.0, 0.0));
    FTimerHandle CheckTimer;
    GetWorldTimerManager().SetTimer(CheckTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
    {
        ABTBVehicle* Ship = PlayerVehicle;
        const bool bHit = Ship && Ship->GetHitEventCount() > 0 && Ship->GetLastImpactEnergyJ() > 0.0f;
        UE_LOG(LogTemp, Display, TEXT("BTBCollisionSmoke: hits=%d impactJ=%.2f hitsOk=%d"),
            Ship ? Ship->GetHitEventCount() : -1, Ship ? Ship->GetLastImpactEnergyJ() : 0.0f, bHit ? 1 : 0);
        FPlatformMisc::RequestExitWithStatus(false, bHit ? 0 : 1);
    }), 4.0f, false);
}

void ABTBPlayableGameMode::StartDemo()
{
    if (!PlayerVehicle)
    {
        UE_LOG(LogTemp, Error, TEXT("BTBDemo: no player vehicle"));
        FPlatformMisc::RequestExitWithStatus(false, 1);
        return;
    }
    bDemoMode = true;
    FParse::Value(FCommandLine::Get(), TEXT("DemoSeconds="), DemoDurationSeconds);
    DemoDurationSeconds = FMath::Clamp(DemoDurationSeconds, 5.0, 120.0);
    DemoDirectory = FPaths::ProjectDir() / TEXT("LocalArtifacts/P2/Demo") /
        FString::Printf(TEXT("P2-%s"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
    IFileManager::Get().MakeDirectory(*DemoDirectory, true);
    DemoStartSeconds = FPlatformTime::Seconds();
    DemoNextShotSeconds = DemoStartSeconds + 1.0;
    DemoFrameIndex = 0;
    // Keep the trial target cycling for the whole recording.
    TargetsToWin = 9;
    GetWorldTimerManager().ClearTimer(ReturnFireTimer);
    PlayerVehicle->SetHoverRequested(true);
    PlayerVehicle->SetTargetHeightCm(PlayerVehicle->GetHull()->GetComponentLocation().Z);
    GetWorldTimerManager().SetTimer(ScreenshotTimer, this, &ABTBPlayableGameMode::CaptureDemoFrame, 1.0 / 6.0, true);
    SetActorTickEnabled(true);
    UE_LOG(LogTemp, Display, TEXT("BTBDemo: recording %.0fs to %s"), DemoDurationSeconds, *DemoDirectory);
}

void ABTBPlayableGameMode::CaptureDemoFrame()
{
    if (!bDemoMode || FScreenshotRequest::IsScreenshotRequested())
    {
        return;
    }
    const FString Filename = DemoDirectory / FString::Printf(TEXT("Demo-%04d.png"), DemoFrameIndex++);
    FScreenshotRequest::RequestScreenshot(Filename, true, false);
}

void ABTBPlayableGameMode::TickDemo(float DeltaSeconds)
{
    const double Now = FPlatformTime::Seconds();
    const double Elapsed = Now - DemoStartSeconds;
    if (Elapsed >= DemoDurationSeconds)
    {
        FinishDemo();
        return;
    }
    if (!IsValid(PlayerVehicle))
    {
        return;
    }
    const float Yaw = 22.0f * FMath::Sin(static_cast<float>(Elapsed) * 0.35f);
    PlayerVehicle->SetCameraYaw(Yaw);
    BTB::Input::FInputFrame Frame;
    Frame.MoveX = BTB::Input::FInputFrame::Quantize(0.35f * FMath::Sin(static_cast<float>(Elapsed) * 0.55f));
    Frame.MoveY = BTB::Input::FInputFrame::Quantize(0.75f * FMath::Sin(static_cast<float>(Elapsed) * 0.4f));
    Frame.Throttle = 255;
    Frame.SetButton(BTB::Input::EInputButton::LiftUp, FMath::Fmod(Elapsed, 5.0) < 1.2);
    Frame.SetButton(BTB::Input::EInputButton::LiftDown, FMath::Fmod(Elapsed, 7.0) > 6.0);
    Frame.SetButton(BTB::Input::EInputButton::Boost, FMath::Fmod(Elapsed, 9.0) < 1.5);
    PlayerVehicle->ApplyInputFrame(Frame, Yaw);
    if (Elapsed >= DemoNextShotSeconds - DemoStartSeconds)
    {
        DemoNextShotSeconds += 0.9;
        FirePlayerShot();
    }
}

void ABTBPlayableGameMode::FinishDemo()
{
    if (!bDemoMode)
    {
        return;
    }
    bDemoMode = false;
    GetWorldTimerManager().ClearTimer(ScreenshotTimer);
    SetActorTickEnabled(false);
    const FString Manifest = FString::Printf(
        TEXT("{\n  \"schemaVersion\": 1,\n  \"tool\": \"BTBDemo\",\n  \"directory\": \"%s\",\n"
             "  \"frames\": %d,\n  \"fps\": 6,\n  \"requestedSeconds\": %.1f\n}\n"),
        *DemoDirectory.Replace(TEXT("\\"), TEXT("/")), DemoFrameIndex, DemoDurationSeconds);
    FFileHelper::SaveStringToFile(Manifest, *(DemoDirectory / TEXT("demo.json")));
    UE_LOG(LogTemp, Display, TEXT("BTBDemo: stopped at %d frames in %s"), DemoFrameIndex, *DemoDirectory);
    GetWorldTimerManager().SetTimer(ScreenshotExitTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
    {
        FPlatformMisc::RequestExitWithStatus(false, DemoFrameIndex > 0 ? 0 : 1);
    }), 2.0f, false);
}

void ABTBPlayableGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Flow == EBTBGameFlow::Playing && IsValid(PlayerVehicle) && PlayerVehicle->GetHull())
    {
        if (auto* Audio = GetAudio())
        {
            Audio->SetScene(BTB::Audio::EScene::Battle, PlayerVehicle->GetHull()->GetPhysicsLinearVelocity().Size());
        }
    }
    if (Flow == EBTBGameFlow::Playing)
    {
        if (!IsValid(PlayerVehicle) || PlayerVehicle->IsCockpitDestroyed())
        {
            EndMissionLost();
        }
        else if (!IsValid(TargetVehicle) && !GetWorldTimerManager().TimerExists(TargetRespawnTimer))
        {
            // An externally destroyed target must not leave the trial without an opponent.
            SpawnNextTarget();
            if (!IsValid(TargetVehicle))
            {
                EndMissionLost();
            }
        }
    }
    if (bDemoMode)
    {
        TickDemo(DeltaSeconds);
    }
}

void ABTBPlayableGameMode::RunMenuSmoke()
{
    FTimerHandle LaunchTimer;
    FTimerHandle PauseTimer;
    FTimerHandle ResumeTimer;
    GetWorldTimerManager().SetTimer(LaunchTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
    {
        StartMission(MissionDesignPath);
        UE_LOG(LogTemp, Display, TEXT("BTBMenuSmoke: launched flow=%d player=%s"), static_cast<int32>(Flow),
            PlayerVehicle ? TEXT("yes") : TEXT("no"));
    }), 2.0f, false);
    GetWorldTimerManager().SetTimer(PauseTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
    {
        OpenMenu();
        UE_LOG(LogTemp, Display, TEXT("BTBMenuSmoke: paused flow=%d playerKept=%d"), static_cast<int32>(Flow),
            PlayerVehicle ? 1 : 0);
    }), 3.5f, false);
    GetWorldTimerManager().SetTimer(ResumeTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
    {
        ABTBVehicle* Before = PlayerVehicle;
        ResumeMission();
        const bool bPassed = !IsMenuOpen() && PlayerVehicle == Before && IsValid(PlayerVehicle);
        UE_LOG(LogTemp, Display, TEXT("BTBMenuSmoke: resumed flow=%d samePlayer=%d pass=%d"),
            static_cast<int32>(Flow), PlayerVehicle == Before ? 1 : 0, bPassed ? 1 : 0);
        FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
    }), 4.5f, false);
}

void ABTBPlayableGameMode::RunNavigationSmoke()
{
    GetWorldTimerManager().ClearTimer(ReturnFireTimer);
    ABTBVehicle* Player = PlayerVehicle;
    if (!Player)
    {
        UE_LOG(LogTemp, Error, TEXT("BTBNavigationSmoke: no player vehicle"));
        FPlatformMisc::RequestExitWithStatus(false, 1);
        return;
    }
    Player->SetHoverRequested(false);
    AStaticMeshActor* Wall = nullptr;
    if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
    {
        Wall = GetWorld()->SpawnActor<AStaticMeshActor>(Player->GetActorLocation() + FVector(2500.0, 0.0, 0.0),
            FRotator::ZeroRotator);
        if (Wall)
        {
            Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
            Wall->GetStaticMeshComponent()->SetStaticMesh(Mesh);
            Wall->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
            Wall->SetActorScale3D(FVector(1.0, 20.0, 20.0));
        }
    }
    const BTB::Nav::FNavigationHit HitBefore = Player->QueryNavigationHit(FVector(1.0, 0.0, 0.0), 6000.0f);
    // Move the wall into the hull to exercise the deep-contact escape branch.
    if (Wall)
    {
        Wall->SetActorLocation(Player->GetActorLocation() + FVector(100.0, 0.0, 0.0));
    }
    const BTB::Nav::FNavigationEscape EscapeBefore = Player->QueryNavigationEscape(50.0f);
    if (Wall)
    {
        Wall->Destroy();
        Wall = nullptr;
    }
    // The trial target is also a world obstacle; the clearing check needs an empty lane.
    if (IsValid(TargetVehicle))
    {
        TargetVehicle->Destroy();
        TargetVehicle = nullptr;
    }
    const BTB::Nav::FNavigationHit HitAfter = Player->QueryNavigationHit(FVector(1.0, 0.0, 0.0), 6000.0f);
    const BTB::Nav::FNavigationEscape EscapeAfter = Player->QueryNavigationEscape(50.0f);
    const bool bPassed = HitBefore.bHit && EscapeBefore.bBlocked && !HitAfter.bHit && !EscapeAfter.bBlocked;
    UE_LOG(LogTemp, Display,
        TEXT("BTBNavigationSmoke: hitBefore=%d distance=%.0f escapeBefore=%d dir=(%.0f,%.0f) pen=%.0f "
             "hitAfter=%d escapeAfter=%d pass=%d"),
        HitBefore.bHit ? 1 : 0, HitBefore.DistanceCm, EscapeBefore.bBlocked ? 1 : 0,
        EscapeBefore.Direction.X, EscapeBefore.Direction.Y, EscapeBefore.PenetrationCm, HitAfter.bHit ? 1 : 0,
        EscapeAfter.bBlocked ? 1 : 0, bPassed ? 1 : 0);
    FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}

void ABTBPlayableGameMode::RunFractureSmoke()
{    GetWorldTimerManager().ClearTimer(ReturnFireTimer);
    ABTBVehicle* Player = PlayerVehicle;
    if (!Player)
    {
        UE_LOG(LogTemp, Error, TEXT("BTBFractureSmoke: no player vehicle"));
        FPlatformMisc::RequestExitWithStatus(false, 1);
        return;
    }
    Player->bEnableFracture = true;
    Player->GetHull()->SetPhysicsLinearVelocity(FVector(500.0, 0.0, 0.0));
    Player->GetHull()->SetPhysicsAngularVelocityInRadians(FVector(0.0, 0.0, 1.0), false);

    const BTB::Assembly::FShipBody& Body = Player->GetAssembly();
    int32 Articulation = INDEX_NONE;
    for (int32 Removed = 0; Removed < Body.Parts.Num() && Articulation == INDEX_NONE; ++Removed)
    {
        if (Removed == Body.CockpitPartIndex)
        {
            continue;
        }
        TBitArray<> Visited(false, Body.Parts.Num());
        Visited[Removed] = true;
        int32 Components = 0;
        TArray<int32> Stack;
        for (int32 Root = 0; Root < Body.Parts.Num() && Components <= 1; ++Root)
        {
            if (Visited[Root])
            {
                continue;
            }
            ++Components;
            Visited[Root] = true;
            Stack.Reset();
            Stack.Add(Root);
            while (!Stack.IsEmpty())
            {
                const int32 Current = Stack.Pop(EAllowShrinking::No);
                for (const int32 Neighbor : Player->GetGraph().GetNeighbors(Current))
                {
                    if (!Visited[Neighbor])
                    {
                        Visited[Neighbor] = true;
                        Stack.Add(Neighbor);
                    }
                }
            }
        }
        if (Components > 1)
        {
            Articulation = Removed;
        }
    }
    if (Articulation == INDEX_NONE)
    {
        UE_LOG(LogTemp, Error, TEXT("BTBFractureSmoke: no articulation part found"));
        FPlatformMisc::RequestExitWithStatus(false, 1);
        return;
    }
    Player->GetDamageModel().ApplyDamage(Articulation, 1.0e6f, GetWorld()->GetTimeSeconds());
    const bool bFractured = Player->FractureDestroyedParts();
    UE_LOG(LogTemp, Display, TEXT("BTBFractureSmoke: part=%d fractured=%d fragments=%d retained=%d"),
        Articulation, bFractured ? 1 : 0, Player->GetFragmentCount(), Player->GetRetainedPartCount());
    FPlatformMisc::RequestExitWithStatus(false, bFractured && Player->GetFragmentCount() > 0 ? 0 : 1);
}

bool ABTBPlayableGameMode::CanFire(const ABTBVehicle* Shooter, const ABTBVehicle* Target, FHitResult& OutHit) const
{
    if (!IsValid(Shooter) || !IsValid(Target))
    {
        return false;
    }
    const FVector Start = Shooter->GetCockpitLocation();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BTBTrialShot), false, Shooter);
    for (TActorIterator<ABTBFragment> It(GetWorld()); It; ++It)
    {
        Params.AddIgnoredActor(*It);
    }
    const auto TraceTarget = [&](const FVector& End)
    {
        return FVector::DistSquared(Start, End) <= FMath::Square(6500.0) &&
            GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, ECC_Visibility, Params) &&
            OutHit.GetActor() == Target;
    };
    if (TraceTarget(Target->GetCockpitLocation()))
    {
        return true;
    }

    // A grounded hull may expose only its upper surface. Keep the fallback bounded for HUD polling.
    const FBox Bounds = Target->GetHull()->Bounds.GetBox();
    const FVector Center = Bounds.GetCenter();
    const FVector Top(Center.X, Center.Y, Bounds.Max.Z);
    return TraceTarget(Center) || TraceTarget(FMath::Lerp(Center, Top, 0.75));
}

void ABTBPlayableGameMode::FirePlayerShot()
{
    if (Flow != EBTBGameFlow::Playing)
    {
        return;
    }
    FHitResult Hit;
    if (!CanFire(PlayerVehicle, TargetVehicle, Hit))
    {
        return;
    }
    if (UBTBAudioSubsystem* Audio = GetAudio())
    {
        Audio->PlaySfx(BTB::Audio::EBTBSfx::Fire, PlayerVehicle->GetCockpitLocation());
    }
    if (auto* Vfx = GetWorld()->GetSubsystem<UBTBWorldVfx>())
    {
        Vfx->PlayLaser(Hit.TraceStart, Hit.ImpactPoint, FLinearColor(0.1f, 0.85f, 1.0f), &Hit, PlayerVehicle);
    }
    TargetVehicle->ApplyWeaponHit(Hit.ImpactPoint, 220.0f, GetWorld()->GetTimeSeconds());
    if (UBTBAudioSubsystem* Audio = GetAudio())
    {
        Audio->PlaySfx(BTB::Audio::EBTBSfx::Hit, Hit.ImpactPoint);
    }
    if (!TargetVehicle->IsCockpitDestroyed())
    {
        return;
    }
    TargetVehicle->ReleaseDestroyedHull();
    TargetVehicle->Destroy();
    TargetVehicle = nullptr;
    ++TargetsDestroyed;
    if (IsMissionComplete())
    {
        GetWorldTimerManager().ClearTimer(ReturnFireTimer);
        SetFlow(EBTBGameFlow::Won);
    }
    else
    {
        GetWorldTimerManager().SetTimer(TargetRespawnTimer, this, &ABTBPlayableGameMode::SpawnNextTarget, 1.25f, false);
    }
}

void ABTBPlayableGameMode::ApplyReturnFire()
{
    if (Flow != EBTBGameFlow::Playing)
    {
        return;
    }
    FHitResult Hit;
    if (!CanFire(TargetVehicle, PlayerVehicle, Hit))
    {
        return;
    }

    if (UBTBAudioSubsystem* Audio = GetAudio())
    {
        Audio->PlaySfx(BTB::Audio::EBTBSfx::Fire, TargetVehicle->GetCockpitLocation());
    }
    if (auto* Vfx = GetWorld()->GetSubsystem<UBTBWorldVfx>())
    {
        Vfx->PlayLaser(Hit.TraceStart, Hit.ImpactPoint, FLinearColor(1.0f, 0.32f, 0.1f), &Hit, TargetVehicle);
    }
    PlayerVehicle->ApplyWeaponHit(Hit.ImpactPoint, 160.0f, GetWorld()->GetTimeSeconds());
    if (UBTBAudioSubsystem* Audio = GetAudio())
    {
        Audio->PlaySfx(BTB::Audio::EBTBSfx::Hit, Hit.ImpactPoint);
    }
    if (PlayerVehicle->IsCockpitDestroyed())
    {
        EndMissionLost();
    }
}

void ABTBPlayableGameMode::EndMissionLost()
{
    GetWorldTimerManager().ClearTimer(ReturnFireTimer);
    GetWorldTimerManager().ClearTimer(TargetRespawnTimer);
    // Keep the result over the battlefield even after the destroyed ship is removed.
    if (MissionController && MissionController->PlayerCameraManager)
    {
        const FMinimalViewInfo& View = MissionController->PlayerCameraManager->GetCameraCacheView();
        ResultCamera = GetWorld()->SpawnActor<ACameraActor>(View.Location, View.Rotation);
        if (ResultCamera)
        {
            ResultCamera->GetCameraComponent()->SetFieldOfView(View.FOV);
            MissionController->SetViewTarget(ResultCamera);
        }
    }
    if (IsValid(PlayerVehicle))
    {
        PlayerVehicle->ReleaseDestroyedHull();
        PlayerVehicle->Destroy();
    }
    PlayerVehicle = nullptr;
    SetFlow(EBTBGameFlow::Lost);
}

void ABTBPlayableGameMode::RestartMission()
{
    if (Flow == EBTBGameFlow::Menu)
    {
        return;
    }
    StartMission(MissionDesignPath);
}

void ABTBPlayableGameMode::ScheduleScreenshot(const FString& ShotName)
{
    PendingShotName = ShotName;
    GetWorldTimerManager().SetTimer(ScreenshotTimer, this, &ABTBPlayableGameMode::CaptureScreenshot, 4.0f, false);
}

void ABTBPlayableGameMode::CaptureScreenshot()
{
    const FString Directory = FPaths::ProjectDir() / TEXT("LocalArtifacts/P2/Screenshots");
    IFileManager::Get().MakeDirectory(*Directory, true);
    const FString Filename = Directory / FString::Printf(TEXT("P2-%s.png"), *PendingShotName);
    FScreenshotRequest::RequestScreenshot(Filename, true, false);
    UE_LOG(LogTemp, Display, TEXT("BTB screenshot requested: %s"), *Filename);
    // Give Slate and the capture path a few frames before the process exits.
    GetWorldTimerManager().SetTimer(ScreenshotExitTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
    {
        FPlatformMisc::RequestExitWithStatus(false, 0);
    }), 2.0f, false);
}
