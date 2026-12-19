// Exercises the production Finch hull, including hover and steerable propulsion with live power allocation.
#include "Sim/BTBVehicle.h"
#include "Build/PartArt.h"
#include "Sim/Presentation/VehicleVisuals.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Algo/Count.h"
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
    const auto FindPart = [Vehicle](const TCHAR* Prefab)
    {
        return Vehicle->GetCatalog().FindByPredicate([Prefab](const auto& Part) { return Part.UnityPath.EndsWith(Prefab); });
    };
    const auto* Universal = FindPart(TEXT("/UniversalThruster.prefab"));
    if (!TestTrue(TEXT("Universal thruster has a thrust profile"), Universal && Universal->Thrust.IsSet()))
    {
        return false;
    }
    const auto* UniversalRig = Universal ? BTB::PartArt::LoadArticulatedMesh(*Universal) : nullptr;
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
        // Merged slots represent many bricks. Verify actual extent, including the outer edges.
        TestEqual(TEXT("Finch owns the entire design"), Vehicle->GetRetainedPartCount(), 95);
        TArray<FBox> Boxes;
        for (int32 Slot = 0; Slot < VisualParts->GetInstanceCount(); ++Slot)
        {
            FTransform Pose;
            VisualParts->GetInstanceTransform(Slot, Pose);
            Boxes.Add(VisualParts->GetStaticMesh()->GetBoundingBox().TransformBy(Pose).ExpandBy(0.01));
        }
        int32 Bricks = 0;
        for (const auto& Part : Vehicle->GetDesign().Parts)
        {
            if (BTB::Presentation::IsBasicBrick(Part) && Part.MaterialId.IsEmpty())
            {
                ++Bricks;
                const FBox Bounds = VisualParts->GetStaticMesh()->GetBoundingBox().TransformBy(Part.LocalTransform);
                TestTrue(Part.Id, Boxes.ContainsByPredicate([&](const FBox& Box)
                {
                    return Box.IsInside(Bounds.Min) && Box.IsInside(Bounds.Max);
                }));
            }
        }
        TestTrue(TEXT("Finch packs adjacent bricks"), Bricks > 0 && BTB::PartArt::CountInstances(*VisualParts) +
            Vehicle->GetTurretMountsLocal().Num() + NozzleRigs.Num() < Vehicle->GetRetainedPartCount());
        TestTrue(TEXT("Visual batch has a static mesh"), VisualParts->GetStaticMesh() != nullptr);
        TestTrue(TEXT("Visual batch uses the authored hull finish"), VisualParts->GetMaterial(0) != nullptr &&
            VisualParts->GetMaterial(0)->GetName() == TEXT("M_HullFinish"));
        TestEqual(TEXT("Visual batch carries RGB and panel instance data"), VisualParts->NumCustomDataFloats, 6);
        TestEqual(TEXT("Visual batch fills RGB and panel data for every instance"), VisualParts->PerInstanceSMCustomData.Num(), VisualParts->GetInstanceCount() * 6);
    }
    const auto* SmallPart = FindPart(TEXT("/HoverThruster.prefab"));
    const auto* BigPart = FindPart(TEXT("/HoverThrusterBig.prefab"));
    auto* SmallHover = SmallPart ? BTB::PartArt::LoadMesh(*SmallPart) : nullptr;
    auto* BigHover = BigPart ? BTB::PartArt::LoadMesh(*BigPart) : nullptr;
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

    // Power loss ends authorization immediately, while stored thrust spools down at the authored rate.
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
    TestTrue(TEXT("Residual hover thrust is still applied after power loss"),
        Vehicle->GetHull()->GetThrustApplications() > ApplicationsBeforeLoss);
    TArray<FBTBThrusterReading> Thrusters;
    Vehicle->GatherThrusterReadings(Thrusters);
    const auto UnpoweredHover = Thrusters.FilterByPredicate([](const FBTBThrusterReading& Reading)
    {
        return Reading.Kind == BTB::Flight::EThrusterKind::Hover && Reading.MaximumNewtons > 0.0f &&
            Reading.PowerFraction == 0.0f;
    });
    TestEqual(TEXT("All Finch hover rows keep their rating and report zero power"), UnpoweredHover.Num(), 13);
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

    // Manual lift commands hover thrusters directly until release captures the current height.
    Vehicle->SetHoverRequested(true);
    AdvanceFrame();
    Vehicle->Tick(1.0f / 60.0f);
    const float TargetBeforeLift = Vehicle->GetTargetHeightCm();
    const uint64 StepsBeforeLift = Sim->GetStepCount();
    const auto HoverForce = [&]()
    {
        Vehicle->GatherThrusterReadings(Thrusters);
        float Force = 0;
        for (const auto& Reading : Thrusters)
        {
            if (Reading.Kind == BTB::Flight::EThrusterKind::Hover)
            {
                Force += Reading.CurrentNewtons;
            }
        }
        return Force;
    };
    const float BeforeLift = HoverForce();
    Vehicle->SetLiftHeld(true, false);
    Vehicle->Tick(1.0f / 60.0f);
    World->Tick(LEVELTICK_All, 2.0f / 60.0f);
    AdvanceFrame();
    Vehicle->Tick(1.0f / 60.0f);
    TestEqual(TEXT("The fixture completed three fixed steps"), Sim->GetStepCount() - StepsBeforeLift, uint64(3));
    TestTrue(TEXT("Holding lift marks the command as held"), Vehicle->IsLiftHeld());
    TestEqual(TEXT("Manual thrust leaves the hold target unchanged"),
        Vehicle->GetTargetHeightCm(), TargetBeforeLift, 0.01f);
    TestTrue(TEXT("Manual lift increases actual hover force"), HoverForce() > BeforeLift);
    Vehicle->SetLiftHeld(false, false);
    World->Tick(LEVELTICK_All, 1.0f / 60.0f);
    Vehicle->Tick(1.0f / 60.0f);
    TestFalse(TEXT("Releasing lift clears the command"), Vehicle->IsLiftHeld());
    TestTrue(TEXT("Releasing lift snaps the target to the current height"),
        FMath::IsNearlyEqual(Vehicle->GetTargetHeightCm(), Vehicle->GetHull()->GetComponentLocation().Z, 0.5f));

    // Switch the live camera-relative input while the nozzle is still turning.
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
    const auto ReadNozzle = [&]()
    {
        Vehicle->GatherThrusterReadings(Thrusters);
        const auto* Reading = Thrusters.FindByPredicate([ThrusterPart](const auto& Entry)
        {
            return Entry.PartIndex == ThrusterPart;
        });
        return Reading ? *Reading : FBTBThrusterReading{};
    };
    const auto CurrentThrust = [&]() { return ReadNozzle().CurrentNewtons; };
    const auto HasWorkRequest = [&]()
    {
        return Sim->GetPowerNodes(Vehicle->GetUnit())[ThrusterNode].bWorkRequested;
    };
    const auto Drive = [&](float Forward, float Right)
    {
        // Keep real sideways drift so the test distinguishes input heading from velocity correction.
        Vehicle->GetHull()->SetPhysicsLinearVelocity(FVector(300, 0, 0));
        BTB::Input::FInputFrame Frame;
        Frame.MoveX = BTB::Input::FInputFrame::Quantize(Forward);
        Frame.MoveY = BTB::Input::FInputFrame::Quantize(Right);
        Vehicle->ApplyInputFrame(Frame, 30.0f, BTB::Flight::EPropulsionSteering::InputHeading);
        AdvanceFrame();
    };
    for (int32 Frame = 0; Frame < 180; ++Frame)
    {
        Drive(1.0f, 0.0f);
    }
    TestTrue(TEXT("Forward input establishes powered thrust"), HasWorkRequest() && CurrentThrust() > 0.0f);
    const FVector2D Switches[] = {{0, 1}, {-1, 0}, {0, -1}, {1, 0}};
    for (const FVector2D& Move : Switches)
    {
        const auto* Rig = NozzleRigs.IsEmpty() ? nullptr : NozzleRigs[0];
        const FQuat Before = Rig ? Rig->BoneSpaceTransforms[1].GetRotation() : FQuat::Identity;
        const FVector PreviousForceAxis = ReadNozzle().LocalForceAxis;
        const float BeforeSwitch = CurrentThrust();
        Drive(Move.X, Move.Y);
        const FVector Expected = FRotator(0, 30, 0).RotateVector(FVector(Move.X, Move.Y, 0));
        TestTrue(TEXT("The new input owns the thrust direction on the first step"),
            Vehicle->GetPropulsionCommand().Direction.Equals(Expected, 0.001));
        TestTrue(TEXT("An unaligned nozzle retains positive residual thrust and its request"),
            HasWorkRequest() && CurrentThrust() > 0.0f && CurrentThrust() <= BeforeSwitch);
        TestTrue(TEXT("Switch output respects the authored N/s bound"),
            FMath::Abs(CurrentThrust() - BeforeSwitch) <= Universal->Thrust->MaxThrustChangeRateNPerSec / 60.0f + 0.01f);
        TestTrue(TEXT("The physical force axis cannot turn more than 5 degrees per fixed step"),
            FVector::DotProduct(PreviousForceAxis, ReadNozzle().LocalForceAxis) >=
            FMath::Cos(FMath::DegreesToRadians(5.01)));
        if (Rig)
        {
            TestTrue(TEXT("Switching input lets the nozzle turn gradually without moving its base"),
                Before.AngularDistance(Rig->BoneSpaceTransforms[1].GetRotation()) <= FMath::DegreesToRadians(5.01) &&
                Rig->BoneSpaceTransforms[0].Equals(UniversalRig->GetRefSkeleton().GetRefBonePose()[0]));
        }
        for (int32 Frame = 0; Frame < 25; ++Frame)
        {
            Drive(Move.X, Move.Y);
        }
        TestTrue(TEXT("The universal nozzle resumes thrust after aligning"), CurrentThrust() > 0.0f);
    }

    if (!NozzleRigs.IsEmpty() && FApp::CanEverRender())
    {
        const auto* Jets = FindObject<UInstancedStaticMeshComponent>(Vehicle, TEXT("ThrusterJets"));
        Drive(1.0f, 0.0f);
        // Consume the pending simulation update, then sample a second frame with no new step.
        Vehicle->Tick(1.0f / 120.0f);
        const uint64 Step = Sim->GetStepCount();
        TArray<FQuat> Before;
        for (const auto* Rig : NozzleRigs)
        {
            Before.Add(Rig->BoneSpaceTransforms[1].GetRotation());
        }
        TArray<FTransform> Plumes;
        for (int32 Index = 0; Jets && Index < Jets->GetInstanceCount(); ++Index)
        {
            FTransform& Plume = Plumes.AddDefaulted_GetRef();
            Jets->GetInstanceTransform(Index, Plume);
        }
        const auto& Rest = UniversalRig->GetRefSkeleton().GetRefBonePose();
        const FTransform RestNozzle = Rest[1] * Rest[0];
        int32 AlignedOutlets = 0;
        for (const auto* Rig : NozzleRigs)
        {
            const FTransform CurrentNozzle = Rig->BoneSpaceTransforms[1] * Rig->BoneSpaceTransforms[0] *
                Rig->GetRelativeTransform();
            const FVector ExitAxis = CurrentNozzle.TransformVectorNoScale(
                RestNozzle.InverseTransformVectorNoScale(-FVector::RightVector));
            for (const double X : {-58.8, 58.8})
            {
                const FVector Center = CurrentNozzle.TransformPosition(
                    RestNozzle.InverseTransformPosition(FVector(X, -89.5, 105.3)));
                AlignedOutlets += Plumes.ContainsByPredicate([&](const FTransform& Plume)
                {
                    return Plume.GetLocation().Equals(Center, 0.1) && Plume.GetUnitAxis(EAxis::X).Equals(ExitAxis, 0.001);
                });
            }
        }
        Vehicle->GatherThrusterReadings(Thrusters);
        const int32 PoweredUniversalCount = Algo::CountIf(Thrusters, [](const FBTBThrusterReading& Reading)
        {
            return Reading.Kind == BTB::Flight::EThrusterKind::Universal &&
                Reading.CurrentNewtons > 0.0f && Reading.PowerFraction > 0.0f;
        });
        TestTrue(TEXT("There are powered universal nozzles to check"), PoweredUniversalCount > 0);
        TestEqual(TEXT("Both plumes emerge along the imported exhaust face on each powered rig"),
            AlignedOutlets, 2 * PoweredUniversalCount);
        Vehicle->Tick(1.0f / 120.0f);
        bool bSamePose = true;
        for (int32 Index = 0; Index < Before.Num(); ++Index)
        {
            bSamePose &= Before[Index].Equals(NozzleRigs[Index]->BoneSpaceTransforms[1].GetRotation(), 1e-5);
        }
        TestEqual(TEXT("The second presentation tick does not advance the simulation"), Sim->GetStepCount(), Step);
        TestTrue(TEXT("Rendering does not advance the physical nozzle between fixed steps"),
            bSamePose);
        TestTrue(TEXT("Thrust remains visible between physics steps"),
            Jets && !Plumes.IsEmpty() && Jets->GetInstanceCount() == Plumes.Num());
        bool bPlumeTurned = false;
        for (int32 Index = 0; Jets && Index < Plumes.Num(); ++Index)
        {
            FTransform After;
            if (Jets->GetInstanceTransform(Index, After) &&
                !After.GetUnitAxis(EAxis::X).Equals(Plumes[Index].GetUnitAxis(EAxis::X), 0.001))
            {
                bPlumeTurned = true;
            }
        }
        TestFalse(TEXT("Exhaust preserves the physical nozzle direction between steps"), bPlumeTurned);
    }
    for (int32 Frame = 0; Frame < 180; ++Frame)
    {
        Drive(1.0f, 0.0f);
    }
    const float BeforePowerLoss = CurrentThrust();
    TestTrue(TEXT("The universal load can be disabled"), Vehicle->SetPowerNodeEnabled(ThrusterNode, false));
    Drive(1.0f, 0.0f);
    Drive(1.0f, 0.0f);
    TestTrue(TEXT("Disabling the load ramps down instead of clearing thrust"),
        CurrentThrust() > 0.0f && CurrentThrust() < BeforePowerLoss);
    Vehicle->SetPowerNodeEnabled(ThrusterNode, true);
    Drive(1.0f, 0.0f);
    Drive(1.0f, 0.0f);
    TestTrue(TEXT("An aligned thruster recovers when power returns"), CurrentThrust() > 0.0f);
    const float BeforeRelease = CurrentThrust();
    const float ThrottleBeforeRelease = Vehicle->GetPropulsionCommand().Throttle;
    const FVector DirectionBeforeRelease = Vehicle->GetPropulsionCommand().Direction;
    Vehicle->SetReferenceVelocityCmPerSec(FVector::ZeroVector);
    AdvanceFrame();
    TestTrue(TEXT("Releasing keeps a declining powered output"), HasWorkRequest() &&
        CurrentThrust() > 0.0f && CurrentThrust() < BeforeRelease);
    TestEqual(TEXT("Release follows the shared Unity rate"), Vehicle->GetPropulsionCommand().Throttle,
        ThrottleBeforeRelease - 2.5f / 60.0f, 0.001f);
    TestTrue(TEXT("Coasting retains the last input heading"),
        Vehicle->GetPropulsionCommand().Direction.Equals(DirectionBeforeRelease));
    const float Rate = Universal->Thrust->MaxThrustChangeRateNPerSec;
    if (!TestTrue(TEXT("Finch has a positive nozzle slew rate"), Rate > 0))
    {
        return false;
    }
    // Allow both throttle ramp and the nozzle's independent N/s limit to settle.
    const int32 SettleFrames = FMath::CeilToInt(60.f * (ThrottleBeforeRelease / Vehicle->ThrottleResponsePerSecond +
        ReadNozzle().MaximumNewtons / Rate)) + 2;
    for (int32 Frame = 0; Frame < SettleFrames; ++Frame)
    {
        AdvanceFrame();
    }
    TestFalse(TEXT("Winding down clears the load request"), HasWorkRequest());
    TestEqual(TEXT("Winding down clears thrust"), CurrentThrust(), 0.0f);

    ABTBVehicle* Disconnected = World->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), SpawnLocation + FVector(0, 0, 500),
        FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("Disconnected vehicle spawns"), Disconnected))
    {
        return false;
    }
    BTB::Design::FDesignDocument DisconnectedDesign = Vehicle->GetDesign();
    DisconnectedDesign.Parts.Last().LocalTransform.AddToTranslation(FVector(100000, 0, 0));
    FString DisconnectedError;
    AddExpectedMessage(TEXT("parts disconnected from cockpit"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
    TestTrue(TEXT("Disconnected legacy designs load with a diagnostic"),
        Disconnected->InitializeFromDesign(DisconnectedDesign, Vehicle->GetCatalog(), DisconnectedError));
    Disconnected->Destroy();
    return true;
}
#endif
