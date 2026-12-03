// Verifies the vehicle's part mapping and contact-to-durability path without depending on Chaos stepping
// in an automation world. The live Chaos event itself is covered by -BTBCollisionSmoke.
#include "Combat/DamageModel.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBCollisionDamageTest, "BTB.Combat.Collision",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBCollisionDamageTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Collision world"), World))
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

    ABTBVehicle* Vehicle = World->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), FVector(0.0, 0.0, 5000.0),
        FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("Vehicle spawns"), Vehicle))
    {
        return false;
    }
    Vehicle->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    Vehicle->PartCatalogFile.FilePath = TEXT("Config/DesignParts.json");
    Vehicle->bIsPlayerVehicle = true;
    Vehicle->bEnableFracture = false;
    FString Error;
    if (!TestTrue(TEXT("Vehicle initializes"), Vehicle->InitializeVehicle(Error)))
    {
        AddError(Error);
        return false;
    }

    const float MaxDurability = Vehicle->GetDamageModel().GetTotalMaxDurability();
    Vehicle->GetHull()->SetPhysicsLinearVelocity(FVector(0.0, 0.0, -500.0));
    const FVector ContactPoint = Vehicle->GetCockpitLocation();
    TestTrue(TEXT("A contact at the cockpit maps to a part"),
        Vehicle->ApplyContactForTest(ContactPoint, FVector::ZeroVector, 0.0f, true, FVector(0.0, 0.0, 2000.0)));
    Vehicle->Tick(1.0f / 60.0f);

    const float Remaining = Vehicle->GetDamageModel().GetTotalDurability();
    AddInfo(FString::Printf(TEXT("Contact: maxHull=%.1f remaining=%.1f impactJ=%.3f"), MaxDurability, Remaining,
        Vehicle->GetLastImpactEnergyJ()));
    TestTrue(TEXT("The contact path reports impact energy"), Vehicle->GetLastImpactEnergyJ() > 0.0f);
    TestTrue(TEXT("A 5 m/s contact removes durability"), Remaining < MaxDurability);
    return true;
}
#endif
