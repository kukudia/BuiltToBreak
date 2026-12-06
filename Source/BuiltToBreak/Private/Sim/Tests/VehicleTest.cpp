// Exercises the production Finch hull, including hover and steerable propulsion with live power allocation.
#include "Sim/BTBVehicle.h"
#include "Build/PartArt.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "PhysicsEngine/BodySetup.h"
#include "Sim/BTBHullBody.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBVehicleTest, "BTB.Sim.Vehicle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBVehicleTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Game world"), World))
    {
        return false;
    }
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();

    const FVector SpawnLocation(0, 0, 3000);
    ABTBVehicle* Vehicle = World->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), SpawnLocation,
        FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("Vehicle spawns"), Vehicle))
    {
        return false;
    }
    Vehicle->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    Vehicle->PartCatalogFile.FilePath = TEXT("Config/DesignParts.json");

    FString Error;
    if (!TestTrue(TEXT("Vehicle initializes from the Finch design"), Vehicle->InitializeVehicle(Error)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Assembly keeps all Finch parts"), Vehicle->GetAssembly().Parts.Num(), 95);
    TestEqual(TEXT("Assembly mass follows the catalog"), Vehicle->GetAssembly().MassKg, 592.0f, 0.001f);
    TestTrue(TEXT("Hull simulates physics"), Vehicle->GetHull() && Vehicle->GetHull()->IsSimulatingPhysics());
    TestEqual(TEXT("Hull body carries one shape per part"), Vehicle->GetHull()->GetBodySetup()->AggGeom.BoxElems.Num(),
        95);
    TestEqual(TEXT("Hull mass override follows the assembly"), Vehicle->GetHull()->GetMass(), 592.0f, 0.5f);
    TestEqual(TEXT("Every power participant is registered"), Vehicle->GetPowerNodes().Num(), 38);
    TestTrue(TEXT("Unit registration succeeded"), Vehicle->GetUnit().Slot != INDEX_NONE);
    const UInstancedStaticMeshComponent* VisualParts = Vehicle->GetVisualParts();
    const auto* UniversalRig = BTB::PartArt::LoadUniversalThrusterRig();
    TArray<UPoseableMeshComponent*> NozzleRigs;
    TestNotNull(TEXT("Vehicle owns its instanced visual batch"), VisualParts);
    if (VisualParts)
    {
        for (USceneComponent* Child : VisualParts->GetAttachChildren())
        {
            auto* Rig = Cast<UPoseableMeshComponent>(Child);
            if (Rig && UniversalRig && Rig->GetSkinnedAsset() == UniversalRig)
            {
                NozzleRigs.Add(Rig);
            }
        }
        TestEqual(TEXT("Each universal thruster owns a rig when its local art is available"), NozzleRigs.Num(),
            UniversalRig ? 8 : 0);
        TestEqual(TEXT("Hull batches and articulated parts cover the design"),
            BTB::PartArt::CountInstances(*VisualParts) + Vehicle->GetTurretMountsLocal().Num() +
            NozzleRigs.Num(), 95);
        TestTrue(TEXT("Visual batch has a static mesh"), VisualParts->GetStaticMesh() != nullptr);
        TestTrue(TEXT("Visual batch uses the authored hull finish"), VisualParts->GetMaterial(0) != nullptr &&
            VisualParts->GetMaterial(0)->GetName() == TEXT("M_HullFinish"));
        TestEqual(TEXT("Visual batch carries RGB instance data"), VisualParts->NumCustomDataFloats, 3);
        TestEqual(TEXT("Visual batch fills RGB data for every instance"), VisualParts->PerInstanceSMCustomData.Num(), VisualParts->GetInstanceCount() * 3);
    }
    auto* SmallHover = BTB::PartArt::LoadMesh(TEXT("HoverThruster.prefab"));
    auto* BigHover = BTB::PartArt::LoadMesh(TEXT("HoverThrusterBig.prefab"));
    TestEqual(TEXT("Both hover sizes share the same mesh"), SmallHover, BigHover);
    if (BigHover)
    {
        const auto Small = BTB::PartArt::FitMesh(*BigHover, FTransform::Identity);
        const auto Big = BTB::PartArt::FitMesh(*BigHover, FTransform(FQuat::Identity, FVector::ZeroVector,
            FVector(2.0)));
        TestTrue(TEXT("Both hover vents point downward at their own size"),
            Small.GetUnitAxis(EAxis::Y).Equals(-FVector::UpVector) &&
            Big.GetUnitAxis(EAxis::Y).Equals(-FVector::UpVector) &&
            Big.GetScale3D().Equals(2.0 * Small.GetScale3D()));
    }
    TestTrue(TEXT("The hull keeps the spawn height"),
        Vehicle->GetHull()->GetComponentLocation().Equals(SpawnLocation, 0.5));
    TestEqual(TEXT("Target height starts at the spawn height"), Vehicle->GetTargetHeightCm(), 3000.0f, 0.5f);

    // The automation world steps tickable subsystems but not actor tick functions, so drive the actor
    // explicitly; in game the engine loop calls Tick for us.
    const auto AdvanceFrame = [World, Vehicle](float DeltaSeconds = 1.0f / 60.0f)
    {
        Vehicle->Tick(DeltaSeconds);
        World->Tick(LEVELTICK_All, DeltaSeconds);
    };
    UBTBSimulationSubsystem* Sim = World->GetSubsystem<UBTBSimulationSubsystem>();
    if (!TestNotNull(TEXT("World owns the simulation subsystem"), Sim))
    {
        return false;
    }

    // Hover: the fixed step must push thrust into the hull and keep the request powered.
    Vehicle->SetHoverRequested(true);
    for (int32 Frame = 0; Frame < 10; ++Frame)
    {
        AdvanceFrame();
    }
    TestTrue(TEXT("The fixed step advances while hovering"), Sim->GetStepCount() >= 10);
    TestTrue(TEXT("Hover can be powered"), Vehicle->IsHoverPowered());
    TestTrue(TEXT("The hull receives hover forces"), Vehicle->GetHull()->GetThrustApplications() > 0);
    AddInfo(FString::Printf(TEXT("Hover output: powered=%d thrusters=%d target=%.0f cm"),
        Vehicle->IsHoverPowered() ? 1 : 0, Vehicle->GetHull()->GetThrustApplications(), Vehicle->GetTargetHeightCm()));

    // A live target requests power using the same mount binding as the siege Stage.
    auto CountPoweredTurrets = [Vehicle]()
    {
        int32 Count = 0;
        for (int32 Mount = 0; Mount < Vehicle->GetTurretMountsLocal().Num(); ++Mount)
        {
            if (Vehicle->SetTurretTargetAvailable(Mount, true))
            {
                ++Count;
            }
        }
        return Count;
    };
    TestEqual(TEXT("New targets wait for the fixed power step"), CountPoweredTurrets(), 0);
    AdvanceFrame();
    TestEqual(TEXT("Power is available to all four Finch turrets"), CountPoweredTurrets(), 4);

    // Power loss: removing both generators must stop lift and firing without changing requests.
    int32 GeneratorsDisabled = 0;
    for (int32 NodeIndex = 0; NodeIndex < Vehicle->GetPowerNodes().Num(); ++NodeIndex)
    {
        if (Vehicle->GetPowerNodes()[NodeIndex].Role == BTB::Power::EPowerRole::Generator &&
            Vehicle->SetPowerNodeEnabled(NodeIndex, false))
        {
            ++GeneratorsDisabled;
        }
    }
    TestEqual(TEXT("Both Finch generators are disabled"), GeneratorsDisabled, 2);
    const int32 ApplicationsBeforeLoss = Vehicle->GetHull()->GetThrustApplications();
    AdvanceFrame();
    AdvanceFrame();
    TestFalse(TEXT("Loss of all generators stops hover"), Vehicle->IsHoverPowered());
    TestEqual(TEXT("A target cannot fire any turret without generation"), CountPoweredTurrets(), 0);
    TestEqual(TEXT("No thrust is applied after the power loss"), Vehicle->GetHull()->GetThrustApplications(),
        ApplicationsBeforeLoss);
    TArray<FBTBThrusterReading> Thrusters;
    Vehicle->GatherThrusterReadings(Thrusters);
    const auto UnpoweredHover = Thrusters.FilterByPredicate([](const FBTBThrusterReading& Reading)
    {
        return Reading.Kind == BTB::Flight::EThrusterKind::Hover && Reading.MaximumNewtons > 0.0f &&
            Reading.CurrentNewtons == 0.0f && Reading.PowerFraction == 0.0f;
    });
    TestEqual(TEXT("All Finch hover rows keep their rating and report zero thrust and power"), UnpoweredHover.Num(), 13);
    for (int32 NodeIndex = 0; NodeIndex < Vehicle->GetPowerNodes().Num(); ++NodeIndex)
    {
        if (Vehicle->GetPowerNodes()[NodeIndex].Role == BTB::Power::EPowerRole::Generator)
        {
            Vehicle->SetPowerNodeEnabled(NodeIndex, true);
        }
    }
    AdvanceFrame();
    TestTrue(TEXT("Restoring generation resumes hover"), Vehicle->IsHoverPowered());
    TestEqual(TEXT("Restoring generation resumes all four turret loads"), CountPoweredTurrets(), 4);
    for (int32 Mount = 0; Mount < Vehicle->GetTurretMountsLocal().Num(); ++Mount)
    {
        Vehicle->SetTurretTargetAvailable(Mount, false);
    }

    // Height command and release follow the source Q/E behaviour.
    Vehicle->AdjustTargetHeightCm(200.0f);
    TestEqual(TEXT("Height command adjusts the target"), Vehicle->GetTargetHeightCm(), 3200.0f, 0.5f);
    Vehicle->SetHoverRequested(false);
    AdvanceFrame();
    TestFalse(TEXT("Releasing the request stops hover"), Vehicle->IsHoverPowered());

    // Assembly damage stays independent from hover: direct damage marks parts destroyed.
    Vehicle->GetDamageModel().ApplyDamage(0, 1000.0f, 0.0);
    TArray<int32> Destroyed;
    Vehicle->GetDamageModel().CollectDestroyed(Destroyed);
    TestEqual(TEXT("Direct damage destroys one part"), Destroyed.Num(), 1);

    // Three completed steps, including two during one game frame, still give 0.05 s of lift.
    Vehicle->SetHoverRequested(true);
    AdvanceFrame();
    Vehicle->Tick(1.0f / 60.0f);
    const float TargetBeforeLift = Vehicle->GetTargetHeightCm();
    const uint64 StepsBeforeLift = Sim->GetStepCount();
    Vehicle->SetLiftHeld(true, false);
    World->Tick(LEVELTICK_All, 2.0f / 60.0f);
    AdvanceFrame();
    Vehicle->Tick(1.0f / 60.0f);
    TestEqual(TEXT("The fixture completed three fixed steps"), Sim->GetStepCount() - StepsBeforeLift, uint64(3));
    TestTrue(TEXT("Holding lift marks the command as held"), Vehicle->IsLiftHeld());
    TestEqual(TEXT("Lift preserves the source rate through a catch-up frame"),
        Vehicle->GetTargetHeightCm(), TargetBeforeLift + 50.0f, 0.01f);
    Vehicle->SetLiftHeld(false, false);
    World->Tick(LEVELTICK_All, 1.0f / 60.0f);
    Vehicle->Tick(1.0f / 60.0f);
    TestFalse(TEXT("Releasing lift clears the command"), Vehicle->IsLiftHeld());
    TestTrue(TEXT("Releasing lift snaps the target to the current height"),
        FMath::IsNearlyEqual(Vehicle->GetTargetHeightCm(), Vehicle->GetHull()->GetComponentLocation().Z, 0.5f));

    // A reverse command requires the initially forward nozzles to turn almost 180 degrees.
    // Track one small universal thruster through alignment, power loss and restart.
    Vehicle->SetHoverRequested(false);
    Vehicle->GatherThrusterReadings(Thrusters);
    const auto* SmallUniversal = Thrusters.FindByPredicate([](const FBTBThrusterReading& Reading)
    {
        return Reading.Name == TEXT("UniversalThruster");
    });
    if (!TestNotNull(TEXT("Finch has a small universal thruster"), SmallUniversal))
    {
        return false;
    }
    const int32 ThrusterPart = SmallUniversal->PartIndex;
    const int32 ThrusterNode = Vehicle->GetPowerNodes().IndexOfByPredicate([ThrusterPart](const auto& Node)
    {
        return Node.PartIndex == ThrusterPart;
    });
    if (!TestTrue(TEXT("The universal thruster has a power node"), ThrusterNode != INDEX_NONE))
    {
        return false;
    }
    const auto CurrentThrust = [&]()
    {
        Vehicle->GatherThrusterReadings(Thrusters);
        const auto* Reading = Thrusters.FindByPredicate([ThrusterPart](const auto& Entry)
        {
            return Entry.PartIndex == ThrusterPart;
        });
        return Reading ? Reading->CurrentNewtons : -1.0f;
    };
    const auto HasWorkRequest = [&]()
    {
        return Sim->GetPowerNodes(Vehicle->GetUnit())[ThrusterNode].bWorkRequested;
    };
    const auto AdvanceReverse = [&]()
    {
        // Keep the command stable in hull space and isolate turn time from speed feedback.
        Vehicle->GetHull()->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Vehicle->SetReferenceVelocityCmPerSec(-Vehicle->GetHull()->GetForwardVector() * 1000.0f);
        AdvanceFrame();
    };
    double LargestNozzleTurn = 0.0;
    for (int32 Frame = 0; Frame < 15; ++Frame)
    {
        TArray<FQuat> PreviousRotations;
        for (const auto* Rig : NozzleRigs)
        {
            PreviousRotations.Add(Rig->BoneSpaceTransforms[1].GetRotation());
        }
        AdvanceReverse();
        for (int32 Index = 0; Index < NozzleRigs.Num(); ++Index)
        {
            LargestNozzleTurn = FMath::Max(LargestNozzleTurn, PreviousRotations[Index].AngularDistance(
                NozzleRigs[Index]->BoneSpaceTransforms[1].GetRotation()));
        }
    }
    TestEqual(TEXT("A turning universal thruster produces no thrust"), CurrentThrust(), 0.0f);
    TestFalse(TEXT("A turning universal thruster consumes no power"), HasWorkRequest());
    if (!NozzleRigs.IsEmpty())
    {
        const auto& Rest = UniversalRig->GetRefSkeleton().GetRefBonePose();
        TestTrue(TEXT("The complete nozzle pose moves by at most five degrees per fixed step"),
            LargestNozzleTurn > 0.0 && LargestNozzleTurn <= FMath::DegreesToRadians(5.01));
        TestTrue(TEXT("Universal base stays fixed while the nozzle turns before thrust"),
            NozzleRigs[0]->BoneSpaceTransforms[0].Equals(Rest[0]) &&
            !NozzleRigs[0]->BoneSpaceTransforms[1].GetRotation().Equals(Rest[1].GetRotation()));
    }
    for (int32 Frame = 0; Frame < 30; ++Frame)
    {
        AdvanceReverse();
    }
    TestTrue(TEXT("Once aligned the thruster requests power"), HasWorkRequest());
    TestTrue(TEXT("The aligned and supplied thruster delivers force"), CurrentThrust() > 0.0f);
    Vehicle->SetPowerNodeEnabled(ThrusterNode, false);
    AdvanceReverse();
    TestEqual(TEXT("Disabling the load stops thrust"), CurrentThrust(), 0.0f);
    Vehicle->SetPowerNodeEnabled(ThrusterNode, true);
    AdvanceReverse();
    AdvanceReverse();
    TestTrue(TEXT("An aligned thruster recovers after the load is enabled"), CurrentThrust() > 0.0f);
    Vehicle->GetHull()->SetPhysicsLinearVelocity(FVector::ZeroVector);
    Vehicle->SetReferenceVelocityCmPerSec(FVector::ZeroVector);
    AdvanceFrame();
    TestFalse(TEXT("Releasing the command clears the load request"), HasWorkRequest());
    TestEqual(TEXT("Releasing the command clears thrust"), CurrentThrust(), 0.0f);
    return true;
}
#endif
