// Real Chaos impacts and production blast routing must damage the visible hangar brick graph.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Components/Button.h"
#include "Camera/CameraActor.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "Siege/UI/BTBSiegeHUD.h"
#include "Components/ComboBoxString.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Gameplay/BTBEnvironmentBlast.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Misc/AutomationTest.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/BTBStructureActor.h"
#include "Siege/Hangars/BTBSiegeHangar.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBMainMenuWidget.h"
#include "Weather/BTBMeteor.h"
#include "Weather/WeatherDirector.h"

namespace
{
struct FHangarDamageProbe
{
    int32 Step = 0;
    TWeakObjectPtr<ABTBSiegeHangar> Hangar;
    TWeakObjectPtr<AActor> Rock;
    TWeakObjectPtr<ABTBMeteor> Meteor;
    FVector Roof;
    double Started = 0;
    int32 BrickCount = 0;
    bool bCaptured = false;
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckHangarEnvironmentDamage, FAutomationTestBase*, Test,
    TSharedRef<FHangarDamageProbe>, Probe);

bool FCheckHangarEnvironmentDamage::Update()
{
    const auto* Context = GEditor->GetPIEWorldContext();
    auto* World = Context ? Context->World() : nullptr;
    if (FPlatformTime::Seconds() - StartTime > 45)
    {
        Test->AddError(FString::Printf(TEXT("Hangar environment damage timed out at step %d"), Probe->Step));
        return true;
    }
    if (!World)
    {
        return false;
    }
    if (Probe->Step == 0)
    {
        auto* PC = Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController());
        auto* Menu = PC ? PC->GetMenuWidget() : nullptr;
        auto* Base = Menu ? Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("BaseCombo"))) : nullptr;
        auto* Entry = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("SiegeButton"))) : nullptr;
        if (!Base || !Entry)
        {
            return false;
        }
        Base->SetSelectedOption(TEXT("Meridian Airworks  [Example]"));
        Entry->OnClicked.Broadcast();
        ++Probe->Step;
        return false;
    }
    auto* Mode = World->GetAuthGameMode<ABTBWorldGameMode>();
    auto* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    if (!Stage || !Stage->IsStageReady())
    {
        return false;
    }
    if (Probe->Step == 10)
    {
        if (FPlatformTime::Seconds() - Probe->Started < 0.8)
        {
            return false;
        }
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir() / TEXT("LocalArtifacts/UnifiedStructure/DamagedIcon.png"), false, false);
        Probe->Started = FPlatformTime::Seconds();
        Probe->Step = 11;
        return false;
    }
    if (Probe->Step == 11)
    {
        if (FPlatformTime::Seconds() - Probe->Started < 0.3)
        {
            return false;
        }
        Probe->Step = 1;
    }
    if (Probe->Step == 1)
    {
        for (TActorIterator<ABTBSiegeHangar> It(World); It; ++It)
        {
            if (It->GetOwner() == Stage && !It->bRoofEntrance)
            {
                Probe->Hangar = *It;
                break;
            }
        }
        auto* Hangar = Probe->Hangar.Get();
        if (!Test->TestNotNull(TEXT("The real stage owns a front-entry hangar"), Hangar))
        {
            return true;
        }
        Probe->BrickCount = Hangar->GetAliveShellBrickCount();
        double Best = -DBL_MAX;
        for (int32 Brick = 0; Brick < Hangar->GetShellBrickCount(); ++Brick)
        {
            FTransform Pose;
            Hangar->GetShellBrickTransform(Brick, Pose);
            const FVector Position = Pose.GetLocation();
            // Prefer the center of the roof, away from adjacent walls and doorway edges.
            const double Score = Position.Z - FVector::Dist2D(Position, Hangar->GetActorLocation()) * 0.05;
            if (Score > Best)
            {
                Best = Score;
                Probe->Roof = Position;
            }
        }
        auto* Base = Hangar->GetShellStructure();
        TArray<int32> Before, After;
        Base->CaptureBrokenContacts(Before);
        BTB::Gameplay::ApplyEnvironmentBlast(*Stage, Probe->Roof, 340.0, 1.0, false);
        Base->CaptureBrokenContacts(After);
        Test->TestEqual(TEXT("Raw environment damage cannot arbitrarily sever every nearby joint"), After.Num(), Before.Num());
        int32 RoofModule = INDEX_NONE;
        for (int32 Brick = 0; Brick < Hangar->GetShellBrickCount(); ++Brick)
        {
            const int32 Index = Hangar->GetShellModuleIndex(Brick);
            if (Base->GetModuleWorldTransform(Index).GetLocation().Equals(Probe->Roof, 0.1))
            {
                RoofModule = Index;
                break;
            }
        }
        FVector StatusPosition;
        bool bDamaged = false, bDisconnected = false;
        Test->TestTrue(TEXT("F2 reads the damaged hangar brick through the ordinary Base condition query"),
            RoofModule != INDEX_NONE && Base->GetLiveModuleCondition(RoofModule, true, StatusPosition,
                bDamaged, bDisconnected) && bDamaged);
        if (FParse::Param(FCommandLine::Get(), TEXT("BTBStructureCapture")) && !Probe->bCaptured)
        {
            auto* PC = World->GetFirstPlayerController();
            if (!Stage->IsFreeSpectator())
            {
                Stage->ToggleFreeSpectator(*PC);
            }
            auto* Camera = CastChecked<ACameraActor>(PC->GetViewTarget());
            const FVector Eye = Probe->Roof + FVector(1200, -1800, 1000);
            Camera->SetActorLocation(Eye);
            Camera->SetActorRotation((Probe->Roof - Eye).Rotation());
            PC->SetViewTarget(Camera);
            if (auto* HUD = PC->GetHUD<ABTBSiegeHUD>())
            {
                HUD->ToggleDiagnostics();
                HUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnosticFlag"), 4));
            }
            IFileManager::Get().MakeDirectory(*(FPaths::ProjectDir() / TEXT("LocalArtifacts/UnifiedStructure")), true);
            Probe->bCaptured = true;
            Probe->Started = FPlatformTime::Seconds();
            Probe->Step = 10;
            return false;
        }
        Base->RestoreModules();
        Test->TestTrue(TEXT("Base repair clears the same hangar damage icon state"),
            Base->GetLiveModuleCondition(RoofModule, true, StatusPosition, bDamaged, bDisconnected) && !bDamaged);
        FDesignExplosionDefinition Explosion;
        Explosion.bEnabled = true;
        Explosion.RadiusCm = 340;
        Explosion.DisconnectProbability = 1;
        BTB::Gameplay::ApplyEnvironmentBlast(*Stage, Probe->Roof, 340, 0, false, &Explosion);
        Test->TestTrue(TEXT("Authored probability-one blast detaches Base-owned hangar bricks"),
            Base->GetDetachedGroupCount() > 0 && Hangar->GetAliveShellBrickCount() < Probe->BrickCount);
        Base->RestoreModules();
        Test->TestEqual(TEXT("One Base repair restores blast-damaged hangar bricks"),
            Hangar->GetAliveShellBrickCount(), Probe->BrickCount);
        // A plain falling rigid body has no explosion callback; only the shell contact path can damage it.
        auto* Rock = World->SpawnActor<AActor>();
        auto* Body = NewObject<UStaticMeshComponent>(Rock);
        Rock->SetRootComponent(Body);
        Rock->AddInstanceComponent(Body);
        Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
        Body->SetWorldLocation(Probe->Roof + FVector(0, 0, 1000));
        Body->SetCollisionProfileName(TEXT("PhysicsActor"));
        Body->SetNotifyRigidBodyCollision(true);
        Body->BodyInstance.bUseCCD = true;
        Body->RegisterComponent();
        Body->SetSimulatePhysics(true);
        Body->SetMassOverrideInKg(NAME_None, 500, true);
        Body->SetPhysicsLinearVelocity(FVector(0, 0, -6000));
        Probe->Rock = Rock;
        Probe->Started = FPlatformTime::Seconds();
        ++Probe->Step;
        return false;
    }
    auto* Hangar = Probe->Hangar.Get();
    if (!Hangar)
    {
        Test->AddError(TEXT("The hangar disappeared during the impact check"));
        return true;
    }
    if (Probe->Step == 2)
    {
        if (Hangar->GetAliveShellBrickCount() == Probe->BrickCount && FPlatformTime::Seconds() - Probe->Started < 5)
        {
            return false;
        }
        Test->TestTrue(TEXT("A real Chaos collision destroys a roof brick without an explosion"),
            Hangar->GetAliveShellBrickCount() < Probe->BrickCount);
        if (Probe->Rock.IsValid())
        {
            Probe->Rock->Destroy();
        }
        Hangar->GetShellStructure()->RestoreModules();
        FActorSpawnParameters Params;
        Params.Owner = Stage;
        auto* Meteor = World->SpawnActor<ABTBMeteor>(Probe->Roof + FVector(0, 0, 1200), FRotator::ZeroRotator, Params);
        BTB::Weather::FMeteorSpawn Spawn;
        Spawn.Scale = 1.2f;
        Spawn.MassKg = 500;
        Spawn.VelocityCmPerSec = FVector(0, 0, -5000);
        Meteor->Initialize(Spawn, 10);
        Probe->Meteor = Meteor;
        Probe->Started = FPlatformTime::Seconds();
        ++Probe->Step;
        return false;
    }
    if (Probe->Step == 3)
    {
        if (Probe->Meteor.IsValid() && (!Probe->Meteor->HasImpacted() ||
            Hangar->GetAliveShellBrickCount() == Probe->BrickCount) && FPlatformTime::Seconds() - Probe->Started < 5)
        {
            return false;
        }
        Test->TestTrue(TEXT("The production meteor physically hits the roof"),
            Probe->Meteor.IsValid() && Probe->Meteor->HasImpacted());
        Test->TestTrue(TEXT("The production meteor collision and blast remove real shell bricks"),
            Hangar->GetAliveShellBrickCount() < Probe->BrickCount);
        if (FParse::Param(FCommandLine::Get(), TEXT("BTBStructureCapture")))
        {
            Probe->Started = FPlatformTime::Seconds();
            Probe->Step = 12;
            return false;
        }
        if (Probe->Meteor.IsValid())
        {
            Probe->Meteor->Destroy();
        }
        Hangar->GetShellStructure()->RestoreModules();
        return true;
    }
    if (Probe->Step == 12)
    {
        if (FPlatformTime::Seconds() - Probe->Started < 0.3)
        {
            return false;
        }
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir() / TEXT("LocalArtifacts/UnifiedStructure/MeteorDamage.png"), false, false);
        Probe->Started = FPlatformTime::Seconds();
        Probe->Step = 13;
        return false;
    }
    if (Probe->Step == 13)
    {
        if (FPlatformTime::Seconds() - Probe->Started < 0.3)
        {
            return false;
        }
        if (Probe->Meteor.IsValid())
        {
            Probe->Meteor->Destroy();
        }
        Hangar->GetShellStructure()->RestoreModules();
        return true;
    }
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBHangarEnvironmentDamageTest, "BTB.Editor.HangarEnvironmentDamage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBHangarEnvironmentDamageTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckHangarEnvironmentDamage(this, MakeShared<FHangarDamageProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
