// Verifies the new split-axis pose, firing geometry and per-part visual lifetime.
#include "Sim/BTBVehicle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Build/PartArt.h"
#include "Design/Parts/PartCatalog.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBVehicleTurretRigTest, "BTB.Sim.VehicleTurretRig",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBVehicleTurretRigTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Turret test world"), World))
    {
        return false;
    }
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    AActor* Actor = World->SpawnActor<AActor>();
    auto* Parent = NewObject<USceneComponent>(Actor);
    Actor->SetRootComponent(Parent);
    Parent->RegisterComponent();
    const FTransform Mount(FRotator(0, 90, 0), FVector(500, 100, 250));
    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!TestTrue(TEXT("Load turret catalog"), BTB::Design::LoadPartCatalog(Catalog, Error)))
    {
        AddError(Error);
        return false;
    }
    for (const TCHAR* Path : {TEXT("Blocks/Turret"), TEXT("Blocks/ProjectileTurretSingle"),
        TEXT("Blocks/ProjectileTurretDouble"), TEXT("Blocks/TestFallback")})
    {
        BTB::Presentation::FVehicleTurretRig Rig;
        const FString Prefab = FString(Path) + TEXT(".prefab");
        const auto* Definition = Catalog.FindByPredicate([&](const auto& Part) { return Part.UnityPath.EndsWith(Prefab); });
        Rig.Initialize(*Parent, Mount, Path, Definition ? BTB::PartArt::LoadArticulatedMesh(*Definition) : nullptr);
        BTB::Presentation::FTurretMuzzlePoses Muzzles;
        Rig.GetMuzzlePoses(FTransform::Identity, Muzzles);
        TestEqual(TEXT("Single muzzle salvo has one ordered barrel"), Muzzles.Num(),
            FCString::Strstr(Path, TEXT("Double")) ? 2 : 1);
        if (Muzzles.Num() == 2)
        {
            TestTrue(TEXT("Double barrel muzzle one follows source child order"),
                Mount.InverseTransformPosition(Muzzles[0].GetLocation()).Y <
                Mount.InverseTransformPosition(Muzzles[1].GetLocation()).Y);
        }
        const FTransform Initial = Rig.GetMuzzlePose(FTransform::Identity);
        TestTrue(Path, Initial.GetUnitAxis(EAxis::X).Equals(FVector::RightVector, 0.001));
        TestFalse(TEXT("The muzzle is offset from the part center"), Initial.GetLocation().Equals(Mount.GetLocation(), 1));

        const FVector Target = Mount.TransformPosition(FVector(0, 10000, 10000));
        Rig.AimAt(FTransform::Identity, Target, 0.05f, 240, 180, -15, 65);
        const FTransform Stepping = Rig.GetMuzzlePose(FTransform::Identity).GetRelativeTransform(Mount);
        TestEqual(TEXT("Yaw advances at its own configured rate"), Stepping.Rotator().Yaw, 12.0, 0.1);
        TestEqual(TEXT("Pitch advances at its own configured rate"), Stepping.Rotator().Pitch, 9.0, 0.1);
        Rig.AimAt(FTransform::Identity, Target, 1, 240, 180, -15, 65);
        const FTransform Aligned = Rig.GetMuzzlePose(FTransform::Identity);
        Rig.GetMuzzlePoses(FTransform::Identity, Muzzles);
        for (const FTransform& MuzzlePose : Muzzles)
        {
            TestTrue(TEXT("Every physical barrel follows the articulated aiming axis"),
                FVector::DotProduct(MuzzlePose.GetUnitAxis(EAxis::X), Aligned.GetUnitAxis(EAxis::X)) > 0.999);
        }
        const FVector ToTarget = (Target - Aligned.GetLocation()).GetSafeNormal();
        TestTrue(TEXT("A rotated part's muzzle converges on the elevated target"),
            FVector::DotProduct(Aligned.GetUnitAxis(EAxis::X), ToTarget) > 0.999);
        Rig.AimAt(FTransform::Identity, Mount.TransformPosition(FVector(100, 0, -10000)), 1, 240, 180, -15, 65);
        TestEqual(TEXT("Depression respects the prefab limit"),
            Rig.GetMuzzlePose(FTransform::Identity).GetRelativeTransform(Mount).Rotator().Pitch, -15.0, 0.1);
        Rig.RemoveVisual();
        TestEqual(TEXT("Removing a turret releases its visual components"), Parent->GetAttachChildren().Num(), 0);
    }
    return true;
}
#endif
