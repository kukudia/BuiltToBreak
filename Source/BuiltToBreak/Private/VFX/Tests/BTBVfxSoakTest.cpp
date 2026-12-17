// Repeatable PIE workload for long-running VFX/GC/refit diagnosis; duration is opt-in via command line.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "VFX/BTBLaserEffects.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Camera/CameraActor.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
#include "Diag/BTBMemProbeSubsystem.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sim/BTBFragment.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "Tests/AutomationEditorCommon.h"
#include "TimerManager.h"
#include "UObject/GarbageCollection.h"
#include "VFX/BTBDebrisSmoke.h"
#include "VFX/BTBDebrisDissolve.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"

namespace
{
class FVfxGcSoak : public IAutomationLatentCommand
{
public:
    explicit FVfxGcSoak(FAutomationTestBase& InTest) : Test(InTest)
    {
        FParse::Value(FCommandLine::Get(), TEXT("BTBVfxSoakSeconds="), Duration);
        Duration = FMath::Clamp(Duration, 8.0f, 3600.0f);
    }
    virtual bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        const FWorldContext* Context = GEditor->GetPIEWorldContext();
        auto* World = Context ? Context->World() : nullptr;
        if (!World || !World->AreActorsInitialized())
        {
            if (AwaitStarted == 0)
            {
                AwaitStarted = Now;
            }
            if (Now - AwaitStarted < 60)
            {
                return false;
            }
            Test.AddError(TEXT("VFX soak requires initialized PIE world within 60 seconds"));
            return true;
        }
        if (Started == 0)
        {
            Started = Now;
            auto* Ship = World->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), FVector(0, 0, 100000), FRotator::ZeroRotator);
            Vehicle = Ship;
            Ship->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
            FString Error;
            if (!Ship->InitializeVehicle(Error))
            {
                Test.AddError(Error);
                return true;
            }
            // Find a bridge once from the authored graph, without fixture-specific part indices.
            for (int32 Removed = 0; Removed < Ship->GetAssembly().Parts.Num(); ++Removed)
            {
                if (Removed == Ship->GetAssembly().CockpitPartIndex)
                {
                    continue;
                }
                TSet<int32> Reached;
                TArray<int32> Pending{Ship->GetAssembly().CockpitPartIndex};
                while (!Pending.IsEmpty())
                {
                    const int32 Part = Pending.Pop();
                    if (Reached.Contains(Part))
                    {
                        continue;
                    }
                    Reached.Add(Part);
                    for (const int32 Neighbor : Ship->GetGraph().GetNeighbors(Part))
                    {
                        if (Neighbor != Removed && !Reached.Contains(Neighbor))
                        {
                            Pending.Add(Neighbor);
                        }
                    }
                }
                if (Reached.Num() < Ship->GetAssembly().Parts.Num() - 1)
                {
                    Articulation = Removed;
                    break;
                }
            }
            if (Articulation == INDEX_NONE)
            {
                Test.AddError(TEXT("Soak fixture has no bridge"));
                return true;
            }
            auto* TargetActor = World->SpawnActor<AActor>();
            auto* TargetBody = NewObject<UStaticMeshComponent>(TargetActor);
            TargetActor->SetRootComponent(TargetBody);
            TargetBody->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
            TargetBody->RegisterComponent();
            TargetBody->SetWorldLocation(FVector(1500, 0, 101000));
            Surface = TargetBody;
            if (FParse::Param(FCommandLine::Get(), TEXT("BTBVfxCapture")))
            {
                UWidgetLayoutLibrary::RemoveAllWidgets(World);
                auto* Camera = World->SpawnActor<ACameraActor>();
                const FVector Eye(800, -2100, 102000);
                Camera->SetActorLocation(Eye);
                Camera->SetActorRotation((FVector(750, 0, 101100) - Eye).Rotation());
                World->GetFirstPlayerController()->SetViewTarget(Camera);
                IFileManager::Get().MakeDirectory(*(FPaths::ProjectDir() / TEXT("LocalArtifacts/v4-work/vfx")), true);
            }
            if (FParse::Param(FCommandLine::Get(), TEXT("BTBSmokeCapture")))
            {
                UWidgetLayoutLibrary::RemoveAllWidgets(World);
                auto* Camera = World->SpawnActor<ACameraActor>();
                const FVector Eye(0, -4500, 103000);
                Camera->SetActorLocation(Eye);
                Camera->SetActorRotation((FVector(0, 0, 103000) - Eye).Rotation());
                World->GetFirstPlayerController()->SetViewTarget(Camera);
                auto* Probe = World->SpawnActor<AActor>();
                auto* Mesh = NewObject<UStaticMeshComponent>(Probe);
                Probe->SetRootComponent(Mesh);
                Probe->AddInstanceComponent(Mesh);
                Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
                Mesh->SetWorldLocation(FVector(0, 0, 101000));
                Mesh->RegisterComponent();
                Mesh->SetSimulatePhysics(true);
                Mesh->SetEnableGravity(false);
                Mesh->SetLinearDamping(0);
                Mesh->SetPhysicsLinearVelocity(FVector(0, 0, 800));
                World->GetSubsystem<UBTBDebrisSmoke>()->Attach(*Mesh);
                SmokeProbe = Probe;
                // A second probe moves only horizontally: total-speed emission should produce a matching plume.
                auto* SideProbe = World->SpawnActor<AActor>();
                auto* SideMesh = NewObject<UStaticMeshComponent>(SideProbe);
                SideProbe->SetRootComponent(SideMesh);
                SideProbe->AddInstanceComponent(SideMesh);
                SideMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
                SideMesh->SetWorldLocation(FVector(700, 0, 101000));
                SideMesh->RegisterComponent();
                SideMesh->SetSimulatePhysics(true);
                SideMesh->SetEnableGravity(false);
                SideMesh->SetLinearDamping(0);
                SideMesh->SetPhysicsLinearVelocity(FVector(800, 0, 0));
                World->GetSubsystem<UBTBDebrisSmoke>()->Attach(*SideMesh);
                SmokeSideProbe = SideProbe;
                IFileManager::Get().MakeDirectory(*(FPaths::ProjectDir() / TEXT("LocalArtifacts/v4-work/vfx")), true);
            }
            World->GetSubsystem<UBTBMemProbeSubsystem>()->Start(
                FPaths::ProjectSavedDir() / TEXT("BTBBench/vfx-pie-mem.csv"), 1);
            NextCycle = Now;
            NextShot = Now;
            Test.AddInfo(FString::Printf(TEXT("PIE VFX/GC soak started for %.0f wall seconds"), Duration));
        }
        auto* Effects = World->GetSubsystem<UBTBLaserEffects>();
        auto* WorldVfx = World->GetSubsystem<UBTBWorldVfx>();
        const auto* Profile = World->GetSubsystem<UBTBWorldVfx>()->GetProfile();
        // Diagnostic only: the shipped DataAsset hides muzzle and hit flashes for this build.
        if (Profile && !bForcedFlashes && FParse::Param(FCommandLine::Get(), TEXT("BTBVfxShowFlashes")))
        {
            bForcedFlashes = true;
            auto* EditableProfile = const_cast<UBTBVfxProfile*>(Profile);
            EditableProfile->bShowHitEffects = true;
            EditableProfile->bShowMuzzleEffects = true;
        }
        const double Elapsed = Now - Started;
        if (FParse::Param(FCommandLine::Get(), TEXT("BTBVfxCapture")))
        {
            if (Elapsed > 2 && DissolveProbeAt < 0)
            {
                DissolveProbeAt = Elapsed;
                auto* Probe = World->SpawnActor<AActor>();
                auto* Mesh = NewObject<UInstancedStaticMeshComponent>(Probe);
                Probe->SetRootComponent(Mesh);
                Probe->AddInstanceComponent(Mesh);
                Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
                Mesh->RegisterComponent();
                for (int32 Index = 0; Index < 3; ++Index)
                {
                    Mesh->AddInstance(FTransform(FRotator(Index * 15, Index * 25, 0),
                        FVector(500 + Index * 220, 0, 101650), FVector(1.6f)), true);
                }
                UBTBDebrisDissolve::Retire(*Probe);
            }
            else if (DissolveProbeAt > 0 && !bDissolveCaptured && Elapsed - DissolveProbeAt > 0.35)
            {
                bDissolveCaptured = true;
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir() /
                    TEXT("LocalArtifacts/v4-work/vfx/DebrisDissolve.png"), false, false);
            }
        }
        if (SmokeProbe.IsValid())
        {
            if (SmokeCaptures < 3 && Elapsed > 2.0 + SmokeCaptures * 0.5)
            {
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir() /
                    FString::Printf(TEXT("LocalArtifacts/v4-work/vfx/SmokeTotalSpeed%d.png"), ++SmokeCaptures), false, false);
            }
            if (Elapsed > 4)
            {
                SmokeProbe->Destroy();
                if (SmokeSideProbe.IsValid())
                {
                    SmokeSideProbe->Destroy();
                }
            }
        }
        const bool bDrain = Elapsed >= Duration - FMath::Min(15.0f, Duration * 0.25f);
        if (!bDrain && Now >= NextShot)
        {
            NextShot = Now + 0.1;
            auto* Body = Surface.Get();
            Body->SetWorldRotation(FRotator(Elapsed * 20, Elapsed * 45, 0));
            Body->SetWorldLocation(FVector(1500, FMath::Sin(Elapsed) * 500, 101000));
            const FVector Start(0, 0, 101000);
            FHitResult Hit;
            if (!Body->LineTraceComponent(Hit, Start, Body->GetComponentLocation(), FCollisionQueryParams::DefaultQueryParam))
            {
                Test.AddError(TEXT("Visible laser target must expose a real collision surface"));
                return true;
            }
            const FVector End = Hit.ImpactPoint;
            World->GetSubsystem<UBTBWorldVfx>()->PlayLaser(FVector(0, 0, 101000), End,
                FLinearColor(1, 0.2f, 0.03f), Shots % 2 == 0 ? &Hit : nullptr);
            ++Shots;
            if (FParse::Param(FCommandLine::Get(), TEXT("BTBVfxCapture")))
            {
                // The upper companion beam is a miss; the lower shot contacts the moving cube.
                World->GetSubsystem<UBTBWorldVfx>()->PlayLaser(FVector(0, 0, 101350), End + FVector(0, 0, 350),
                    FLinearColor(0.05f, 0.6f, 1), nullptr);
                if (Elapsed > 3 && !bCaptured && Shots % 2 == 1)
                {
                    bCaptured = true;
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir() / TEXT("LocalArtifacts/v4-work/vfx/LaserEndpoints.png"), false, false);
                }
            }
        }
        if (!bDrain && Now >= NextCycle)
        {
            NextCycle = Now + 5;
            auto* Ship = Vehicle.Get();
            // Force collection after previous debris has expired while the parent ship stays alive.
            CollectGarbage(RF_NoFlags, true);
            Test.TestEqual(TEXT("Expired debris collected while parent remains alive"), Ship->GetFragmentCount(), 0);
            if (Cycles > 0)
            {
                Test.TestTrue(TEXT("Post-GC dock quotation remains usable"), Ship->GetDockRefitQuote(1, 10000) > 0);
            }
            Ship->GetHull()->SetSimulatePhysics(false);
            FString Error;
            if (!Ship->RefitAtDock(FTransform(FVector(0, 0, 100000)), Error))
            {
                Test.AddError(Error);
                return true;
            }
            auto& Damage = Ship->GetDamageModel();
            Damage.ApplyDamage(Articulation, Damage.GetMaxDurability(Articulation) * 0.5f, World->GetTimeSeconds());
            Test.TestEqual(TEXT("Vehicle carries one wear layer"), Ship->GetWornBlockCount(), 1);
            Damage.RepairPart(Articulation, Damage.GetMaxDurability(Articulation));
            Test.TestEqual(TEXT("Repair clears vehicle wear"), Ship->GetWornBlockCount(), 0);
            Damage.ApplyDamage(Articulation, 100000, World->GetTimeSeconds());
            if (!Ship->FractureDestroyedParts())
            {
                Test.AddError(TEXT("Repeated fracture failed"));
                return true;
            }
            for (const auto& Entry : Ship->GetSpawnedFragments())
            {
                if (auto* Fragment = Entry.Get())
                {
                    Fragment->GetHull()->SetEnableGravity(false);
                    Fragment->GetHull()->SetPhysicsLinearVelocity(FVector(0, 0, 600));
                    FTimerHandle Expiry;
                    World->GetTimerManager().SetTimer(Expiry, FTimerDelegate::CreateWeakLambda(Fragment,
                        [Fragment]() { UBTBDebrisDissolve::Retire(*Fragment); }), 0.5f, false);
                }
            }
            ++Cycles;
            if (Cycles % 12 == 0)
            {
                Test.AddInfo(FString::Printf(TEXT("VFX soak %.0fs cycles=%d shots=%d laserPool=%d smoke=%d"),
                    Elapsed, Cycles, Shots, Effects->GetPoolSize(), World->GetSubsystem<UBTBDebrisSmoke>()->GetParticleCount()));
            }
        }
        if (Elapsed < Duration)
        {
            return false;
        }
        Test.TestTrue(TEXT("Laser pool stays bounded"), Effects->GetPoolSize() <= Profile->LaserPoolBudget);
        Test.TestEqual(TEXT("Drained laser pool has no active shots"), Effects->GetActiveCount(), 0);
        Test.TestEqual(TEXT("Drained smoke has no remaining particles"), World->GetSubsystem<UBTBDebrisSmoke>()->GetParticleCount(), 0);
        Test.TestTrue(TEXT("Muzzle bursts stay within the configured budget"),
            WorldVfx->GetMuzzleBurstCount() <= Profile->MuzzleEffectBudget);
        if (bForcedFlashes)
        {
            Test.TestEqual(TEXT("Diagnostic muzzle bursts drain with the shots"), WorldVfx->GetMuzzleBurstCount(), 0);
        }
        else
        {
            Test.TestEqual(TEXT("Shipped toggles spawn no muzzle bursts"), WorldVfx->GetMuzzleBurstCount(), 0);
        }
        Vehicle->Destroy();
        Surface->GetOwner()->Destroy();
        CollectGarbage(RF_NoFlags, true);
        World->GetSubsystem<UBTBMemProbeSubsystem>()->Stop();
        Test.AddInfo(FString::Printf(TEXT("PIE VFX/GC soak completed: %.2fs, %d fracture/refit cycles, %d shots"), Elapsed, Cycles, Shots));
        return true;
    }
private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<ABTBVehicle> Vehicle;
    TWeakObjectPtr<UStaticMeshComponent> Surface;
    TWeakObjectPtr<AActor> SmokeProbe;
    TWeakObjectPtr<AActor> SmokeSideProbe;
    bool bForcedFlashes = false;
    int32 SmokeCaptures = 0;
    double AwaitStarted = 0;
    double Started = 0;
    double NextCycle = 0;
    double NextShot = 0;
    bool bCaptured = false;
    bool bDissolveCaptured = false;
    double DissolveProbeAt = -1.0;
    float Duration = 8;
    int32 Articulation = INDEX_NONE;
    int32 Cycles = 0;
    int32 Shots = 0;
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBVfxGcSoakTest, "BTB.VFX.PieGcSoak",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FBTBVfxGcSoakTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVfxGcSoak(*this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
