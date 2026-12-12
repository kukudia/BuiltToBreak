// Drives production firing against cooked Chaos query shapes using the mixed-weapon Finch fixture.
#include "Sim/TurretFire.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "VFX/BTBLaserEffects.h"
#include "VFX/BTBWorldVfx.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBTurretFireTest, "BTB.Sim.TurretFire",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBTurretFireTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Shell test world"), World))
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

    auto* Shooter = World->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), FVector(0, 0, 3000),
        FRotator::ZeroRotator);
    Shooter->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/Finch.design.json");
    FString Error;
    if (!TestTrue(TEXT("Finch initializes"), Shooter->InitializeVehicle(Error)))
    {
        AddError(Error);
        return false;
    }
    if (!TestEqual(TEXT("Fixture provides four mounts"), Shooter->GetTurretMountsLocal().Num(), 4))
    {
        return false;
    }
    for (int32 Mount = 0; Mount < 4; ++Mount)
    {
        Shooter->SetTurretTargetAvailable(Mount, true);
    }
    World->Tick(LEVELTICK_All, 1.0f / 30.0f);
    // Give the hull a lateral velocity. The single shell must meet a narrow plate displaced
    // from the direct line of sight by the inherited motion.
    Shooter->GetHull()->SetPhysicsLinearVelocity(FVector(0, 420, 0));
    const auto AddPlate = [World](const FVector& Position, double HalfWidth)
    {
        AActor* Plate = World->SpawnActor<AActor>();
        auto* Collision = NewObject<UBoxComponent>(Plate);
        Plate->SetRootComponent(Collision);
        Collision->SetBoxExtent(FVector(0.5, HalfWidth, 30));
        Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Collision->SetCollisionResponseToAllChannels(ECR_Block);
        Collision->SetWorldLocation(Position);
        Collision->RegisterComponent();
        return Plate;
    };

    BTB::Combat::FTurretFire Fire;
    TArray<FHitResult> Hits;
    FVector LastImpulse = FVector::ZeroVector;
    float LastDamage = 0;
    const auto Record = [&](const FHitResult& Hit, float Damage, const FVector& Impulse)
    {
        Hits.Add(Hit);
        LastDamage = Damage;
        LastImpulse = Impulse;
    };
    const double Now = World->GetTimeSeconds();
    const FLinearColor Color = FLinearColor::White;
    BTB::Presentation::FTurretMuzzlePoses Muzzles;

    Shooter->TryGetTurretMuzzles(0, Muzzles);
    AActor* LaserPlate = AddPlate(Muzzles[0].TransformPosition(FVector(1600, 0, 0)), 80);
    TestTrue(TEXT("Laser fires"), Fire.Fire(*Shooter, 0, Now, Color, Record));
    TestTrue(TEXT("Laser reaches the blocker immediately"), Hits.Num() == 1 && Hits[0].GetActor() == LaserPlate);
    TestEqual(TEXT("Laser damage at full power"), LastDamage, 12.0f);
    TestTrue(TEXT("Laser has no impulse"), LastImpulse.IsZero());
    TestFalse(TEXT("A mount cannot fire again during its cooldown"), Fire.Fire(*Shooter, 0, Now + 0.1, Color, Record));
    auto* LaserEffects = World->GetSubsystem<UBTBLaserEffects>();
    const auto* Shot = LaserEffects->GetShot(0);
    if (TestNotNull(TEXT("Production fire presents a tracked shot"), Shot))
    {
        const FVector OldStart = Shot->Start;
        const FVector OldPosition = Shooter->GetActorLocation();
        Shooter->AddActorWorldOffset(FVector(0, 100, 0), false, nullptr, ETeleportType::TeleportPhysics);
        LaserEffects->Tick(0.01f);
        Shooter->TryGetTurretMuzzles(0, Muzzles);
        TestTrue(TEXT("Laser origin follows the moving live muzzle"),
            Shot->Start.Equals(Muzzles[0].GetLocation(), 0.01) && !Shot->Start.Equals(OldStart, 1));
        const int32 PoolSize = LaserEffects->GetPoolSize();
        World->GetSubsystem<UBTBWorldVfx>()->PlayLaser(Shot->Start, Shot->End, Color, &Hits[0], Shooter, 0);
        TestEqual(TEXT("Repeated feedback on one mount reuses its pool slot"), LaserEffects->GetPoolSize(), PoolSize);
        Shooter->SetActorLocation(OldPosition, false, nullptr, ETeleportType::TeleportPhysics);
    }
    LaserPlate->Destroy();
    LaserEffects->Tick(0.05f);
    TestEqual(TEXT("Destroyed production blocker fades its shot"), LaserEffects->GetActiveCount(), 0);

    Hits.Reset();
    Shooter->TryGetTurretMuzzles(2, Muzzles);
    AActor* ThinPlate = AddPlate(Muzzles[0].TransformPosition(FVector(2100, 210, 0)), 12);
    AActor* BehindPlate = AddPlate(Muzzles[0].TransformPosition(FVector(3150, 315, 0)), 12);
    TestTrue(TEXT("The single shell mount has its own cooldown"), Fire.Fire(*Shooter, 2, Now, Color, Record));
    TestEqual(TEXT("Shell launch deals no immediate damage"), Hits.Num(), 0);
    Fire.Tick(*World, Now + 0.20);
    TestEqual(TEXT("The shell has not reached the plate"), Hits.Num(), 0);
    Fire.Tick(*World, Now + 0.80);
    TestTrue(TEXT("Inherited point velocity takes the shell into the thin blocker"),
        Hits.Num() == 1 && Hits[0].GetActor() == ThinPlate);
    TestEqual(TEXT("Shell momentum"), LastImpulse.Size(), 1000.0, 0.1);
    Fire.Tick(*World, Now + 1.0);
    TestEqual(TEXT("The blocker consumes the shell"), Hits.Num(), 1);
    ThinPlate->Destroy();
    BehindPlate->Destroy();

    Hits.Reset();
    Shooter->GetHull()->SetPhysicsLinearVelocity(FVector::ZeroVector);
    if (!TestTrue(TEXT("Both double-mount muzzles resolve"),
        Shooter->TryGetTurretMuzzles(3, Muzzles) && Muzzles.Num() == 2))
    {
        return false;
    }
    AActor* FirstPlate = AddPlate(Muzzles[0].TransformPosition(FVector(1800, 0, 0)), 1);
    AActor* SecondPlate = AddPlate(Muzzles[1].TransformPosition(FVector(1800, 0, 0)), 1);
    TestTrue(TEXT("Double mount launches one volley"), Fire.Fire(*Shooter, 3, Now + 1.0, Color, Record));
    Fire.Tick(*World, Now + 1.6);
    AddInfo(FString::Printf(TEXT("Double muzzle locations %s / %s; %d impacts"),
        *Muzzles[0].GetLocation().ToString(), *Muzzles[1].GetLocation().ToString(), Hits.Num()));
    for (const FHitResult& Hit : Hits)
    {
        AddInfo(FString::Printf(TEXT("Impact %s at %s"), *GetNameSafe(Hit.GetActor()), *Hit.ImpactPoint.ToString()));
    }
    AddInfo(FString::Printf(TEXT("Expected %s, %s"), *GetNameSafe(FirstPlate), *GetNameSafe(SecondPlate)));
    TestTrue(TEXT("Both shells arrive in barrel order in the same step"),
        Hits.Num() == 2 && Hits[0].GetActor() == FirstPlate && Hits[1].GetActor() == SecondPlate);
    return true;
}
#endif
