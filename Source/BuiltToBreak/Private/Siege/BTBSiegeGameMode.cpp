// Implements the siege host: gray-box environment, stage spawn and the staged smoke assertions.
#include "Siege/BTBSiegeGameMode.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Siege/BTBSiegeStage.h"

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
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ABTBSiegeGameMode::StartPlay()
{
    Super::StartPlay();
    bSmoke = FParse::Param(FCommandLine::Get(), TEXT("BTBSiegeSmoke"));
    BuildEnvironment();

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Stage = GetWorld()->SpawnActor<ABTBSiegeStage>(ABTBSiegeStage::StaticClass(), FVector::ZeroVector,
        FRotator::ZeroRotator, Params);
    if (!Stage)
    {
        if (bSmoke)
        {
            FinishSmoke(false, TEXT("Could not spawn the siege stage."));
        }
        return;
    }

    if (bSmoke)
    {
        // The smoke drives waves explicitly so each phase is observable before the next transition.
        Stage->bAutoAdvanceWaves = false;
        Stage->WaveSpawnDelaySeconds = 1.0f;
        Stage->SpawnIntervalSeconds = 1.0f;
        Stage->ReturnSettleSeconds = 2.0f;
        OutputPath = FPaths::ProjectSavedDir() / TEXT("BTBSiege/siege-smoke.json");
        FString Override;
        if (FParse::Value(FCommandLine::Get(), TEXT("SiegeReport="), Override) && !Override.IsEmpty())
        {
            OutputPath = FPaths::ConvertRelativePathToFull(Override);
        }
    }

    FString Error;
    if (!Stage->InitializeStage(Error))
    {
        if (bSmoke)
        {
            FinishSmoke(false, Error);
        }
        return;
    }

    SmokeStartedAt = GetWorld()->GetTimeSeconds();
    StepStartedAt = SmokeStartedAt;

    if (!bSmoke)
    {
        // Standalone demo: two defenders in the heavy bays and the first wave, with waves advancing automatically.
        FString DeployError;
        Stage->DeployDefender(INDEX_NONE, DeployError);
        Stage->DeployDefender(INDEX_NONE, DeployError);
        Stage->BeginWave(DeployError);
        return;
    }

    UE_LOG(LogTemp, Display, TEXT("BTBSiegeSmoke: stage ready (hangars=%d, usable=%d)"),
        Stage->GetHangarCount(), Stage->GetUsableHangarCount());
}

void ABTBSiegeGameMode::BuildEnvironment()
{
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube)
    {
        AStaticMeshActor* Floor = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, -50.0),
            FRotator::ZeroRotator);
        if (Floor)
        {
            Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
            Floor->GetStaticMeshComponent()->SetStaticMesh(Cube);
            Floor->SetActorScale3D(FVector(300.0, 300.0, 1.0));
        }
    }

    GetWorld()->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-55.0, -35.0, 0.0));
    ACameraActor* Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(0.0, -45000.0, 25000.0),
        (FVector(0.0, 0.0, 1000.0) - FVector(0.0, -45000.0, 25000.0)).Rotation());
    if (Camera)
    {
        Camera->GetCameraComponent()->SetFieldOfView(90.0f);
        if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
        {
            Controller->SetViewTarget(Camera);
        }
    }
}

void ABTBSiegeGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bSmoke && !bFinished)
    {
        RunSmoke();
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
    if (Now - SmokeStartedAt > 90.0)
    {
        FinishSmoke(false, FString::Printf(TEXT("Smoke timed out in step %d."), Step));
        return;
    }

    const BTB::Siege::FSiegeMatch& Match = Stage->GetMatch();
    FString Error;
    switch (Step)
    {
    case 0:
    {
        if (Stage->GetHangarCount() != 4)
        {
            FinishSmoke(false, TEXT("The base did not expose four hangars."));
            return;
        }
        if (Stage->GetUsableHangarCount() != 2)
        {
            FinishSmoke(false, FString::Printf(TEXT("Expected two Finch-capable hangars, found %d."),
                Stage->GetUsableHangarCount()));
            return;
        }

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
        // 3000 start minus two 95-block Finch hulls at 5 coins per block.
        if (CoinsAfterDeploy != 2050)
        {
            FinishSmoke(false, FString::Printf(TEXT("Unexpected coins after deployment: %lld."), CoinsAfterDeploy));
            return;
        }

        const int64 BeforeReject = Match.GetCoins();
        FString RejectReason;
        if (Stage->DeployDefender(1, RejectReason))
        {
            FinishSmoke(false, TEXT("A lift bay accepted a Finch that does not fit."));
            return;
        }
        if (Match.GetCoins() != BeforeReject)
        {
            FinishSmoke(false, TEXT("A rejected deployment changed the coin balance."));
            return;
        }
        if (!RejectReason.Contains(TEXT("clear size")))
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
        Step = 1;
        StepStartedAt = Now;
        break;
    }
    case 1:
    {
        if (Stage->GetSpawnedAttackerTotal() >= 2 && Stage->GetAliveAttackerCount() >= 2)
        {
            SpawnedBeforeKill = Stage->GetSpawnedAttackerTotal();
            DestroyedAttackers = Stage->DestroyAttackers();
            if (DestroyedAttackers < 2)
            {
                FinishSmoke(false, FString::Printf(TEXT("Only %d attackers could be destroyed."),
                    DestroyedAttackers));
                return;
            }
            Step = 2;
            StepStartedAt = Now;
        }
        else if (Now - StepStartedAt > 20.0)
        {
            FinishSmoke(false, FString::Printf(TEXT("Wave one spawned %d attackers (alive %d)."),
                Stage->GetSpawnedAttackerTotal(), Stage->GetAliveAttackerCount()));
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
        if (Match.GetPhase() == BTB::Siege::EPhase::Intermission)
        {
            const int64 Expected = CoinsAfterDeploy + 2 * 120 + 350;
            if (Match.GetCoins() != Expected)
            {
                FinishSmoke(false, FString::Printf(TEXT("Settled coins %lld, expected %lld."),
                    Match.GetCoins(), Expected));
                return;
            }
            if (Stage->GetReturnSettlements() != 1)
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
        else if (Now - StepStartedAt > 15.0)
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
        Report->SetNumberField(TEXT("usableHangarsBeforeDeploy"), 2);
        Report->SetNumberField(TEXT("deployed"), Stage->GetDeployedCount());
        Report->SetNumberField(TEXT("spawnedAttackers"), Stage->GetSpawnedAttackerTotal());
        Report->SetNumberField(TEXT("destroyedAttackers"), DestroyedAttackers);
        Report->SetNumberField(TEXT("spawnedBeforeKill"), SpawnedBeforeKill);
        Report->SetNumberField(TEXT("wave"), Match.GetWave());
        Report->SetNumberField(TEXT("coins"), static_cast<double>(Match.GetCoins()));
        Report->SetNumberField(TEXT("coinsAfterDeploy"), static_cast<double>(CoinsAfterDeploy));
        Report->SetNumberField(TEXT("returnSettlements"), Stage->GetReturnSettlements());
        Report->SetNumberField(TEXT("baseHealth"), Stage->GetBaseHealth());
        Report->SetNumberField(TEXT("elapsedSeconds"), Stage->GetElapsedSeconds());
        Report->SetStringField(TEXT("phase"), PhaseName(Match.GetPhase()));
        Report->SetStringField(TEXT("status"), Stage->GetStatus());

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
