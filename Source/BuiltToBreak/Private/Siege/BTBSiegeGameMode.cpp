// Binds the authored siege stage, camera and player commands, and drives the runtime smoke.
#include "Siege/BTBSiegeGameMode.h"
#include "Gameplay/Input/BTBShortcuts.h"

#include "Design/Parts/PartCatalog.h"
#include "Gameplay/Tests/StructureBlastSmoke.h"
#include "Siege/BTBSiegeInput.h"
#include "Siege/BTBSiegePlayerController.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Design/DesignStore.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"


#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Siege/UI/BTBSiegeHUD.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/BTBStructureActor.h"

namespace
{
FString PhaseName(BTB::Siege::EPhase Phase)
{
    switch (Phase)
    {
    case BTB::Siege::EPhase::Deployment:
        return TEXT("Deployment");
    case BTB::Siege::EPhase::Battle:
        return TEXT("Battle");
    case BTB::Siege::EPhase::Intermission:
        return TEXT("Intermission");
    case BTB::Siege::EPhase::Defeat:
        return TEXT("Defeat");
    case BTB::Siege::EPhase::Returning:
        return TEXT("Returning");
    default:
        return TEXT("Unknown");
    }
}
}

ABTBSiegeGameMode::ABTBSiegeGameMode()
{
    DefaultPawnClass = nullptr;
    PlayerControllerClass = ABTBSiegePlayerController::StaticClass();
    HUDClass = ABTBSiegeHUD::StaticClass();
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ABTBSiegeGameMode::StartPlay()
{
    Super::StartPlay();
    const bool bSiegeSmoke = FParse::Param(FCommandLine::Get(), TEXT("BTBSiegeSmoke"));
    bSalvageSmoke = FParse::Param(FCommandLine::Get(), TEXT("BTBSalvageSmoke"));
    const bool bStructureBlastSmoke = FParse::Param(FCommandLine::Get(), TEXT("BTBStructureBlastSmoke"));
    bSmoke = bSiegeSmoke || bSalvageSmoke || bStructureBlastSmoke;
    bLiveCombatSmoke = bSiegeSmoke && FParse::Param(FCommandLine::Get(), TEXT("BTBSiegeLiveCombat"));
    for (TActorIterator<ABTBSiegeStage> It(GetWorld()); It; ++It)
    {
        if (Stage)
        {
            CommandStatus = TEXT("Place exactly one siege stage in the map.");
            Stage = nullptr;
            break;
        }
        Stage = *It;
    }
    if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
    {
        if (auto* SiegePC = Cast<ABTBSiegePlayerController>(Controller))
        {
            SiegePC->GetPlayerCamera().SetPointerAvailable(*SiegePC, true, true);
        }
        for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
        {
            if (It->ActorHasTag(TEXT("SiegeOverview")))
            {
                Controller->SetViewTarget(*It);
                break;
            }
        }
    }

    if (bSmoke)
    {
        // The smoke drives waves explicitly so each phase is observable before the next transition.
        OutputPath = FPaths::ProjectSavedDir() /
            (bSalvageSmoke ? TEXT("BTBSiege/salvage-smoke.json") : TEXT("BTBSiege/siege-smoke.json"));
        FString Override;
        const TCHAR* ReportParam = bSalvageSmoke ? TEXT("SalvageReport=") : TEXT("SiegeReport=");
        if (FParse::Value(FCommandLine::Get(), ReportParam, Override) && !Override.IsEmpty())
        {
            OutputPath = FPaths::ConvertRelativePathToFull(Override);
        }
        FParse::Value(FCommandLine::Get(), TEXT("SiegeScreenshot="), ScreenshotPath);
        FParse::Value(FCommandLine::Get(), TEXT("SiegeCombatScreenshot="), CombatScreenshotPath);
        FParse::Value(FCommandLine::Get(), TEXT("SiegeFocusScreenshot="), FocusScreenshotPath);
        FParse::Value(FCommandLine::Get(), TEXT("SiegeClearScreenshot="), ClearScreenshotPath);
        FParse::Value(FCommandLine::Get(), TEXT("SiegeDefeatScreenshot="), DefeatScreenshotPath);
    }

    if (!Stage)
    {
        CommandStatus = TEXT("The map requires exactly one siege stage.");
        if (bSmoke)
        {
            FinishSmoke(false, CommandStatus);
        }
        return;
    }
    // Smoke and screenshot runs can point the stage at one of the bundled Base examples without
    // editing the map. The regular menu -> Siege flow sets the same field from the selected Base.
    FString BaseOverride;
    if (FParse::Value(FCommandLine::Get(), TEXT("SiegeBase="), BaseOverride) && !BaseOverride.IsEmpty())
    {
        Stage->BaseDesignFile.FilePath = BaseOverride;
    }
    if (bSmoke)
    {
        Stage->bAutoAdvanceWaves = false;
        Stage->WaveWeatherChance = 0.0f;
        Stage->SetWaveTimingForTest(1.0f, 1.0f);
        // The scripted kill fixture must not lose the base before both defenders clear the hangar.
        Stage->BaseWeaponDamage = 0.0f;
        // Keep the scripted economy fixture free of one-coin dock/refit drift.
        Stage->BaseRepairCoinsPerHealth = 0.0f;
        Stage->SetRecoveryDockAssistEnabled(true);
        // The economy/return smoke needs deterministic attacker survival until the scripted kill.
        // A live-combat screenshot run keeps turret fire on and uses the combat branch below.
        Stage->SetShipCombatEnabled(!CombatScreenshotPath.IsEmpty());
        if (bSalvageSmoke)
        {
            Stage->DefenderDesignFile.FilePath = TEXT("Docs/Migration/Fixtures/SalvageFinch.design.json");
            Stage->SetSalvageEnabled(true);
            Stage->SalvageSpecialPartChanceOverride = 0.0f;
            Stage->SalvageReturnGraceSeconds = 3.0f;
            const FString Source = FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/SalvageFinch.design.json");
            ReturnDesignPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() /
                TEXT("BTBSiege/salvage-return.design.json"));
            FString DesignText;
            if (!FFileHelper::LoadFileToString(DesignText, *Source) ||
                !FFileHelper::SaveStringToFile(DesignText, *ReturnDesignPath,
                    FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            {
                FinishSmoke(false, TEXT("Could not stage the salvage return design."));
                return;
            }
            Stage->SetReturnDesignPath(ReturnDesignPath);
        }
    }
    if (!Stage->InitializeStage(CommandStatus))
    {
        if (bSmoke)
        {
            FinishSmoke(false, CommandStatus);
        }
        return;
    }
    SmokeStartedAt = GetWorld()->GetTimeSeconds();
    StepStartedAt = SmokeStartedAt;

    if (bStructureBlastSmoke)
    {
        SetActorTickEnabled(false);
        for (TActorIterator<ABTBStructureActor> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner() == Stage && It->GetCoreComponent())
            {
                BTB::Tests::RunStructureBlastSmoke(**It,
                    [this](bool bPassed, const FString& Error) { FinishSmoke(bPassed, Error); });
                return;
            }
        }
        FinishSmoke(false, TEXT("No deployed Siege base was found."));
        return;
    }

    if (!bSmoke)
    {
        return;
    }

    UE_LOG(LogTemp, Display, TEXT("BTBSiegeSmoke: stage ready (hangars=%d, usable=%d)"),
        Stage->GetHangarCount(), Stage->GetUsableHangarCount());
}

void ABTBSiegeGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bSmoke && !bFinished)
    {
        if (bSalvageSmoke)
        {
            RunSalvageSmoke();
        }
        else
        {
            RunSmoke();
        }
    }
    else if (!bSmoke)
    {
        ReadPlayerCommands();
    }
}

void ABTBSiegeGameMode::RunSmoke()
{
    if (!IsValid(Stage))
    {
        FinishSmoke(false, TEXT("The siege stage disappeared."));
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    // Heavy hulls need roughly a minute to clear the V4 40 m hangars and the 14 m station climb; the
    // wave, return and defeat steps still finish well inside this outer window.
    if (Now - SmokeStartedAt > 240.0)
    {
        FinishSmoke(false, FString::Printf(TEXT("Smoke timed out in step %d."), Step));
        return;
    }

    const BTB::Siege::FSiegeMatch& Match = Stage->GetMatch();
    const bool bCapturePlayerKill = FParse::Param(FCommandLine::Get(), TEXT("BTBSiegeCapturePlayerKill"));
    FString Error;
    if (!CombatScreenshotPath.IsEmpty() && (bCapturePlayerKill ? Stage->GetPlayerKillCount() > 0
        : Stage->GetCockpitBurstCount() > 0))
    {
        if (CombatScreenshotAt < 0.0)
        {
            // Allow the line batch to reach the render thread before capturing the burst.
            CombatScreenshotAt = Now + 0.10;
        }
        if (Now >= CombatScreenshotAt)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(CombatScreenshotPath), true, false);
            CombatScreenshotPath.Reset();
        }
    }
    switch (Step)
    {
    case 0:
    {
        const int32 HangarCount = Stage->GetHangarCount();
        UsableHangarsBeforeDeploy = Stage->GetUsableHangarCount();
        if (HangarCount < 2 || UsableHangarsBeforeDeploy < 2)
        {
            FinishSmoke(false, FString::Printf(TEXT("Expected at least two Finch-capable hangars, found %d/%d."),
                UsableHangarsBeforeDeploy, HangarCount));
            return;
        }
        // Legacy Meridian keeps its two lift bays: verify they still reject a Finch that does not fit.
        // The V4 base examples fit every bay, so there is no rejection case to probe.
        const bool bHasLiftBays = HangarCount == 4 && UsableHangarsBeforeDeploy == 2;

        if (!Stage->DeployDefender(INDEX_NONE, Error) || !Stage->DeployDefender(INDEX_NONE, Error))
        {
            FinishSmoke(false, FString::Printf(TEXT("Defender deployment failed: %s"), *Error));
            return;
        }
        if (Stage->GetDeployedCount() != 2)
        {
            FinishSmoke(false, TEXT("Deployment did not place two defenders."));
            return;
        }

        CoinsAfterDeploy = Match.GetCoins();
        if (CoinsAfterDeploy != static_cast<int64>(Stage->StartingCoins) - 2 * Stage->GetDefenderPrice())
        {
            FinishSmoke(false, FString::Printf(TEXT("Unexpected coins after deployment: %lld."), CoinsAfterDeploy));
            return;
        }

        const int64 BeforeReject = Match.GetCoins();
        FString RejectReason;
        if (bHasLiftBays && Stage->DeployDefender(1, RejectReason))
        {
            FinishSmoke(false, TEXT("A lift bay accepted a Finch that does not fit."));
            return;
        }
        if (bHasLiftBays && Match.GetCoins() != BeforeReject)
        {
            FinishSmoke(false, TEXT("A rejected deployment changed the coin balance."));
            return;
        }
        if (bHasLiftBays && !RejectReason.Contains(TEXT("clear size")))
        {
            FinishSmoke(false, FString::Printf(TEXT("Unexpected rejection reason: %s"), *RejectReason));
            return;
        }

        if (!Stage->BeginWave(Error))
        {
            FinishSmoke(false, FString::Printf(TEXT("Wave one failed to start: %s"), *Error));
            return;
        }
        if (Match.GetPhase() != BTB::Siege::EPhase::Battle || Match.GetWave() != 1)
        {
            FinishSmoke(false, TEXT("Wave one did not enter battle."));
            return;
        }
        // Keep the short fixture deterministic: place the two defenders on their launch stations
        // instead of waiting for the heavy hulls to crawl through the 40 m V4 hangar corridors.
        Stage->ForceLaunchForSmoke();
        Step = 1;
        StepStartedAt = Now;
        break;
    }
    case 1:
    {
        if (!ScreenshotPath.IsEmpty() && Stage->GetLaunchedCount() == 2)
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("BTBCaptureStructureStatus")))
            {
                if (StructureScreenshotAt < 0.0)
                {
                    if (auto* HUD = GetWorld()->GetFirstPlayerController()->GetHUD<ABTBSiegeHUD>())
                    {
                        HUD->ToggleDiagnostics();
                        HUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 4));
                    }
                    for (TActorIterator<ABTBStructureActor> It(GetWorld()); It; ++It)
                    {
                        if (It->GetOwner() == Stage && It->GetModuleCount() > 0)
                        {
                            // Use an exposed module so the terrain cannot mask the readout.
                            FVector Highest = It->GetActorLocation();
                            for (int32 Index = 0; Index < It->GetModuleCount(); ++Index)
                            {
                                FVector Position;
                                bool bDamaged;
                                bool bDisconnected;
                                if (It->GetLiveModuleCondition(Index, false, Position, bDamaged, bDisconnected) &&
                                    Position.Z > Highest.Z)
                                {
                                    Highest = Position;
                                }
                            }
                            It->ApplyModuleBlast(Highest, 35.0, 4.0);
                            break;
                        }
                    }
                    StructureScreenshotAt = Now + 0.35;
                }
                if (Now < StructureScreenshotAt)
                {
                    return;
                }
            }
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(ScreenshotPath), true, false);
            ScreenshotPath.Reset();
        }
        else if (!FocusScreenshotPath.IsEmpty() && Stage->GetLaunchedCount() == 2)
        {
            if (FocusScreenshotAt < 0.0)
            {
                auto* Controller = GetWorld()->GetFirstPlayerController();
                Stage->CycleSpectatorTarget(*Controller);
                if (FParse::Param(FCommandLine::Get(), TEXT("BTBSiegeCaptureLamps")))
                {
                    if (auto* Ship = Cast<ABTBVehicle>(Controller->GetViewTarget()))
                    {
                        Ship->SetCameraOrbit(43.0f, -36.0f, 2300.0f);
                    }
                }
                if (FParse::Param(FCommandLine::Get(), TEXT("BTBSiegeCaptureJets")))
                {
                    if (auto* Ship = Cast<ABTBVehicle>(Controller->GetViewTarget()))
                    {
                        Ship->SetCameraOrbit(34.0f, 21.0f, 3100.0f);
                    }
                }
                if (bCapturePlayerKill)
                {
                    auto* Ship = Cast<ABTBVehicle>(Controller->GetViewTarget());
                    const double ClickAt = GetWorld()->GetRealTimeSeconds();
                    Stage->RegisterHullClick(*Controller, Ship, ClickAt);
                    Stage->RegisterHullClick(*Controller, Ship, ClickAt + 0.1);
                    if (!Stage->GetPilotedShip())
                    {
                        FinishSmoke(false, TEXT("Could not take over the focused defender for the player kill capture."));
                        return;
                    }
                }
                if (FParse::Param(FCommandLine::Get(), TEXT("BTBSiegeCapturePropulsion")))
                {
                    if (auto* SiegeHUD = GetWorld()->GetFirstPlayerController()->GetHUD<ABTBSiegeHUD>())
                    {
                        SiegeHUD->TogglePropulsion();
                    }
                }
                else if (FParse::Param(FCommandLine::Get(), TEXT("BTBSiegeCaptureDiagnostics")))
                {
                    if (auto* SiegeHUD = GetWorld()->GetFirstPlayerController()->GetHUD<ABTBSiegeHUD>())
                    {
                        SiegeHUD->NotifyHitBoxClick(TEXT("SiegeDiagnostics"));
                        SiegeHUD->NotifyHitBoxClick(TEXT("SiegeDiagnosticsTeam"));
                        SiegeHUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 1));
                        SiegeHUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 2));
                        SiegeHUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 5));
                        SiegeHUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 6));
                        if (FParse::Param(FCommandLine::Get(), TEXT("BTBSiegeCapturePartStatus")))
                        {
                            auto* Ship = Cast<ABTBVehicle>(Controller->GetViewTarget());
                            const auto* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
                            if (!Ship || !Sim)
                            {
                                FinishSmoke(false, TEXT("Could not stage the part status capture."));
                                return;
                            }
                            DiagnosticCaptureShip = Ship;
                            // Use the regular combat and power APIs, so the HUD reads the same data as in play.
                            Ship->ApplyWeaponHit(Ship->GetCockpitLocation(), 15.0f, GetWorld()->GetTimeSeconds());
                            if (!FParse::Param(FCommandLine::Get(), TEXT("BTBSiegeCaptureLamps")))
                            {
                                Ship->SetCameraOrbit(34.0f, 21.0f, 2600.0f);
                            }
                            const auto Nodes = Sim->GetPowerNodes(Ship->GetUnit());
                            for (int32 Index = 0; Index < Nodes.Num(); ++Index)
                            {
                                if (Nodes[Index].Role == BTB::Power::EPowerRole::Generator && Nodes[Index].bEnabled &&
                                    Ship->SetPowerNodeEnabled(Index, false))
                                {
                                    DiagnosticCaptureGenerators.Add(Index);
                                }
                            }
                            SiegeHUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 1));
                            SiegeHUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 2));
                            SiegeHUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 4));
                            SiegeHUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 6));
                        }
                    }
                }
                FocusScreenshotAt = Now + 0.20;
            }
            else if (Now >= FocusScreenshotAt && !FScreenshotRequest::IsScreenshotRequested())
            {
                FScreenshotRequest::RequestScreenshot(FocusScreenshotPath, true, false);
                FocusScreenshotPath.Reset();
            }
        }
        else if (FocusScreenshotAt >= 0.0 && !FScreenshotRequest::IsScreenshotRequested())
        {
            if (auto* Ship = DiagnosticCaptureShip.Get())
            {
                for (const int32 Index : DiagnosticCaptureGenerators)
                {
                    Ship->SetPowerNodeEnabled(Index, true);
                }
            }
            DiagnosticCaptureShip.Reset();
            DiagnosticCaptureGenerators.Reset();
            if (auto* SiegeHUD = GetWorld()->GetFirstPlayerController()->GetHUD<ABTBSiegeHUD>();
                SiegeHUD && SiegeHUD->AreToolsOpen())
            {
                SiegeHUD->NotifyHitBoxClick(TEXT("SiegeDiagnosticsClear"));
                SiegeHUD->CloseTools();
            }
            FocusScreenshotAt = -1.0;
        }
        if (bLiveCombatSmoke)
        {
            if (Stage->GetSpawnedAttackerTotal() == 2 && Stage->GetLaunchedCount() == 2 &&
                Match.GetPhase() == BTB::Siege::EPhase::Returning)
            {
                if (bCapturePlayerKill && Stage->GetPlayerKillCount() == 0)
                {
                    FinishSmoke(false, TEXT("No lethal hit was credited to the piloted defender."));
                    return;
                }
                if (Stage->GetDefenderHitCount() <= 0 || Stage->GetCockpitBurstCount() != 2 ||
                    Stage->GetReleasedWreckCount() < 2)
                {
                    FinishSmoke(false, TEXT("Live combat did not produce weapon hits, cockpit bursts and wreck bodies."));
                    return;
                }
                SpawnedBeforeKill = 2;
                DestroyedAttackers = 2;
                Step = 2;
                StepStartedAt = Now;
            }
        }
        else if (Stage->GetSpawnedAttackerTotal() >= 2 && Stage->GetLaunchedCount() == 2)
        {
            // Give the hover controller a moment to settle the ships at the approach height before
            // the scripted kill flips the phase to Returning.
            if (LaunchSettledAt < 0.0)
            {
                LaunchSettledAt = Now;
            }
            if (Now - LaunchSettledAt < 5.0)
            {
                break;
            }
            // Defenders now fight back as soon as they clear the hangar, so some of the first wave
            // may already be dead by the time the launch completes. Resolve whatever is left and
            // count both paths as the two-attacker kill fixture.
            SpawnedBeforeKill = Stage->GetSpawnedAttackerTotal();
            const int32 AliveBeforeKill = Stage->GetAliveAttackerCount();
            DestroyedAttackers = Stage->DestroyAttackers();
            const int32 AlreadyResolved = FMath::Max(0, SpawnedBeforeKill - AliveBeforeKill);
            if (DestroyedAttackers + AlreadyResolved < 2)
            {
                FinishSmoke(false, FString::Printf(TEXT("Only %d attackers could be destroyed (alive %d)."),
                    DestroyedAttackers, AliveBeforeKill));
                return;
            }
            Step = 2;
            StepStartedAt = Now;
        }
        // Heavy V4 hulls clear 40 m-deep hangar corridors and the 14 m station climb at their own
        // powered-guidance pace; give the two-defender fixture enough time to finish both launches.
        else if (Now - StepStartedAt > 180.0)
        {
            FinishSmoke(false, FString::Printf(TEXT("Wave one spawned %d attackers (alive %d, launched %d, docked %d)."),
                Stage->GetSpawnedAttackerTotal(), Stage->GetAliveAttackerCount(), Stage->GetLaunchedCount(),
                Stage->GetDockedCount()));
        }
        break;
    }
    case 2:
    {
        const BTB::Siege::EPhase Phase = Match.GetPhase();
        if (Phase == BTB::Siege::EPhase::Returning || Phase == BTB::Siege::EPhase::Intermission)
        {
            if (Stage->GetAliveAttackerCount() != 0)
            {
                FinishSmoke(false, TEXT("Attackers survived the kill resolution."));
                return;
            }
            if (Match.GetCoins() != CoinsAfterDeploy)
            {
                FinishSmoke(false, TEXT("Kill income was not deferred to the return."));
                return;
            }
            Step = 3;
            StepStartedAt = Now;
        }
        else if (Now - StepStartedAt > 10.0)
        {
            FinishSmoke(false, FString::Printf(TEXT("Wave one did not clear; phase %s."), *PhaseName(Phase)));
        }
        break;
    }
    case 3:
    {
        // Wait a beat so the CLEAR banner has reached full opacity and its punch has settled.
        if (!ClearScreenshotPath.IsEmpty() && Stage->GetWaveClearAge() >= 0.18 &&
            !FScreenshotRequest::IsScreenshotRequested())
        {
            FScreenshotRequest::RequestScreenshot(ClearScreenshotPath, true, false);
            ClearScreenshotPath.Reset();
            break;
        }
        if (Match.GetPhase() == BTB::Siege::EPhase::Intermission)
        {
            const int64 Expected = CoinsAfterDeploy + 2 * 120 + 350;
            if (Match.GetCoins() != Expected)
            {
                FinishSmoke(false, FString::Printf(TEXT("Settled coins %lld, expected %lld."),
                    Match.GetCoins(), Expected));
                return;
            }
            if (Stage->GetReturnSettlements() != 1 || Stage->GetDockedCount() != 2)
            {
                FinishSmoke(false, TEXT("The return did not settle exactly once."));
                return;
            }
            if (!Stage->BeginWave(Error))
            {
                FinishSmoke(false, FString::Printf(TEXT("Wave two failed to start: %s"), *Error));
                return;
            }
            if (Match.GetWave() != 2 || Match.GetPhase() != BTB::Siege::EPhase::Battle)
            {
                FinishSmoke(false, TEXT("Wave two did not enter battle."));
                return;
            }
            Stage->ApplyBaseDamage(Stage->GetBaseMaxHealth() * 2.0f);
            Step = 4;
            StepStartedAt = Now;
        }
        else if (Now - StepStartedAt > 25.0)
        {
            FinishSmoke(false, TEXT("The return did not settle within the window."));
        }
        break;
    }
    case 4:
    {
        if (Match.GetPhase() == BTB::Siege::EPhase::Defeat)
        {
            if (Stage->IsBaseAlive())
            {
                FinishSmoke(false, TEXT("Defeat was reported while the core still has health."));
                return;
            }
            if (Stage->GetAttackerCount() != 0)
            {
                FinishSmoke(false, TEXT("Defeat left attackers registered."));
                return;
            }
            if (!DefeatScreenshotPath.IsEmpty())
            {
                FScreenshotRequest::RequestScreenshot(DefeatScreenshotPath, true, false);
                DefeatScreenshotPath.Reset();
                StepStartedAt = Now;
                break;
            }
            if (FScreenshotRequest::IsScreenshotRequested() || Now - StepStartedAt < 0.20)
            {
                break;
            }
            FinishSmoke(true, FString());
        }
        else if (Now - StepStartedAt > 5.0)
        {
            FinishSmoke(false, FString::Printf(TEXT("The base did not report defeat; phase %s."),
                *PhaseName(Match.GetPhase())));
        }
        break;
    }
    default:
        break;
    }
}

void ABTBSiegeGameMode::RunSalvageSmoke()
{
    if (!IsValid(Stage))
    {
        FinishSmoke(false, TEXT("The siege stage disappeared."));
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - SmokeStartedAt > 180.0)
    {
        FinishSmoke(false, FString::Printf(TEXT("Salvage smoke timed out in step %d."), Step));
        return;
    }

    const BTB::Siege::FSiegeMatch& Match = Stage->GetMatch();
    FString Error;
    switch (Step)
    {
    case 0:
    {
        if (!Stage->DeployDefender(INDEX_NONE, Error) || !Stage->DeployDefender(INDEX_NONE, Error))
        {
            FinishSmoke(false, FString::Printf(TEXT("Defender deployment failed: %s"), *Error));
            return;
        }
        if (Stage->GetSalvageHoldCount() < 3 || Stage->GetSalvageBotCount() < 1)
        {
            FinishSmoke(false, FString::Printf(TEXT("Salvage modules were not initialized (holds %d, bots %d)."),
                Stage->GetSalvageHoldCount(), Stage->GetSalvageBotCount()));
            return;
        }
        CoinsAfterDeploy = Match.GetCoins();
        SalvageDropOrigin = Stage->GetSalvageDefenderLocation();
        if (CoinsAfterDeploy != static_cast<int64>(Stage->StartingCoins) - 2 * Stage->GetDefenderPrice())
        {
            FinishSmoke(false, FString::Printf(TEXT("Unexpected coins after deployment: %lld."), CoinsAfterDeploy));
            return;
        }
        if (!Stage->BeginWave(Error) || Match.GetPhase() != BTB::Siege::EPhase::Battle)
        {
            FinishSmoke(false, FString::Printf(TEXT("Wave one failed to start: %s"), *Error));
            return;
        }
        Step = 1;
        StepStartedAt = Now;
        break;
    }
    case 1:
    {
        if (Stage->GetSpawnedAttackerTotal() >= 2 && Stage->GetLaunchedCount() == 2)
        {
            SpawnedBeforeKill = Stage->GetSpawnedAttackerTotal();
            if (Stage->GetAliveAttackerCount() > 0)
            {
                Stage->TeleportAttackersForSalvageTest(Stage->GetActorLocation(), 3500.0f, 700.0f);
                DestroyedAttackers = Stage->DestroyAttackers();
            }
            else
            {
                DestroyedAttackers = SpawnedBeforeKill;
            }
            if (DestroyedAttackers < 1)
            {
                FinishSmoke(false, TEXT("No attacker could be destroyed for salvage."));
                return;
            }

            // The authored packets sit within the collector's 60 m range of the docked defender.
            Stage->SpawnSalvageDropForTest(SalvageDropOrigin + FVector(2500.0f, 0.0f, 700.0f), true);
            Stage->SpawnSalvageDropForTest(SalvageDropOrigin + FVector(2500.0f, 1500.0f, 700.0f), true);
            Step = 2;
            StepStartedAt = Now;
        }
        // Heavy V4 hulls clear 40 m-deep hangar corridors and the 14 m station climb at their own
        // powered-guidance pace; give the two-defender fixture enough time to finish both launches.
        else if (Now - StepStartedAt > 120.0)
        {
            FinishSmoke(false, FString::Printf(TEXT("Wave one spawned %d attackers and launched %d defenders."),
                Stage->GetSpawnedAttackerTotal(), Stage->GetLaunchedCount()));
        }
        break;
    }
    case 2:
    {
        if (!ScreenshotPath.IsEmpty() && Stage->GetSalvageDropCount() > 0)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(ScreenshotPath), true, false);
            ScreenshotPath.Reset();
        }
        if (Match.GetPhase() == BTB::Siege::EPhase::Returning || Match.GetPhase() == BTB::Siege::EPhase::Intermission)
        {
            Step = 3;
            StepStartedAt = Now;
        }
        else if (Now - StepStartedAt > 20.0)
        {
            FinishSmoke(false, FString::Printf(TEXT("The wave did not clear; phase %s."), *PhaseName(Match.GetPhase())));
        }
        break;
    }
    case 3:
    {
        if (Match.GetPhase() == BTB::Siege::EPhase::Intermission)
        {
            if (!Stage->WasReturnCargoSaved())
            {
                FinishSmoke(false, FString::Printf(TEXT("The return did not save cargo: %s"),
                    *Stage->GetReturnCargoFailure()));
                return;
            }
            if (Stage->GetReturnSettlements() != 1)
            {
                FinishSmoke(false, TEXT("The salvage return did not settle exactly once."));
                return;
            }
            if (Stage->GetSalvageStoredSpecialCount() < 2)
            {
                FinishSmoke(false, FString::Printf(TEXT("Collectors stored %d of 2 special parts."),
                    Stage->GetSalvageStoredSpecialCount()));
                return;
            }
            if (Stage->GetSalvageDeliveries() < 1)
            {
                FinishSmoke(false, TEXT("No collection bot delivered a packet."));
                return;
            }

            BTB::Design::FDesignCatalog Catalog;
            BTB::Design::FDesignDocument Saved;
            if (!BTB::Design::LoadPartCatalog(Catalog, Error) ||
                !BTB::Design::FDesignStore::Load(ReturnDesignPath, Catalog, Saved, Error))
            {
                FinishSmoke(false, FString::Printf(TEXT("Could not read the returned design: %s"), *Error));
                return;
            }
            int32 SavedSpecial = 0;
            for (const BTB::Design::FDesignPart& Part : Saved.Parts)
            {
                if (!Part.Cargo.IsSet())
                {
                    continue;
                }
                for (const BTB::Salvage::FCargoItem& Item : Part.Cargo.GetValue())
                {
                    if (Item.Kind == BTB::Salvage::ECargoKind::SpecialPart)
                    {
                        SavedSpecial += Item.Amount;
                    }
                }
            }
            if (SavedSpecial != Stage->GetSalvageStoredSpecialCount())
            {
                FinishSmoke(false, FString::Printf(TEXT("Saved %d special parts, live holds have %d."),
                    SavedSpecial, Stage->GetSalvageStoredSpecialCount()));
                return;
            }
            StoredSpecialAtReturn = SavedSpecial;
            Step = 4;
            StepStartedAt = Now;
        }
        else if (Now - StepStartedAt > 90.0)
        {
            FinishSmoke(false, FString::Printf(TEXT("The salvage return did not settle; stored %d special parts."),
                Stage->GetSalvageStoredSpecialCount()));
        }
        break;
    }
    case 4:
    {
        if (!Stage->SaveReturnCargoNow(true))
        {
            FinishSmoke(false, FString::Printf(TEXT("The second cargo write failed: %s"),
                *Stage->GetReturnCargoFailure()));
            return;
        }
        BTB::Design::FDesignCatalog Catalog;
        BTB::Design::FDesignDocument Saved;
        if (!BTB::Design::LoadPartCatalog(Catalog, Error) ||
            !BTB::Design::FDesignStore::Load(ReturnDesignPath, Catalog, Saved, Error))
        {
            FinishSmoke(false, FString::Printf(TEXT("Could not reread the returned design: %s"), *Error));
            return;
        }
        int32 SavedSpecial = 0;
        for (const BTB::Design::FDesignPart& Part : Saved.Parts)
        {
            if (!Part.Cargo.IsSet())
            {
                continue;
            }
            for (const BTB::Salvage::FCargoItem& Item : Part.Cargo.GetValue())
            {
                if (Item.Kind == BTB::Salvage::ECargoKind::SpecialPart)
                {
                    SavedSpecial += Item.Amount;
                }
            }
        }
        if (SavedSpecial != StoredSpecialAtReturn)
        {
            FinishSmoke(false, FString::Printf(TEXT("A second return doubled cargo: %d then %d."),
                StoredSpecialAtReturn, SavedSpecial));
            return;
        }
        FinishSmoke(true, FString());
        break;
    }
    default:
        break;
    }
}

void ABTBSiegeGameMode::FinishSmoke(bool bPassed, const FString& Error)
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
        const BTB::Siege::FSiegeMatch& Match = Stage->GetMatch();
        Report->SetNumberField(TEXT("hangars"), Stage->GetHangarCount());
        Report->SetBoolField(TEXT("liveCombat"), bLiveCombatSmoke);
        Report->SetNumberField(TEXT("usableHangarsBeforeDeploy"), UsableHangarsBeforeDeploy);
        Report->SetNumberField(TEXT("deployed"), Stage->GetDeployedCount());
        Report->SetNumberField(TEXT("docked"), Stage->GetDockedCount());
        Report->SetNumberField(TEXT("spawnedAttackers"), Stage->GetSpawnedAttackerTotal());
        Report->SetNumberField(TEXT("destroyedAttackers"), DestroyedAttackers);
        Report->SetNumberField(TEXT("defenderHits"), Stage->GetDefenderHitCount());
        Report->SetNumberField(TEXT("cockpitBursts"), Stage->GetCockpitBurstCount());
        Report->SetNumberField(TEXT("releasedWreckBodies"), Stage->GetReleasedWreckCount());
        Report->SetNumberField(TEXT("spawnedBeforeKill"), SpawnedBeforeKill);
        Report->SetNumberField(TEXT("wave"), Match.GetWave());
        Report->SetNumberField(TEXT("coins"), static_cast<double>(Match.GetCoins()));
        Report->SetNumberField(TEXT("coinsAfterDeploy"), static_cast<double>(CoinsAfterDeploy));
        Report->SetNumberField(TEXT("returnSettlements"), Stage->GetReturnSettlements());
        Report->SetNumberField(TEXT("baseHealth"), Stage->GetBaseHealth());
        Report->SetNumberField(TEXT("elapsedSeconds"), Stage->GetElapsedSeconds());
        Report->SetStringField(TEXT("phase"), PhaseName(Match.GetPhase()));
        Report->SetStringField(TEXT("status"), Stage->GetStatus());
        if (bSalvageSmoke)
        {
            Report->SetBoolField(TEXT("salvage"), true);
            Report->SetNumberField(TEXT("salvageHolds"), Stage->GetSalvageHoldCount());
            Report->SetNumberField(TEXT("salvageBots"), Stage->GetSalvageBotCount());
            Report->SetNumberField(TEXT("salvageDrops"), Stage->GetSalvageDropCount());
            Report->SetNumberField(TEXT("salvageSpecialStored"), Stage->GetSalvageStoredSpecialCount());
            Report->SetNumberField(TEXT("salvageCoinsStored"), Stage->GetSalvageStoredCoinCount());
            Report->SetNumberField(TEXT("salvageDeliveries"), Stage->GetSalvageDeliveries());
            Report->SetBoolField(TEXT("returnCargoSaved"), Stage->WasReturnCargoSaved());
            Report->SetStringField(TEXT("returnDesign"), ReturnDesignPath);
            Report->SetStringField(TEXT("returnCargoFailure"), Stage->GetReturnCargoFailure());
        }

        TArray<TSharedPtr<FJsonValue>> Milestones;
        for (const FString& Milestone : Stage->GetMilestones())
        {
            Milestones.Add(MakeShared<FJsonValueString>(Milestone));
        }
        Report->SetArrayField(TEXT("milestones"), Milestones);
    }

    FString Json;
    const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
    FJsonSerializer::Serialize(Report.ToSharedRef(), Writer);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputPath), true);
    const bool bSaved = FFileHelper::SaveStringToFile(Json, *OutputPath);
    UE_LOG(LogTemp, Display, TEXT("BTBSiegeSmoke: %s | %s | %s"),
        bPassed && bSaved ? TEXT("PASS") : TEXT("FAIL"), *OutputPath, *Error);
    FPlatformMisc::RequestExitWithStatus(false, bPassed && bSaved ? 0 : 1);
}

void ABTBSiegeGameMode::ReadPlayerCommands()
{
    APlayerController* Controller = GetWorld()->GetFirstPlayerController();
    if (!Controller || !Stage || !Stage->IsStageReady())
    {
        return;
    }
    if (Controller->WasInputKeyJustPressed(BTB::Keys::Primary(TEXT("IA_Restart"))) &&
        Stage->GetMatch().GetPhase() == BTB::Siege::EPhase::Defeat)
    {
        UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
        return;
    }
    if (auto* SiegePC = Cast<ABTBSiegePlayerController>(Controller))
    {
        ReadBTBSiegeActions(*SiegePC, *Stage, CommandStatus, SiegePC->GetPlayerCamera(), SiegePC->GetMouseSensitivity());
    }
}
