// Verifies cleanup keeps real geometry briefly, removes gameplay collision and releases the actor exactly once.
#include "VFX/BTBDebrisDissolve.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBDebrisDissolveTest, "BTB.VFX.DebrisDissolve",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBDebrisDissolveTest::RunTest(const FString& Parameters)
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
    const auto* Profile = World->GetSubsystem<UBTBWorldVfx>()->GetProfile();
    if (!TestTrue(TEXT("Saved editable dissolve material is configured"), Profile && Profile->DebrisDissolveMaterial))
    {
        return false;
    }
    for (int32 Cycle = 0; Cycle < 24; ++Cycle)
    {
        auto* Actor = World->SpawnActor<AActor>();
        TWeakObjectPtr<AActor> Handle = Actor;
        auto* Mesh = NewObject<UInstancedStaticMeshComponent>(Actor);
        Actor->SetRootComponent(Mesh);
        Actor->AddInstanceComponent(Mesh);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
        Mesh->RegisterComponent();
        const FTransform Pose(FRotator(20, 35, 5), FVector(300, 50, 200), FVector(0.2, 0.8, 0.5));
        Mesh->AddInstance(Pose);
        UBTBDebrisDissolve::Schedule(*Actor, 2.0f);
        auto* Effect = Actor->FindComponentByClass<UBTBDebrisDissolve>();
        TestFalse(TEXT("Display period needs no component tick"), Effect->IsComponentTickEnabled());
        TestFalse(TEXT("Scheduled debris keeps its display period"), Effect->IsDissolving());
        UBTBDebrisDissolve::Retire(*Actor);
        UBTBDebrisDissolve::Retire(*Actor);
        TestTrue(TEXT("Retirement immediately stops gameplay collision"), !Actor->GetActorEnableCollision());
        TestTrue(TEXT("Retirement keeps the original actor visible"), Handle.IsValid() && !Actor->IsHidden());
        FTransform Actual;
        Mesh->GetInstanceTransform(0, Actual);
        TestTrue(TEXT("Instanced part pose survives retirement"), Actual.Equals(Pose, 0.001f));
        auto* Material = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
        Effect->TickComponent(Profile->DebrisDissolveSeconds * 0.5f, LEVELTICK_All, nullptr);
        TestTrue(TEXT("The real material erosion advances halfway"), Material &&
            FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("Progress")), 0.5f));
        Effect->TickComponent(Profile->DebrisDissolveSeconds, LEVELTICK_All, nullptr);
        TestFalse(TEXT("Cleanup releases the source actor within its duration"), Handle.IsValid());
    }
    return true;
}
#endif
