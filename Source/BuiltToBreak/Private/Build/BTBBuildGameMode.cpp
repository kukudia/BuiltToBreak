// Workshop game mode and the `-BTBBuildSmoke` end-to-end flow.
#include "Build/BTBBuildGameMode.h"
#include "BTBAudioSubsystem.h"
#include "Engine/GameInstance.h"
#include "Gameplay/BTBGameSettings.h"

#include "Build/BTBBuildPlayerController.h"
#include "Build/BTBBuildStage.h"
#include "Build/BTBWorkshopPawn.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpectatorPawn.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Base64.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UI/BTBBuildWidget.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogBTBBuild, Log, All);

namespace
{
const BTB::Design::FDesignPartDefinition* FindWorkshopPart(const BTB::Build::FBuildWorkshop& Workshop,
    const TCHAR* PrefabSuffix)
{
    return Workshop.GetCatalog().FindByPredicate([PrefabSuffix](const BTB::Design::FDesignPartDefinition& Entry)
    {
        return Entry.UnityPath.EndsWith(PrefabSuffix);
    });
}
}

ABTBBuildGameMode::ABTBBuildGameMode()
{
    DefaultPawnClass = ABTBWorkshopPawn::StaticClass();
    PlayerControllerClass = ABTBBuildPlayerController::StaticClass();
    HUDClass = AHUD::StaticClass();
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ABTBBuildGameMode::StartPlay()
{
    UBTBGameSettings::LoadOrCreate()->Apply(GetWorld());
    Super::StartPlay();
    if (auto* Audio = GetGameInstance()->GetSubsystem<UBTBAudioSubsystem>())
    {
        Audio->SetScene(BTB::Audio::EScene::Workshop);
    }

    bSmoke = FParse::Param(FCommandLine::Get(), TEXT("BTBBuildSmoke"));
    WorkshopRoot = FPaths::ProjectSavedDir() / TEXT("BTB/Workshop");
    FParse::Value(FCommandLine::Get(), TEXT("BTBWorkshopRoot="), WorkshopRoot);
    SmokeOutputPath = WorkshopRoot / TEXT("workshop-smoke.json");
    FParse::Value(FCommandLine::Get(), TEXT("BTBBuildSmokeReport="), SmokeOutputPath);
    FParse::Value(FCommandLine::Get(), TEXT("BTBBuildScreenshot="), SmokeScreenshotPath);
    if (bSmoke)
    {
        // Never touch the player's library during automation.
        WorkshopRoot = FPaths::ProjectSavedDir() / TEXT("BTB/WorkshopSmoke");
        FParse::Value(FCommandLine::Get(), TEXT("BTBWorkshopRoot="), WorkshopRoot);
        SmokeOutputPath = WorkshopRoot / TEXT("workshop-smoke.json");
        FParse::Value(FCommandLine::Get(), TEXT("BTBBuildSmokeReport="), SmokeOutputPath);
    }

    Workshop = MakeUnique<BTB::Build::FBuildWorkshop>();
    if (!bSmoke)
    {
        FString MigrationError;
        BTB::Build::ArchiveLegacySortieDesigns(WorkshopRoot, MigrationError);
        if (!MigrationError.IsEmpty())
        {
            UE_LOG(LogBTBBuild, Warning, TEXT("Sortie design cleanup: %s"), *MigrationError);
        }
    }
    FString Error;
    if (!Workshop->Initialize(WorkshopRoot, Error))
    {
        UE_LOG(LogBTBBuild, Error, TEXT("Workshop initialization failed: %s"), *Error);
        if (bSmoke)
        {
            FinishSmoke(false, Error);
        }
        return;
    }

    EnsureStage();
    EnsureEnvironment();

    FString SwitchError;
    const auto Kind = BTB::Build::EBuildTargetKind::PlayerDesign;
    const FString RequestedDesign = UGameplayStatics::ParseOption(OptionsString, TEXT("BTBWorkshopDesign"));
    FString DesignName;
    const bool bReturning = !bSmoke && !RequestedDesign.IsEmpty() &&
        FBase64::Decode(RequestedDesign, DesignName, EBase64Mode::UrlSafe) &&
        Workshop->ListTargets(Kind).Contains(DesignName);
    if (!(bReturning ? Workshop->SwitchTarget(Kind, DesignName, SwitchError)
        : Workshop->SwitchTargetKind(Kind, SwitchError)))
    {
        UE_LOG(LogBTBBuild, Error, TEXT("Could not open a player design: %s"), *SwitchError);
        if (bSmoke)
        {
            FinishSmoke(false, SwitchError);
        }
        return;
    }

    GetWorldTimerManager().SetTimerForNextTick(this, &ABTBBuildGameMode::FocusOnConstruct);
    if (bSmoke)
    {
        StartSmoke();
    }
    else
    {
        UE_LOG(LogBTBBuild, Display, TEXT("BTB workshop ready: root=%s, design=%s"), *WorkshopRoot,
            *Workshop->GetCurrentName());
    }
}

void ABTBBuildGameMode::EnsureStage()
{
    for (TActorIterator<ABTBBuildStage> It(GetWorld()); It; ++It)
    {
        Stage = *It;
        break;
    }
    if (!Stage)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Stage = GetWorld()->SpawnActor<ABTBBuildStage>(ABTBBuildStage::StaticClass(), FVector::ZeroVector,
            FRotator::ZeroRotator, Params);
    }
    if (Stage)
    {
        Stage->InitializeStage(Workshop.Get());
    }
}

void ABTBBuildGameMode::EnsureEnvironment()
{
    bool bHasSun = false;
    bool bHasAtmosphere = false;
    bool bHasSkyLight = false;
    for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
    {
        bHasSun = true;
        break;
    }
    for (TActorIterator<ASkyAtmosphere> It(GetWorld()); It; ++It)
    {
        bHasAtmosphere = true;
        break;
    }
    for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
    {
        bHasSkyLight = true;
        break;
    }

    if (!bHasAtmosphere)
    {
        if (ASkyAtmosphere* Atmosphere = GetWorld()->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector,
            FRotator::ZeroRotator))
        {
            SpawnedLighting.Add(Atmosphere);
        }
    }
    if (!bHasSun)
    {
        if (ADirectionalLight* Sun = GetWorld()->SpawnActor<ADirectionalLight>(FVector(0.0f, 0.0f, 10000.0f),
            FRotator(-48.0f, -35.0f, 0.0f)))
        {
            SpawnedLighting.Add(Sun);
            if (UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
            {
                Light->SetMobility(EComponentMobility::Movable);
                Light->SetIntensity(3.0f);
                Light->SetLightColor(FLinearColor(1.0f, 0.95f, 0.86f));
                Light->bAtmosphereSunLight = true;
            }
        }
    }
    if (!bHasSkyLight)
    {
        if (ASkyLight* Sky = GetWorld()->SpawnActor<ASkyLight>(FVector(0.0f, 0.0f, 5000.0f), FRotator::ZeroRotator))
        {
            SpawnedLighting.Add(Sky);
            if (USkyLightComponent* Light = Sky->GetLightComponent())
            {
                Light->SetMobility(EComponentMobility::Movable);
                Light->SourceType = ESkyLightSourceType::SLS_CapturedScene;
                Light->bRealTimeCapture = true;
                Light->SetIntensity(2.4f);
            }
        }
    }
}

void ABTBBuildGameMode::FocusOnConstruct()
{
    if (!IsValid(Stage))
    {
        return;
    }
    if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
    {
        Stage->FocusCameraOnConstruct(Controller->GetPawn());
    }
}

bool ABTBBuildGameMode::SwitchTargetKind(BTB::Build::EBuildTargetKind Kind, FString& OutError)
{
    if (!Workshop.IsValid())
    {
        OutError = TEXT("The workshop is not initialized.");
        return false;
    }
    const bool bSwitched = Workshop->SwitchTargetKind(Kind, OutError);
    if (bSwitched && IsValid(Stage))
    {
        Stage->FocusCameraOnConstruct(GetWorld()->GetFirstPlayerController()
            ? GetWorld()->GetFirstPlayerController()->GetPawn()
            : nullptr);
    }
    return bSwitched;
}

void ABTBBuildGameMode::ReturnToWorkshopEntry()
{
    UGameplayStatics::OpenLevel(this, FName(*ReturnLevelName));
}

void ABTBBuildGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bSmoke && !bFinished)
    {
        TickSmoke();
    }
}

void ABTBBuildGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (ABTBBuildPlayerController* Controller = Cast<ABTBBuildPlayerController>(GetWorld()->GetFirstPlayerController()))
    {
        if (UBTBBuildWidget* Widget = Controller->GetBuildWidget())
        {
            Widget->SetWorkshop(nullptr);
        }
    }
    if (IsValid(Stage))
    {
        Stage->InitializeStage(nullptr);
    }
    Workshop.Reset();
    Super::EndPlay(EndPlayReason);
}

void ABTBBuildGameMode::StartSmoke()
{
    // The world starts before the editor finishes its asynchronous asset scan, so the readiness timeout
    // begins on the first game tick rather than at map load.
    SmokeStartedAt = 0.0;
    SmokeStepStartedAt = 0.0;
    SmokeStep = 0;
    UE_LOG(LogBTBBuild, Display, TEXT("BTBBuildSmoke: armed, report %s"), *SmokeOutputPath);
}

void ABTBBuildGameMode::RecordSmokeStep(const FString& Step)
{
    SmokeSteps.Add(Step);
    UE_LOG(LogBTBBuild, Display, TEXT("BTBBuildSmoke: %s"), *Step);
}

void ABTBBuildGameMode::TickSmoke()
{
    if (!Workshop.IsValid() || !IsValid(Stage) || !Workshop->HasSession())
    {
        return;
    }
    double Now = GetWorld()->GetTimeSeconds();
    if (SmokeStartedAt <= 0.0)
    {
        SmokeStartedAt = Now;
        SmokeStepStartedAt = Now;
    }
    if (bAwaitingScreenshot)
    {
        if (Now >= ScreenshotAt)
        {
            FinishSmoke(true, FString());
        }
        return;
    }
    if (Now - SmokeStepStartedAt < 0.1)
    {
        return;
    }
    SmokeStepStartedAt = Now;

    FString Error;
    ABTBBuildPlayerController* Controller = Cast<ABTBBuildPlayerController>(GetWorld()->GetFirstPlayerController());
    UBTBBuildWidget* Widget = Controller ? Controller->GetBuildWidget() : nullptr;
    const FVector Down(0.0f, 0.0f, -1.0f);
    Workshop->SetCameraLocation(FVector(0.0f, 0.0f, 500.0f));

    switch (SmokeStep)
    {
    case 0:
        if (!Controller || !Widget)
        {
            if (Now - SmokeStartedAt > 15.0)
            {
                FinishSmoke(false, TEXT("The build controller or widget was not created."));
            }
            return;
        }
        if (!IsReady())
        {
            FinishSmoke(false, TEXT("The workshop did not become ready."));
            return;
        }
        RecordSmokeStep(TEXT("ready"));
        break;

    case 1:
    {
        const BTB::Design::FDesignPartDefinition* Cockpit = FindWorkshopPart(*Workshop, TEXT("Cockpit.prefab"));
        const BTB::Design::FDesignPartDefinition* Small = FindWorkshopPart(*Workshop, TEXT("1x1x1.prefab"));
        if (!Cockpit || !Small)
        {
            FinishSmoke(false, TEXT("The part catalog is missing the cockpit or 1x1x1 part."));
            return;
        }
        if (!Workshop->NewTarget(BTB::Build::EBuildTargetKind::PlayerDesign, TEXT("Smoke Design"), Error))
        {
            FinishSmoke(false, Error);
            return;
        }
        if (!Workshop->SetPendingPart(Cockpit->Id, Error) ||
            !Workshop->PlacePreview(FVector(0.0f, 0.0f, 1000.0f), Down, Error))
        {
            FinishSmoke(false, Error);
            return;
        }
        if (!Workshop->SetPendingPart(Small->Id, Error) ||
            !Workshop->PlacePreview(FVector(300.0f, 0.0f, 1000.0f), Down, Error))
        {
            FinishSmoke(false, Error);
            return;
        }
        PlayerBlocks = Workshop->GetSession().GetBlockCount();
        RecordSmokeStep(FString::Printf(TEXT("player design: %d blocks"), PlayerBlocks));
        break;
    }

    case 2:
        if (!Workshop->Undo(Error) || !Workshop->Redo(Error))
        {
            FinishSmoke(false, Error);
            return;
        }
        if (!Workshop->SaveCurrent(Error))
        {
            FinishSmoke(false, Error);
            return;
        }
        {
            BTB::Design::FDesignDocument Document;
            bSaveRoundTrip = Workshop->GetLibrary().Load(Workshop->GetTargetKind(), Workshop->GetCurrentName(),
                Workshop->GetCatalog(), Document, Error) &&
                Document.Parts.Num() == PlayerBlocks;
        }
        if (!bSaveRoundTrip)
        {
            FinishSmoke(false, Error.IsEmpty() ? TEXT("The saved design did not round-trip.") : Error);
            return;
        }
        RecordSmokeStep(TEXT("undo/redo and save round-trip"));
        break;

    case 3:
    {
        const BTB::Design::FDesignPartDefinition* Large = FindWorkshopPart(*Workshop, TEXT("2x2x2.prefab"));
        if (!Large || !Workshop->NewTarget(BTB::Build::EBuildTargetKind::EnemyDesign, TEXT("Smoke Enemy"), Error) ||
            !Workshop->SetPendingPart(Large->Id, Error) ||
            !Workshop->PlacePreview(FVector(0.0f, 0.0f, 1000.0f), Down, Error))
        {
            FinishSmoke(false, Error.IsEmpty() ? TEXT("The enemy target failed.") : Error);
            return;
        }
        EnemyBlocks = Workshop->GetSession().GetBlockCount();
        RecordSmokeStep(FString::Printf(TEXT("enemy design: %d blocks"), EnemyBlocks));
        break;
    }

    case 4:
    {
        const BTB::Design::FDesignPartDefinition* Cockpit = FindWorkshopPart(*Workshop, TEXT("Cockpit.prefab"));
        const BTB::Design::FDesignPartDefinition* Small = FindWorkshopPart(*Workshop, TEXT("1x1x1.prefab"));
        if (!Cockpit || !Small ||
            !Workshop->NewTarget(BTB::Build::EBuildTargetKind::BuildingDesign, TEXT("Smoke Wall"), Error))
        {
            FinishSmoke(false, Error.IsEmpty() ? TEXT("The building target failed.") : Error);
            return;
        }
        Workshop->SetPendingPart(Cockpit->Id, Error);
        FString CockpitError;
        bCockpitRejected = !Workshop->PlacePreview(FVector(0.0f, 0.0f, 1000.0f), Down, CockpitError) &&
            CockpitError.Contains(TEXT("ground support"));
        if (!bCockpitRejected)
        {
            FinishSmoke(false, TEXT("The building target accepted a cockpit."));
            return;
        }
        if (!Workshop->SetPendingPart(Small->Id, Error) ||
            !Workshop->PlacePreview(FVector(0.0f, 0.0f, 1000.0f), Down, Error))
        {
            FinishSmoke(false, Error);
            return;
        }
        BuildingBlocks = Workshop->GetSession().GetBlockCount();
        RecordSmokeStep(FString::Printf(TEXT("building design: %d blocks, cockpit rejected"), BuildingBlocks));
        break;
    }

    case 5:
    {
        const BTB::Design::FDesignPartDefinition* Small = FindWorkshopPart(*Workshop, TEXT("1x1x1.prefab"));
        if (!Small || !Workshop->NewTarget(BTB::Build::EBuildTargetKind::BaseDesign, TEXT("Smoke Fort"), Error) ||
            !Workshop->SetPendingPart(Small->Id, Error) ||
            !Workshop->PlacePreview(FVector(0.0f, 0.0f, 1000.0f), Down, Error))
        {
            FinishSmoke(false, Error.IsEmpty() ? TEXT("The base target failed.") : Error);
            return;
        }
        BaseBlocks = Workshop->GetSession().GetBlockCount();
        RecordSmokeStep(FString::Printf(TEXT("base design: %d blocks"), BaseBlocks));
        break;
    }

    case 6:
    {
        const BTB::Design::FDesignPartDefinition* Small = FindWorkshopPart(*Workshop, TEXT("1x1x1.prefab"));
        if (!Workshop->SwitchTarget(BTB::Build::EBuildTargetKind::PlayerDesign, TEXT("Smoke Design"), Error) ||
            !Small || !Workshop->SetPendingPart(Small->Id, Error))
        {
            FinishSmoke(false, Error.IsEmpty() ? TEXT("The player target did not reload.") : Error);
            return;
        }
        Stage->FocusCameraOnConstruct(GetWorld()->GetFirstPlayerController()
            ? GetWorld()->GetFirstPlayerController()->GetPawn()
            : nullptr);
        if (Controller)
        {
            // Put the cursor over the construct so the ghost appears in the acceptance screenshot.
            Controller->SetMouseLocation(640, 360);
        }
        BTB::Build::FBuildPreviewResult Preview;
        if (!Workshop->PreviewAt(FVector(500.0f, 0.0f, 1000.0f), Down, Preview))
        {
            FinishSmoke(false, Preview.Reason.IsEmpty() ? TEXT("The ghost preview was invalid.") : Preview.Reason);
            return;
        }
        Stage->SetGhost(Preview);
        // The presentation path still reports the action and plays its sound, but per-operation world
        // VFX are disabled; the smoke locks that contract with an exact zero.
        Stage->PlayBuildFeedback(BTB::Build::EBuildAction::Placed, INDEX_NONE);
        RenderedBlocks = Stage->GetRenderedBlockCount();
        FeedbackEffects = Stage->GetFeedbackEffectCount();
        FeedbackSounds = Stage->GetFeedbackSoundCount();
        LastFeedback = Stage->GetLastFeedback();
        if (!Preview.bValid || RenderedBlocks != Workshop->GetSession().GetBlockCount() || FeedbackEffects != 0)
        {
            FinishSmoke(false, FString::Printf(
                TEXT("Presentation mismatch: preview=%d rendered=%d expected=%d effects=%d"),
                Preview.bValid ? 1 : 0, RenderedBlocks, Workshop->GetSession().GetBlockCount(), FeedbackEffects));
            return;
        }
        RecordSmokeStep(FString::Printf(TEXT("ghost + presentation: rendered %d, effects %d, sounds %d"),
            RenderedBlocks, FeedbackEffects, FeedbackSounds));
        break;
    }

    case 7:
        if (!Widget)
        {
            FinishSmoke(false, TEXT("The build widget disappeared."));
            return;
        }
        UiTargetLabel = Widget->GetTargetLabel();
        bUiVerified = UiTargetLabel.Contains(TEXT("Smoke Design")) && UiTargetLabel.Contains(TEXT("Design"));
        Stage->ToggleDebugDraw();
        bDebugToggled = !Stage->IsDebugDrawEnabled();
        Stage->ToggleDebugDraw();
        if (!bUiVerified || !bDebugToggled)
        {
            FinishSmoke(false, FString::Printf(TEXT("UI/debug verification failed: '%s'"), *UiTargetLabel));
            return;
        }
        RecordSmokeStep(FString::Printf(TEXT("UI: '%s', debug toggle %s"), *UiTargetLabel,
            bDebugToggled ? TEXT("ok") : TEXT("failed")));
        if (!SmokeScreenshotPath.IsEmpty())
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("BTBBuildCaptureDiagnostics")))
            {
                Widget->ToggleDiagnosticPanel();
                for (int32 Index = 0; Index < static_cast<int32>(EBTBWorkshopDiagnostic::Count); ++Index)
                {
                    Stage->SetDiagnosticEnabled(Index, true);
                }
                Widget->Refresh();
            }
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(SmokeScreenshotPath), true);
            FScreenshotRequest::RequestScreenshot(SmokeScreenshotPath, true, false);
            bAwaitingScreenshot = true;
            ScreenshotAt = Now + 1.5;
            RecordSmokeStep(FString::Printf(TEXT("screenshot: %s"), *SmokeScreenshotPath));
        }
        break;

    default:
        FinishSmoke(true, FString());
        return;
    }
    ++SmokeStep;
}

void ABTBBuildGameMode::FinishSmoke(bool bPassed, const FString& Error)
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
    Report->SetStringField(TEXT("target"), Workshop.IsValid() ? Workshop->GetCurrentName() : FString());
    Report->SetNumberField(TEXT("playerBlocks"), PlayerBlocks);
    Report->SetNumberField(TEXT("enemyBlocks"), EnemyBlocks);
    Report->SetNumberField(TEXT("buildingBlocks"), BuildingBlocks);
    Report->SetNumberField(TEXT("baseBlocks"), BaseBlocks);
    Report->SetBoolField(TEXT("cockpitRejected"), bCockpitRejected);
    Report->SetBoolField(TEXT("saveRoundTrip"), bSaveRoundTrip);
    Report->SetBoolField(TEXT("uiVerified"), bUiVerified);
    Report->SetBoolField(TEXT("debugToggled"), bDebugToggled);
    Report->SetNumberField(TEXT("renderedBlocks"), RenderedBlocks);
    Report->SetNumberField(TEXT("feedbackEffects"), FeedbackEffects);
    Report->SetNumberField(TEXT("feedbackSounds"), FeedbackSounds);
    Report->SetStringField(TEXT("lastFeedback"), LastFeedback);
    Report->SetStringField(TEXT("uiTargetLabel"), UiTargetLabel);
    Report->SetNumberField(TEXT("elapsedSeconds"), SmokeStartedAt > 0.0 && GetWorld()
        ? GetWorld()->GetTimeSeconds() - SmokeStartedAt
        : 0.0);
    Report->SetNumberField(TEXT("targetsVisited"), SmokeSteps.Num());
    TArray<TSharedPtr<FJsonValue>> Steps;
    for (const FString& Step : SmokeSteps)
    {
        Steps.Add(MakeShared<FJsonValueString>(Step));
    }
    Report->SetArrayField(TEXT("steps"), Steps);

    FString Json;
    const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
    FJsonSerializer::Serialize(Report.ToSharedRef(), Writer);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(SmokeOutputPath), true);
    const bool bSaved = FFileHelper::SaveStringToFile(Json, *SmokeOutputPath);
    UE_LOG(LogBTBBuild, Display, TEXT("BTBBuildSmoke: %s | %s | %s"),
        bPassed && bSaved ? TEXT("PASS") : TEXT("FAIL"), *SmokeOutputPath, *Error);
    FPlatformMisc::RequestExitWithStatus(false, bPassed && bSaved ? 0 : 1);
}
