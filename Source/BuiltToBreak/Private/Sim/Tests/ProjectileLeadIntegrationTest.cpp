// Checks that the production turret uses point velocities for shells and direct aim for lasers.
#if WITH_DEV_AUTOMATION_TESTS
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Sim/BTBVehicle.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBProjectileLeadIntegrationTest, "BTB.Sim.ProjectileLeadIntegration",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBProjectileLeadIntegrationTest::RunTest(const FString&)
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
    auto* Ship = World->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), FVector(0, 0, 3000),
        FRotator::ZeroRotator);
    Ship->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    Ship->PartCatalogFile.FilePath = TEXT("Config/DesignParts.json");
    FString Error;
    if (!TestTrue(TEXT("Finch initializes"), Ship->InitializeVehicle(Error)))
    {
        AddError(Error);
        return false;
    }

    AActor* Target = World->SpawnActor<AActor>();
    auto* Shape = NewObject<UBoxComponent>(Target);
    Target->SetRootComponent(Shape);
    Shape->SetBoxExtent(FVector(30));
    Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
    Shape->RegisterComponent();
    Shape->SetEnableGravity(false);
    Shape->SetSimulatePhysics(true);
    World->Tick(LEVELTICK_All, 1.f / 30.f);
    Shape->SetPhysicsLinearVelocity(FVector(0, 900, 0));
    for (const int32 Mount : {0, 2})
    {
        FTransform Muzzle;
        if (!TestTrue(TEXT("Finch has a usable laser and shell mount"), Ship->TryGetTurretMuzzle(Mount, Muzzle)))
        {
            return false;
        }
        const FVector Point = Muzzle.GetLocation() + FVector(2000, 0, 0);
        Shape->SetWorldLocation(Point, false, nullptr, ETeleportType::TeleportPhysics);
        FHitResult Hit(Target, Shape, Point, -FVector::ForwardVector);
        Hit.ImpactPoint = Point;
        for (int32 Step = 0; Step < 25; ++Step)
        {
            Ship->AimTurretAt(Mount, Hit, Muzzle);
        }
        const FVector Direction = (Point - Muzzle.GetLocation()).GetSafeNormal();
        const double Lead = (Muzzle.GetUnitAxis(EAxis::X) - Direction).Y;
        if (Mount == 0)
        {
            TestTrue(TEXT("The laser stays on the current surface"), FMath::Abs(Lead) < 0.02);
        }
        else
        {
            TestTrue(TEXT("The shell turret leads the crossing target"), Lead > 0.12);
        }
    }
    return true;
}
#endif
