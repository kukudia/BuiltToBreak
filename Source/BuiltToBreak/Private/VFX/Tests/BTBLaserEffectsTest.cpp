// Verifies visible hit/miss contracts, transformed endpoints and bounded ownership after GC.
#include "VFX/BTBLaserEffects.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/GarbageCollection.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBLaserEffectsTest, "BTB.VFX.LaserEndpoints",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FBTBLaserEffectsTest::RunTest(const FString& Parameters)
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
    auto* Effects = World->GetSubsystem<UBTBLaserEffects>();
    const auto* Profile = World->GetSubsystem<UBTBWorldVfx>()->GetProfile();
    if (!TestTrue(TEXT("Saved laser assets load"), Profile && Profile->LaserBeamMesh && Profile->LaserContactMesh))
    {
        return false;
    }
    auto* Actor = World->SpawnActor<AActor>();
    auto* Surface = NewObject<UStaticMeshComponent>(Actor);
    Actor->SetRootComponent(Surface);
    Surface->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Surface->RegisterComponent();
    Surface->SetWorldTransform(FTransform(FRotator(20, 30, 10), FVector(1000, 0, 0), FVector(2, 3, 4)));
    const FVector LocalPoint(50, 0, 0);
    const FVector End = Surface->GetComponentTransform().TransformPosition(LocalPoint);
    FHitResult Hit(Surface->GetOwner(), Surface, End, Surface->GetForwardVector());
    Hit.bBlockingHit = true;
    Effects->Play(FVector::ZeroVector, End, FLinearColor::Red, &Hit, nullptr, INDEX_NONE);
    const auto* Shot = Effects->GetShot(0);
    TestTrue(TEXT("Hit displays surface contact"), Shot && Shot->Contact->IsVisible());
    TestEqual(TEXT("Hit beam has no tip fade"), Shot->BeamMaterial->K2_GetScalarParameterValue(TEXT("TipFade")), 0.0f);
    Surface->AddWorldOffset(FVector(200, 300, 100));
    Surface->AddWorldRotation(FRotator(15, 70, 30));
    Effects->Tick(0.01f);
    TestTrue(TEXT("Endpoint follows a rotated nonuniformly scaled surface"),
        Shot->End.Equals(Surface->GetComponentTransform().TransformPosition(LocalPoint), 0.01));
    TestTrue(TEXT("Contact normal stays perpendicular to local surface"),
        Shot->Normal.Equals(Surface->GetForwardVector(), 0.001));
    Surface->SetWorldScale3D(FVector(-2, 3, 4));
    Effects->Tick(0.01f);
    TestTrue(TEXT("Negative scale keeps the endpoint on its local surface"),
        Shot->End.Equals(Surface->GetComponentTransform().TransformPosition(LocalPoint), 0.01));
    TestTrue(TEXT("Mirroring flips the outward normal correctly"), Shot->Normal.Equals(-Surface->GetForwardVector(), 0.001));
    const FVector LastPoint = Shot->End;
    Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Effects->Tick(0.01f);
    Surface->AddWorldOffset(FVector(1000, 0, 0));
    Effects->Tick(0.04f);
    TestTrue(TEXT("Disabled surface holds last pose and fades within 45ms"),
        Shot->End.Equals(LastPoint, 0.01) && !Shot->Beam->IsVisible());
    Effects->Play(FVector::ZeroVector, End, FLinearColor::Blue, nullptr, nullptr, INDEX_NONE);
    TestFalse(TEXT("Miss has no contact disc"), Shot->Contact->IsVisible());
    TestEqual(TEXT("Miss enables 13 percent terminal fade"), Shot->BeamMaterial->K2_GetScalarParameterValue(TEXT("TipFade")), 1.0f);
    for (int32 Index = 0; Index < Profile->LaserPoolBudget * 3; ++Index)
    {
        Effects->Play(FVector::ZeroVector, End, FLinearColor::White, nullptr, nullptr, INDEX_NONE);
    }
    TestEqual(TEXT("Burst saturates at the configured pool budget"), Effects->GetPoolSize(), Profile->LaserPoolBudget);
    Effects->Tick(1);
    Surface->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Effects->Play(FVector::ZeroVector, End, FLinearColor::Red, &Hit, nullptr, INDEX_NONE);
    TestEqual(TEXT("One hit is active before target collection"), Effects->GetActiveCount(), 1);
    Actor->Destroy();
    CollectGarbage(RF_NoFlags, true);
    Effects->Tick(0.05f);
    TestEqual(TEXT("A live shot fades safely within 45ms of target collection"), Effects->GetActiveCount(), 0);
    auto* ReusedBeam = Effects->GetShot(0)->Beam.Get();
    for (int32 Index = 0; Index < 100; ++Index)
    {
        Effects->Play(FVector::ZeroVector, End, FLinearColor::White, nullptr, nullptr, INDEX_NONE);
        Effects->Tick(1);
    }
    TestEqual(TEXT("Settled shots reuse the existing component"), Effects->GetShot(0)->Beam.Get(), ReusedBeam);
    TestEqual(TEXT("Pool remains bounded across repeated reuse"), Effects->GetPoolSize(), Profile->LaserPoolBudget);
    return true;
}
#endif
