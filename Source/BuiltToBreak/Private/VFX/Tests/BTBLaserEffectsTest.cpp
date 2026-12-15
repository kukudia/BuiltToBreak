// Verifies hit/miss contracts, target-local contact/spark tracking, muzzle tracking and bounded ownership.
#include "VFX/BTBLaserEffects.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NiagaraComponent.h"
#include "Sim/BTBVehicle.h"
#include "UObject/GarbageCollection.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"

namespace
{
int32 FindActiveShot(const UBTBLaserEffects& Effects)
{
    for (int32 Index = 0; Index < Effects.GetPoolSize(); ++Index)
    {
        if (const auto* Shot = Effects.GetShot(Index); Shot && Shot->Remaining > 0)
        {
            return Index;
        }
    }
    return INDEX_NONE;
}

int32 FindShotByMount(const UBTBLaserEffects& Effects, int32 Mount)
{
    for (int32 Index = 0; Index < Effects.GetPoolSize(); ++Index)
    {
        if (const auto* Shot = Effects.GetShot(Index); Shot && Shot->Remaining > 0 && Shot->Mount == Mount)
        {
            return Index;
        }
    }
    return INDEX_NONE;
}
}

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
    auto* Vfx = World->GetSubsystem<UBTBWorldVfx>();
    const auto* Profile = Vfx->GetProfile();
    if (!TestTrue(TEXT("Saved laser assets load"), Profile && Profile->LaserBeamMesh && Profile->LaserContactMesh))
    {
        return false;
    }
    TestFalse(TEXT("Saved build hides muzzle flashes"), Profile->bShowMuzzleEffects);
    TestFalse(TEXT("Saved build hides hit flashes"), Profile->bShowHitEffects);
    TestEqual(TEXT("Saved laser pool covers staggered structure turrets"), Profile->LaserPoolBudget, 256);
    TestTrue(TEXT("Saved muzzle budget is bounded"), Profile->MuzzleEffectBudget >= 1 && Profile->MuzzleEffectBudget <= 256);
    auto* EditableProfile = const_cast<UBTBVfxProfile*>(Profile);
    const bool OriginalShowHit = EditableProfile->bShowHitEffects;
    const bool OriginalShowMuzzle = EditableProfile->bShowMuzzleEffects;
    ON_SCOPE_EXIT
    {
        EditableProfile->bShowHitEffects = OriginalShowHit;
        EditableProfile->bShowMuzzleEffects = OriginalShowMuzzle;
    };
    // Exercise the tracked presentation path even though the shipped build keeps both toggles off.
    EditableProfile->bShowHitEffects = true;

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
    // Muzzle toggle is still off: contact tracks while no muzzle burst is spawned.
    Vfx->PlayLaser(FVector::ZeroVector, End, FLinearColor::Red, &Hit, nullptr, INDEX_NONE);
    const auto* Shot = Effects->GetShot(0);
    TestTrue(TEXT("Hit displays surface contact"), Shot && Shot->Contact->IsVisible());
    TestEqual(TEXT("Hidden muzzle toggle suppresses the muzzle burst"), Vfx->GetMuzzleBurstCount(), 0);
    TestEqual(TEXT("Hit beam has no tip fade"), Shot->BeamMaterial->K2_GetScalarParameterValue(TEXT("TipFade")), 0.0f);
    TestTrue(TEXT("Contact disc sits on the struck surface"),
        Shot->Contact->GetComponentLocation().Equals(End + Hit.ImpactNormal * 1.8f, 0.1) &&
        Shot->Contact->GetForwardVector().Equals(Hit.ImpactNormal, 0.001));
    Surface->AddWorldOffset(FVector(200, 300, 100));
    Surface->AddWorldRotation(FRotator(15, 70, 30));
    Effects->Tick(0.01f);
    TestTrue(TEXT("Endpoint follows a rotated nonuniformly scaled surface"),
        Shot->End.Equals(Surface->GetComponentTransform().TransformPosition(LocalPoint), 0.01));
    TestTrue(TEXT("Contact normal stays perpendicular to local surface"),
        Shot->Normal.Equals(Surface->GetForwardVector(), 0.001));
    TestTrue(TEXT("Contact disc follows the moved hit surface"),
        Shot->Contact->GetComponentLocation().Equals(Shot->End + Shot->Normal * 1.8f, 0.1) &&
        Shot->Contact->GetForwardVector().Equals(Shot->Normal, 0.001));
    {
        FTransform SparkPose;
        const FQuat Rotation = Shot->Normal.Rotation().Quaternion();
        const FVector SparkDirection = Rotation.RotateVector(FVector(0.7f, 1.0f, 0.0f).GetSafeNormal());
        if (TestTrue(TEXT("Spark batch resolves"), Shot->Sparks->GetInstanceTransform(0, SparkPose, true)))
        {
            TestTrue(TEXT("Sparks follow the moved impact point"),
                SparkPose.GetLocation().Equals(Shot->End + Shot->Normal * 2 + SparkDirection * Shot->Age * 700, 0.1));
        }
    }
    Surface->SetWorldScale3D(FVector(-2, 3, 4));
    Effects->Tick(0.01f);
    TestTrue(TEXT("Negative scale keeps the endpoint on its local surface"),
        Shot->End.Equals(Surface->GetComponentTransform().TransformPosition(LocalPoint), 0.01));
    TestTrue(TEXT("Mirroring flips the outward normal correctly"), Shot->Normal.Equals(-Surface->GetForwardVector(), 0.001));
    TestTrue(TEXT("Contact disc tracks the mirrored surface"),
        Shot->Contact->GetComponentLocation().Equals(Shot->End + Shot->Normal * 1.8f, 0.1));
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

    // Structure emplacements pass a stable non-negative Mount key with a null Shooter.
    auto* BaseActor = World->SpawnActor<AActor>();
    auto* BaseSurface = NewObject<UStaticMeshComponent>(BaseActor);
    BaseActor->SetRootComponent(BaseSurface);
    BaseSurface->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    BaseSurface->RegisterComponent();
    BaseSurface->SetWorldTransform(FTransform(FRotator(0, 0, 0), FVector(2000, 0, 0), FVector(1)));
    const auto BaseHitAt = [BaseSurface, LocalPoint]()
    {
        const FVector Point = BaseSurface->GetComponentTransform().TransformPosition(LocalPoint);
        FHitResult Result(BaseSurface->GetOwner(), BaseSurface, Point, BaseSurface->GetForwardVector());
        Result.bBlockingHit = true;
        return Result;
    };
    FHitResult BaseHit = BaseHitAt();
    const FVector BaseStart(1500, 0, 100);
    Effects->Play(FVector::ZeroVector, BaseHit.ImpactPoint, FLinearColor::White, nullptr, nullptr, INDEX_NONE);
    const int32 CoordinateSlot = FindActiveShot(*Effects);
    Effects->Play(BaseStart, BaseHit.ImpactPoint, FLinearColor::Green, &BaseHit, nullptr, 17);
    const int32 StructureSlot = FindShotByMount(*Effects, 17);
    TestTrue(TEXT("Structure emplacement gets its own stable slot"),
        CoordinateSlot != INDEX_NONE && StructureSlot != INDEX_NONE && StructureSlot != CoordinateSlot);
    TestTrue(TEXT("Coordinate-only feedback stays intact beside the structure shot"),
        Effects->GetShot(CoordinateSlot)->Remaining > 0);
    const auto* StructureShot = Effects->GetShot(StructureSlot);
    TestTrue(TEXT("Structure beam starts at the emplacement muzzle"),
        StructureShot && StructureShot->Start.Equals(BaseStart, 0.01) && StructureShot->bHit);
    BaseSurface->AddWorldOffset(FVector(120, 80, 40), false, nullptr, ETeleportType::TeleportPhysics);
    Effects->Tick(0.01f);
    const FVector MovedBasePoint = BaseSurface->GetComponentTransform().TransformPosition(LocalPoint);
    TestTrue(TEXT("Structure shot endpoint follows the moved target"),
        StructureShot->End.Equals(MovedBasePoint, 0.01) && StructureShot->Start.Equals(BaseStart, 0.01));
    TestTrue(TEXT("Structure contact sits on the moved target surface"),
        StructureShot->Contact->GetComponentLocation().Equals(StructureShot->End + StructureShot->Normal * 1.8f, 0.1));
    BaseHit = BaseHitAt();
    Effects->Play(BaseStart, BaseHit.ImpactPoint, FLinearColor::Green, &BaseHit, nullptr, 17);
    TestTrue(TEXT("Repeated structure feedback reuses its mount slot"),
        FindShotByMount(*Effects, 17) == StructureSlot && Effects->GetActiveCount() == 2);

    // Muzzle bursts follow the live turret muzzle once the temporary toggle is enabled.
    EditableProfile->bShowMuzzleEffects = true;
    auto* Shooter = World->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), FVector(0, 0, 3000), FRotator::ZeroRotator);
    Shooter->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    FString Error;
    if (!TestTrue(TEXT("Finch initializes for muzzle tracking"), Shooter->InitializeVehicle(Error)))
    {
        AddError(Error);
        return false;
    }
    for (int32 Mount = 0; Mount < Shooter->GetTurretMountsLocal().Num(); ++Mount)
    {
        Shooter->SetTurretTargetAvailable(Mount, true);
    }
    World->Tick(LEVELTICK_All, 1.0f / 30.0f);
    BTB::Presentation::FTurretMuzzlePoses Muzzles;
    if (!TestTrue(TEXT("Laser mount resolves a muzzle"), Shooter->TryGetTurretMuzzles(0, Muzzles) && !Muzzles.IsEmpty()))
    {
        return false;
    }
    const FVector LaserStart = Muzzles[0].GetLocation();
    Vfx->PlayLaser(LaserStart, MovedBasePoint, FLinearColor(0.1f, 0.85f, 1.0f), &BaseHit, Shooter, 0);
    TestEqual(TEXT("Live shooter spawns one tracked muzzle burst"), Vfx->GetMuzzleBurstCount(), 1);
    const UNiagaraComponent* LaserBurst = Vfx->GetMuzzleBurst(0);
    TestTrue(TEXT("Laser muzzle burst starts on the live muzzle"),
        LaserBurst && LaserBurst->GetComponentLocation().Equals(LaserStart, 0.5));
    Shooter->AddActorWorldOffset(FVector(0, 120, 0), false, nullptr, ETeleportType::TeleportPhysics);
    Vfx->Tick(0.02f);
    Effects->Tick(0.02f);
    Shooter->TryGetTurretMuzzles(0, Muzzles);
    TestTrue(TEXT("Laser muzzle burst follows the moved turret muzzle"),
        LaserBurst && LaserBurst->GetComponentLocation().Equals(Muzzles[0].GetLocation(), 0.5));
    const int32 LiveLaserSlot = FindShotByMount(*Effects, 0);
    TestTrue(TEXT("Laser beam origin tracks the same live muzzle"),
        LiveLaserSlot != INDEX_NONE &&
        Effects->GetShot(LiveLaserSlot)->Start.Equals(Muzzles[0].GetLocation(), 0.5));
    if (!TestTrue(TEXT("Shell mount resolves a muzzle"), Shooter->TryGetTurretMuzzles(2, Muzzles) && !Muzzles.IsEmpty()))
    {
        return false;
    }
    auto* Tracer = Vfx->StartShell(Muzzles[0].GetLocation(), Muzzles[0].GetUnitAxis(EAxis::X),
        FLinearColor::Red, Shooter, 2);
    TestTrue(TEXT("Shell shot still returns a tracer"), Tracer != nullptr);
    TestEqual(TEXT("Shell shot adds a tracked cannon muzzle burst"), Vfx->GetMuzzleBurstCount(), 2);
    const UNiagaraComponent* CannonBurst = Vfx->GetMuzzleBurst(1);
    TestTrue(TEXT("Cannon muzzle burst starts on the shell muzzle"),
        CannonBurst && CannonBurst->GetComponentLocation().Equals(Muzzles[0].GetLocation(), 0.5));
    Shooter->AddActorWorldOffset(FVector(0, -80, 0), false, nullptr, ETeleportType::TeleportPhysics);
    Vfx->Tick(0.02f);
    Shooter->TryGetTurretMuzzles(2, Muzzles);
    TestTrue(TEXT("Cannon muzzle burst follows the moved shell muzzle"),
        CannonBurst && CannonBurst->GetComponentLocation().Equals(Muzzles[0].GetLocation(), 0.5));
    const int32 PoolBeforeDestroy = Effects->GetPoolSize();
    TestTrue(TEXT("Muzzle bursts stay within the configured budget"),
        Vfx->GetMuzzleBurstCount() <= Profile->MuzzleEffectBudget);
    const FVector LastMuzzlePose = LaserBurst->GetComponentLocation();
    Shooter->Destroy();
    Vfx->Tick(0.05f);
    TestTrue(TEXT("Destroyed shooter leaves the muzzle burst at its last pose without leaking"),
        Vfx->GetMuzzleBurstCount() == 2 && LaserBurst->GetComponentLocation().Equals(LastMuzzlePose, 0.1));
    Vfx->Tick(3.0f);
    TestEqual(TEXT("Muzzle bursts release after their bounded lifetime"), Vfx->GetMuzzleBurstCount(), 0);
    TestEqual(TEXT("Shooter removal does not grow the laser pool"), Effects->GetPoolSize(), PoolBeforeDestroy);
    if (Tracer)
    {
        Tracer->DestroyComponent();
    }
    Effects->Tick(1.0f);

    // Shipped state: both flashes hidden while the beam and tracer paths stay visible.
    EditableProfile->bShowHitEffects = false;
    EditableProfile->bShowMuzzleEffects = false;
    const FVector HiddenEnd = BaseSurface->GetComponentTransform().TransformPosition(LocalPoint);
    FHitResult HiddenHit(BaseSurface->GetOwner(), BaseSurface, HiddenEnd, BaseSurface->GetForwardVector());
    HiddenHit.bBlockingHit = true;
    Vfx->PlayLaser(BaseStart, HiddenEnd, FLinearColor::Red, &HiddenHit, nullptr, 17);
    const int32 HiddenSlot = FindActiveShot(*Effects);
    const auto* HiddenShot = Effects->GetShot(HiddenSlot);
    TestTrue(TEXT("Beam stays visible with muzzle and hit flashes hidden"),
        HiddenShot && HiddenShot->Beam->IsVisible() && HiddenShot->Start.Equals(BaseStart, 0.01));
    TestFalse(TEXT("Hit contact hidden by bShowHitEffects"), HiddenShot && HiddenShot->Contact->IsVisible());
    TestFalse(TEXT("Hit sparks hidden by bShowHitEffects"), HiddenShot && HiddenShot->Sparks->IsVisible());
    TestEqual(TEXT("No muzzle burst while bShowMuzzleEffects is off"), Vfx->GetMuzzleBurstCount(), 0);

    // A live shot fades safely when its target actor is collected, then components are reused.
    Effects->Tick(1.0f);
    BaseSurface->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    const FVector CurrentEnd = BaseSurface->GetComponentTransform().TransformPosition(LocalPoint);
    FHitResult CurrentHit(BaseSurface->GetOwner(), BaseSurface, CurrentEnd, BaseSurface->GetForwardVector());
    CurrentHit.bBlockingHit = true;
    Effects->Play(FVector::ZeroVector, CurrentEnd, FLinearColor::Red, &CurrentHit, nullptr, INDEX_NONE);
    TestEqual(TEXT("One hit is active before target collection"), Effects->GetActiveCount(), 1);
    BaseActor->Destroy();
    Actor->Destroy();
    CollectGarbage(RF_NoFlags, true);
    Effects->Tick(0.05f);
    TestEqual(TEXT("A live shot fades safely within 45ms of target collection"), Effects->GetActiveCount(), 0);
    auto* ReusedBeam = Effects->GetShot(0)->Beam.Get();
    for (int32 Index = 0; Index < 100; ++Index)
    {
        Effects->Play(FVector::ZeroVector, CurrentEnd, FLinearColor::White, nullptr, nullptr, INDEX_NONE);
        Effects->Tick(1);
    }
    TestEqual(TEXT("Settled shots reuse the existing component"), Effects->GetShot(0)->Beam.Get(), ReusedBeam);
    TestEqual(TEXT("Pool remains bounded across repeated reuse"), Effects->GetPoolSize(), Profile->LaserPoolBudget);
    return true;
}
#endif
