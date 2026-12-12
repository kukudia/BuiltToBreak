// Exercises world-space particle ownership, initial slow-debris smoke, movement and eventual cleanup.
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
    TestTrue(TEXT("Slow debris emits an initial plume"), Smoke->GetParticleCount() > 0);
    Body->SetPhysicsLinearVelocity(FVector(1200, 0, 0));
    Smoke->Tick(0.25f);
    const int32 MovingCount = Smoke->GetParticleCount();
    TestTrue(TEXT("Moving debris adds a visible trail"), MovingCount > 2);
    TestTrue(TEXT("Particle count stays inside the shared budget"), MovingCount <= Profile->DebrisSmokeParticleBudget);
    Actor->Destroy();
    Smoke->Tick(0.1f);
    TestEqual(TEXT("Source destruction leaves emitted smoke alive"), Smoke->GetParticleCount(), MovingCount);
    for (int32 Frame = 0; Frame < 160; ++Frame)
    {
        Smoke->Tick(0.05f);
    }
    TestEqual(TEXT("World smoke naturally expires after its source disappears"), Smoke->GetParticleCount(), 0);
    return true;
}
#endif
