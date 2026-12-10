// Reloads the real Data Asset and measures the result in an isolated Chaos game world.
#if WITH_DEV_AUTOMATION_TESTS

#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "Sim/Physics/BTBPhysicsDebugProfile.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBPhysicsDebugProfileTest, "BTB.Sim.PhysicsDebugProfile",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBPhysicsDebugProfileTest::RunTest(const FString& Parameters)
{
    auto* Asset = LoadObject<UBTBPhysicsDebugProfile>(nullptr, UBTBPhysicsDebugProfile::ObjectPath);
    if (!TestNotNull(TEXT("Reload the editable physics profile"), Asset))
    {
        return false;
    }

    auto* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };

    // Simulate Details edits in memory only, then restore the source asset before the next world starts.
    {
        TGuardValue<bool> GravityOverride(Asset->bOverrideGravity, true);
        TGuardValue<float> Gravity(Asset->GravityZ, -300.0f);
        TGuardValue<float> Linear(Asset->LinearDampingScale, 2.0f);
        TGuardValue<float> Angular(Asset->AngularDampingScale, 0.5f);
        TGuardValue<bool> SolverOverride(Asset->bOverrideSolverIterations, true);
        TGuardValue<int32> Position(Asset->PositionIterations, 13);
        TGuardValue<int32> Velocity(Asset->VelocityIterations, 4);
        World->BeginPlay();
        World->GetWorldSettings()->NotifyBeginPlay();
    }
    TestEqual(TEXT("Flight sees the configured world gravity"), World->GetGravityZ(), -300.0f);

    auto* Ship = World->SpawnActor<ABTBVehicle>(FVector(5000, 0, 4000), FRotator::ZeroRotator);
    Ship->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    FString Error;
    if (!TestTrue(TEXT("Initialize a production hull after world start"), Ship->InitializeVehicle(Error)))
    {
        AddError(Error);
        return false;
    }
    const auto* Hull = Ship->GetHull();
    TestEqual(TEXT("Ship linear damping is scaled"), Hull->GetLinearDamping(), 3.0f);
    TestEqual(TEXT("Ship angular damping is scaled"), Hull->GetAngularDamping(), 1.0f);
    TestEqual(TEXT("Ship position iteration override"), Hull->GetBodyInstance()->GetPositionSolverIterationCount(), 13);
    TestEqual(TEXT("Ship velocity iteration override"), Hull->GetBodyInstance()->GetVelocitySolverIterationCount(), 4);

    auto* Probe = World->SpawnActor<AActor>();
    auto* Ball = NewObject<USphereComponent>(Probe);
    Probe->SetRootComponent(Ball);
    Ball->SetWorldLocation(FVector(0, 0, 4000));
    Ball->SetCollisionProfileName(TEXT("PhysicsActor"));
    Ball->SetLinearDamping(0.0f);
    Ball->SetSimulatePhysics(true);
    Ball->RegisterComponent();
    // A synchronous editor test advances only one engine frame, even if it calls World->Tick repeatedly.
    constexpr float Dt = 1.0f / 60.0f;
    World->Tick(LEVELTICK_All, Dt);
    const double Speed = Ball->GetPhysicsLinearVelocity().Z;
    TestTrue(FString::Printf(TEXT("One 60 Hz Chaos step applies -300 cm/s^2 (got %.2f cm/s)"), Speed),
        FMath::IsNearlyEqual(Speed, -5.0, 0.5));
    return true;
}
#endif
