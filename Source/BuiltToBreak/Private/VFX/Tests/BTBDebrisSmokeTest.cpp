// Exercises world-space particle ownership, vertical-speed emission, movement and eventual cleanup.
#include "VFX/BTBDebrisSmoke.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBDebrisSmokeTest, "BTB.VFX.DebrisSmoke",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBDebrisSmokeTest::RunTest(const FString& Parameters)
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
    auto* Smoke = World->GetSubsystem<UBTBDebrisSmoke>();
    const auto* Profile = World->GetSubsystem<UBTBWorldVfx>()->GetProfile();
    if (!TestTrue(TEXT("Real saved smoke mesh is configured"), Profile && Profile->DebrisSmokeMesh))
    {
        return false;
    }
    AActor* Actor = World->SpawnActor<AActor>();
    auto* Body = NewObject<UStaticMeshComponent>(Actor);
    Actor->SetRootComponent(Body);
    Actor->AddInstanceComponent(Body);
    Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Body->RegisterComponent();
    Body->SetSimulatePhysics(true);
    Body->SetEnableGravity(false);
    Smoke->Attach(*Body);
    Smoke->Tick(0.25f);
    TestEqual(TEXT("Stationary debris emits no smoke"), Smoke->GetParticleCount(), 0);
    Body->SetPhysicsLinearVelocity(FVector(Profile->DebrisSmokeFullSpeed, 0, 0));
    Smoke->Tick(0.5f);
    TestEqual(TEXT("Horizontal motion emits no smoke"), Smoke->GetParticleCount(), 0);
    Body->SetPhysicsLinearVelocity(FVector(0, 0, -Profile->DebrisSmokeFullSpeed));
    for (int32 Frame = 0; Frame < 150; ++Frame)
    {
        const uint64 Before = Smoke->GetEmittedCount(*Body);
        Smoke->Tick(0.1f);
        TestTrue(TEXT("Moving debris emits in every interval beyond the former duration"),
            Smoke->GetEmittedCount(*Body) > Before);
    }
    TestEqual(TEXT("Emitter has no elapsed-time cap"), Smoke->GetSourceCount(), 1);
    const uint64 FastStart = Smoke->GetEmittedCount(*Body);
    Smoke->Tick(0.5f);
    const uint64 Fast = Smoke->GetEmittedCount(*Body) - FastStart;
    Body->SetPhysicsLinearVelocity(FVector(0, 0, (Profile->DebrisSmokeMinimumSpeed + Profile->DebrisSmokeFullSpeed) * 0.5f));
    const uint64 SlowStart = Smoke->GetEmittedCount(*Body);
    Smoke->Tick(0.5f);
    TestTrue(TEXT("Half-speed debris has a lower spawn rate"), Smoke->GetEmittedCount(*Body) - SlowStart < Fast);
    Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
    const uint64 Stopped = Smoke->GetEmittedCount(*Body);
    for (int32 Frame = 0; Frame < 60; ++Frame)
    {
        Smoke->Tick(0.05f);
    }
    TestEqual(TEXT("Stopping reduces spawn rate to zero"), Smoke->GetEmittedCount(*Body), Stopped);
    TestEqual(TEXT("Old smoke drains while the source stays alive"), Smoke->GetParticleCount(), 0);
    Body->SetPhysicsLinearVelocity(FVector(0, 0, -Profile->DebrisSmokeFullSpeed));
    Smoke->Tick(0.25f);
    TestTrue(TEXT("Motion resumes emission without reattaching"), Smoke->GetParticleCount() > 0);
    Actor->Destroy();
    Smoke->Tick(0.1f);
    TestEqual(TEXT("Destroyed source is released"), Smoke->GetSourceCount(), 0);
    TestTrue(TEXT("Existing puffs outlive the source"), Smoke->GetParticleCount() > 0);
    for (int32 Frame = 0; Frame < 160; ++Frame)
    {
        Smoke->Tick(0.05f);
    }
    TestEqual(TEXT("World smoke naturally drains"), Smoke->GetParticleCount(), 0);

    // Force saturation cheaply, restoring the real authored asset value at scope exit.
    auto* EditableProfile = const_cast<UBTBVfxProfile*>(Profile);
    const int32 OriginalBudget = EditableProfile->DebrisSmokeParticleBudget;
    ON_SCOPE_EXIT { EditableProfile->DebrisSmokeParticleBudget = OriginalBudget; };
    EditableProfile->DebrisSmokeParticleBudget = 64;
    TArray<UStaticMeshComponent*> Sources;
    for (int32 Index = 0; Index < 8; ++Index)
    {
        auto* Debris = World->SpawnActor<AActor>();
        auto* Part = NewObject<UStaticMeshComponent>(Debris);
        Debris->SetRootComponent(Part);
        Debris->AddInstanceComponent(Part);
        Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
        Part->RegisterComponent();
        Part->SetEnableGravity(false);
        Part->SetSimulatePhysics(true);
        Part->SetPhysicsLinearVelocity(FVector(0, 0, -Profile->DebrisSmokeFullSpeed));
        Sources.Add(Part);
        Smoke->Attach(*Part);
    }
    for (int32 Interval = 0; Interval < 30; ++Interval)
    {
        TArray<uint64> Before;
        for (auto* Part : Sources)
        {
            Before.Add(Smoke->GetEmittedCount(*Part));
        }
        Smoke->Tick(0.5f);
        TestTrue(TEXT("Shared particle budget stays bounded under saturation"), Smoke->GetParticleCount() <= 64);
        for (int32 Index = 0; Index < Sources.Num(); ++Index)
        {
            TestTrue(TEXT("No emitter is starved when the shared budget fills"),
                Smoke->GetEmittedCount(*Sources[Index]) > Before[Index]);
        }
    }
    return true;
}
#endif
