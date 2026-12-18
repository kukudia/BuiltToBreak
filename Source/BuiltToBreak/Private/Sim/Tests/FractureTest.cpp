// Verifies runtime fracture: the retained cockpit group keeps its pose, fragments inherit motion,
// and the retained hull and simulation registration shrink to the surviving part set.
#include "Sim/BTBVehicle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/GarbageCollection.h"
#include "Sim/BTBFragment.h"
#include "Build/PartArt.h"
#include "Sim/BTBHullBody.h"

namespace
{
// Finds a non-cockpit part whose removal disconnects the design into more than one component.
int32 FindArticulationPart(const BTB::Assembly::FShipBody& Body, const BTB::Design::FBlockGraph& Graph)
{
    for (int32 Removed = 0; Removed < Body.Parts.Num(); ++Removed)
    {
        if (Removed == Body.CockpitPartIndex)
        {
            continue;
        }
        TBitArray<> Visited(false, Body.Parts.Num());
        Visited[Removed] = true;
        int32 Components = 0;
        TArray<int32> Stack;
        for (int32 Root = 0; Root < Body.Parts.Num(); ++Root)
        {
            if (Visited[Root])
            {
                continue;
            }
            ++Components;
            if (Components > 1)
            {
                break;
            }
            Visited[Root] = true;
            Stack.Reset();
            Stack.Add(Root);
            while (!Stack.IsEmpty())
            {
                const int32 Current = Stack.Pop(EAllowShrinking::No);
                for (const int32 Neighbor : Graph.GetNeighbors(Current))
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
            return Removed;
        }
    }
    return INDEX_NONE;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBFractureTest, "BTB.Sim.Fracture",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBFractureTest::RunTest(const FString& Parameters)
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

    ABTBVehicle* Vehicle = World->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), FVector(0, 0, 3000),
        FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("Vehicle spawns"), Vehicle))
    {
        return false;
    }
    Vehicle->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    FString Error;
    if (!TestTrue(TEXT("Vehicle initializes"), Vehicle->InitializeVehicle(Error)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("All parts start alive"), Vehicle->GetRetainedPartCount(), 95);

    const int32 Articulation = FindArticulationPart(Vehicle->GetAssembly(), Vehicle->GetGraph());
    if (!TestTrue(TEXT("Finch has a non-cockpit articulation part"), Articulation != INDEX_NONE))
    {
        return false;
    }

    // Give the source body a motion so fragment velocity inheritance is observable.
    Vehicle->GetHull()->SetPhysicsLinearVelocity(FVector(600.0, 0.0, 0.0));
    Vehicle->GetHull()->SetPhysicsAngularVelocityInRadians(FVector(0.0, 0.0, 1.5), false);
    const FVector SourceLinear = Vehicle->GetHull()->GetPhysicsLinearVelocity();
    const FVector SourceAngular = Vehicle->GetHull()->GetPhysicsAngularVelocityInRadians();
    const FTransform SourcePose = Vehicle->GetActorTransform();
    const FVector SourceCenter = Vehicle->GetHull()->GetCenterOfMass();

    Vehicle->GetDamageModel().ApplyDamage(Articulation, 100000.0f, 0.0);
    if (!TestTrue(TEXT("Fracture runs after a destroyed part"), Vehicle->FractureDestroyedParts()))
    {
        return false;
    }
    TestTrue(TEXT("At least one fragment spawns"), Vehicle->GetFragmentCount() > 0);
    int32 FragmentPartCount = 0;
    for (const TWeakObjectPtr<ABTBFragment>& Fragment : Vehicle->GetSpawnedFragments())
    {
        FragmentPartCount += Fragment.IsValid() ? Fragment->GetPartCount() : 0;
    }
    TestTrue(TEXT("Fragments carry the detached parts"), FragmentPartCount > 0);
    TestEqual(TEXT("The retained hull loses the destroyed and detached parts"),
        Vehicle->GetRetainedPartCount(), 94 - FragmentPartCount);
    TestFalse(TEXT("The destroyed part is not alive"), Vehicle->IsPartAlive(Articulation));
    TestTrue(TEXT("The cockpit group is retained"), Vehicle->IsPartAlive(Vehicle->GetAssembly().CockpitPartIndex));
    TestEqual(TEXT("The retained hull carries the surviving part count"),
        Vehicle->GetHull()->GetActivePartIndices().Num(), Vehicle->GetRetainedPartCount());
    TestTrue(TEXT("The retained hull still has a body"), Vehicle->GetHull()->IsSimulatingPhysics());
    TestTrue(TEXT("The retained unit is registered"), Vehicle->GetUnit().Slot != INDEX_NONE);

    const ABTBFragment* Fragment = Vehicle->GetSpawnedFragments()[0].Get();
    if (!TestNotNull(TEXT("The fragment actor exists"), Fragment))
    {
        return false;
    }
    TestTrue(TEXT("The fragment carries parts"), Fragment->GetPartCount() > 0);
    const UInstancedStaticMeshComponent* FragmentVisuals = Fragment->GetVisualParts();
    TestNotNull(TEXT("The fragment owns its visual batch"), FragmentVisuals);
    if (FragmentVisuals)
    {
        TestEqual(TEXT("Fragment instances match detached parts"), BTB::PartArt::CountInstances(*FragmentVisuals),
            Fragment->GetPartCount());
        TestTrue(TEXT("Fragment reuses the hull finish"), FragmentVisuals->GetMaterial(0) != nullptr &&
            FragmentVisuals->GetMaterial(0)->GetName() == TEXT("M_HullFinish"));
        TestEqual(TEXT("Fragment preserves per-part RGB and panel data"), FragmentVisuals->PerInstanceSMCustomData.Num(),
            FragmentVisuals->GetInstanceCount() * 6);
    }
    TestTrue(TEXT("The fragment simulates physics"), Fragment->GetHull() && Fragment->GetHull()->IsSimulatingPhysics());
    TestTrue(TEXT("The fragment keeps the source pose"), Fragment->GetActorTransform().GetLocation().Equals(
        SourcePose.GetLocation(), 1.0));
    const FVector FragmentVelocity = Fragment->GetHull()->GetPhysicsLinearVelocity();
    const FVector ExpectedFragmentVelocity = SourceLinear +
        FVector::CrossProduct(SourceAngular, Fragment->GetHull()->GetCenterOfMass() - SourceCenter);
    TestTrue(TEXT("Fragment inherits velocity at its new center"), FragmentVelocity.Equals(ExpectedFragmentVelocity, 1.0));
    const FVector ExpectedRetainedVelocity = SourceLinear +
        FVector::CrossProduct(SourceAngular, Vehicle->GetHull()->GetCenterOfMass() - SourceCenter);
    TestTrue(TEXT("Retained hull inherits velocity at its new center"),
        Vehicle->GetHull()->GetPhysicsLinearVelocity().Equals(ExpectedRetainedVelocity, 1.0));
    TestTrue(TEXT("The fragment inherits angular velocity"),
        Fragment->GetHull()->GetPhysicsAngularVelocityInRadians().Size() > 0.0);
    AddInfo(FString::Printf(TEXT("Fracture: articulated part %d, retained %d, fragments %d, source v=(%.0f,%.0f,%.0f) w=(%.2f,%.2f,%.2f)"),
        Articulation, Vehicle->GetRetainedPartCount(), Vehicle->GetFragmentCount(),
        SourceLinear.X, SourceLinear.Y, SourceLinear.Z, SourceAngular.X, SourceAngular.Y, SourceAngular.Z));

    // A second call without new destruction must be a no-op.
    const int32 FragmentCount = Vehicle->GetFragmentCount();
    TestFalse(TEXT("A repeat fracture without new damage is a no-op"), Vehicle->FractureDestroyedParts());
    TestEqual(TEXT("The no-op keeps the fragment count"), Vehicle->GetFragmentCount(), FragmentCount);

    // Two weapon lethals in one step must share a commit and keep earlier debris out of the plan.
    TArray<int32> NextTargets;
    for (const int32 PartIndex : Vehicle->GetHull()->GetActivePartIndices())
    {
        if (PartIndex != Vehicle->GetAssembly().CockpitPartIndex)
        {
            NextTargets.Add(PartIndex);
            if (NextTargets.Num() == 2)
            {
                break;
            }
        }
    }
    if (!TestEqual(TEXT("The retained hull has two eligible targets"), NextTargets.Num(), 2))
    {
        return false;
    }
    for (const int32 Target : NextTargets)
    {
        const FVector WorldHit = Vehicle->GetActorTransform().TransformPosition(
            Vehicle->GetAssembly().Parts[Target].Box.CenterCm);
        TestTrue(TEXT("The weapon damages a currently owned part"), Vehicle->ApplyWeaponHit(WorldHit, 100000.0f, 1.0));
    }
    TestEqual(TEXT("Weapon damage queues both removals"), Vehicle->GetDamageModel().GetNewlyDestroyed().Num(), 2);
    TestTrue(TEXT("Hit parts stay present until the next pre-physics tick"), Vehicle->IsPartAlive(NextTargets[0]));
    Vehicle->Tick(1.0f / 60.0f);
    int32 PublishedParts = Vehicle->GetRetainedPartCount();
    for (const TWeakObjectPtr<ABTBFragment>& PublishedFragment : Vehicle->GetSpawnedFragments())
    {
        PublishedParts += PublishedFragment.IsValid() ? PublishedFragment->GetPartCount() : 0;
    }
    TestEqual(TEXT("Both hits commit without resurrecting earlier debris"), PublishedParts, 92);
    TestFalse(TEXT("No second commit is pending"), Vehicle->FractureDestroyedParts());

    // Drive the authored cockpit explosion through the production path. A second Finch sits inside the
    // authored 10 m blast radius so the test observes both Chaos impulse and collision protection.
    ABTBVehicle* BlastTarget = World->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(),
        FVector(600, 0, 3000), FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("Blast target spawns"), BlastTarget))
    {
        return false;
    }
    BlastTarget->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    if (!TestTrue(TEXT("Blast target initializes"), BlastTarget->InitializeVehicle(Error)))
    {
        AddError(Error);
        return false;
    }
    BlastTarget->SetActorLocation(Vehicle->GetCockpitLocation() + FVector(500.0, 0.0, 0.0), false,
        nullptr, ETeleportType::TeleportPhysics);
    BlastTarget->GetHull()->SetPhysicsLinearVelocity(FVector::ZeroVector);
    BlastTarget->GetHull()->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector, false);
    const FVector TargetVelocityBefore = BlastTarget->GetHull()->GetPhysicsLinearVelocity();
    TArray<float> TargetHealth;
    for (const auto& Part : BlastTarget->GetAssembly().Parts)
    {
        TargetHealth.Add(BlastTarget->GetDamageModel().GetDurability(Part.PartIndex));
    }
    const FVector CockpitHit = Vehicle->GetCockpitLocation();
    TestTrue(TEXT("The production weapon path destroys the source cockpit"),
        Vehicle->ApplyWeaponHit(CockpitHit, 1000000.0f, 0.0));
    TestTrue(TEXT("The source cockpit has an enabled authored explosion"),
        Vehicle->IsCockpitDestroyed() &&
        Vehicle->GetAssembly().Parts[Vehicle->GetAssembly().CockpitPartIndex].Explosion.bEnabled);
    Vehicle->ReleaseDestroyedHull();
    for (const auto& Part : BlastTarget->GetAssembly().Parts)
    {
        TestEqual(TEXT("The blast does not directly damage the nearby ship"),
            BlastTarget->GetDamageModel().GetDurability(Part.PartIndex), TargetHealth[Part.PartIndex]);
    }
    World->Tick(LEVELTICK_All, 1.0f / 60.0f);
    const FVector TargetVelocityAfter = BlastTarget->GetHull()->GetPhysicsLinearVelocity();
    AddInfo(FString::Printf(TEXT("Blast probe ship: %.1f cm/s velocity change, %d parts checked"),
        (TargetVelocityAfter - TargetVelocityBefore).Size(), TargetHealth.Num()));
    TestTrue(TEXT("Cockpit destruction emits its authored blast impulse"),
        (TargetVelocityAfter - TargetVelocityBefore).Size() > 0.1f);
    TestTrue(TEXT("Explosion impulse respects the authored 50 m/s speed-change cap"),
        TargetVelocityAfter.Size() <= 5000.0f + 1.0f);

    const int32 ProtectedPart = BlastTarget->GetHull()->GetActivePartIndices()[0];
    TestFalse(TEXT("Explosion protection blocks collision damage during its one second window"),
        BlastTarget->GetDamageModel().ApplyCollisionEnergy(ProtectedPart, 500.0f, 210.0f, 1.0f, 0.5));
    TestTrue(TEXT("Collision damage resumes after explosion protection expires"),
        BlastTarget->GetDamageModel().ApplyCollisionEnergy(ProtectedPart, 500.0f, 210.0f, 1.0f, 1.1));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBFragmentGcRefitTest, "BTB.Sim.FragmentGcRefit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBFragmentGcRefitTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    auto* Vehicle = World->SpawnActor<ABTBVehicle>();
    Vehicle->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    FString Error;
    if (!TestTrue(TEXT("GC probe vehicle initializes"), Vehicle->InitializeVehicle(Error)))
    {
        AddError(Error);
        return false;
    }
    const int32 Articulation = FindArticulationPart(Vehicle->GetAssembly(), Vehicle->GetGraph());
    if (!TestTrue(TEXT("GC probe has articulation"), Articulation != INDEX_NONE))
    {
        return false;
    }
    const FTransform Dock(FVector(0, 0, 100000));
    for (int32 Cycle = 0; Cycle < 20; ++Cycle)
    {
        Vehicle->GetDamageModel().ApplyDamage(Articulation, 100000, Cycle);
        TestTrue(TEXT("Repeated fracture produces debris"), Vehicle->FractureDestroyedParts());
        TestTrue(TEXT("Debris is live before expiry"), Vehicle->GetFragmentCount() > 0);
        for (const auto& Entry : Vehicle->GetSpawnedFragments())
        {
            if (auto* Fragment = Entry.Get())
            {
                Fragment->Destroy();
            }
        }
        CollectGarbage(RF_NoFlags, true);
        TestEqual(TEXT("GC removes expired debris without retaining it"), Vehicle->GetFragmentCount(), 0);
        TestTrue(TEXT("Dock quote survives collected debris"), Vehicle->GetDockRefitQuote(1, 10000) > 0);
        Vehicle->GetHull()->SetSimulatePhysics(false);
        TestTrue(TEXT("Dock refit restores after collected debris"), Vehicle->RefitAtDock(Dock, Error));
        TestEqual(TEXT("Refit restores all authored parts"), Vehicle->GetRetainedPartCount(), 95);
        TestTrue(TEXT("No debris handle accumulation after refit"), Vehicle->GetSpawnedFragments().IsEmpty());
    }
    return true;
}
#endif
