// Proves hangar/base seams, streamed-building parity and authored separation on the production module graph.
#if WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Design/Parts/PartCatalog.h"
#include "Design/StructuralMaterials.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Sim/BTBHullBody.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Siege/BTBStructureActor.h"
#include "Siege/Hangars/BTBSiegeHangar.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBUnifiedStructureTest, "BTB.Editor.UnifiedStructure",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBUnifiedStructureTest::RunTest(const FString& Parameters)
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
    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!TestTrue(TEXT("Load the production part catalog"), BTB::Design::LoadPartCatalog(Catalog, Error)))
    {
        AddError(Error);
        return false;
    }
    const auto* Brick = Catalog.FindByPredicate([](const auto& Entry)
    {
        return Entry.UnityPath.EndsWith(TEXT("/Blocks/2x2x1.prefab"));
    });
    auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!TestNotNull(TEXT("Ordinary metal brick definition"), Brick) || !Mesh)
    {
        return false;
    }
    auto* Base = World->SpawnActor<ABTBStructureActor>();
    auto* Hangar = World->SpawnActor<ABTBSiegeHangar>();
    Hangar->SizeMetres = FIntVector(4);
    Hangar->BayId = TEXT("seam-probe");
    Hangar->SetActorLocation(FVector(0, 0, 200));
    // One ordinary floor brick abuts the shell. Only this external brick may touch foundation.
    const auto Tiles = BTB::Siege::HangarShellTiles(Hangar->GetPlacement().Size, Hangar->GetPlacement().Entrance);
    const FTransform* Floor = Tiles.FindByPredicate([](const FTransform& Tile)
    {
        return Tile.GetLocation().Equals(FVector(100, 100, -150), 0.1);
    });
    if (!TestNotNull(TEXT("The generated shell has the expected outside floor tile"), Floor))
    {
        return false;
    }
    BTB::Design::FDesignDocument Design;
    auto& Anchor = Design.Parts.AddDefaulted_GetRef();
    Anchor.Id = TEXT("external-base-brick");
    Anchor.TypeId = Brick->Id;
    Anchor.MaterialId = TEXT("metal");
    Anchor.ResourcePath = Brick->UnityPath;
    Anchor.LocalTransform = *Floor * Hangar->GetActorTransform();
    Anchor.LocalTransform.AddToTranslation(FVector(200, 0, 0));
    Anchor.LocalTransform.SetScale3D(FVector(Brick->GridSizeCells));
    const auto Properties = BTB::Design::ResolveStructuralProperties(*Brick, TEXT("metal"), FVector(Brick->GridSizeCells));
    Base->AddModule(Anchor.LocalTransform, Properties.Durability, false, *Mesh, nullptr, TEXT("metal"));
    if (!TestTrue(TEXT("Expand shell directly into Base modules"), Hangar->AppendShellModules(*Base, Design, Catalog, Error)))
    {
        AddError(Error);
        return false;
    }
    const auto Foundation = [](const FVector& Point) { return Point.X > 200 && FMath::Abs(Point.Z) < 1; };
    if (!TestTrue(TEXT("Configure one connector graph across the Base/hangar seam"),
        Base->ConfigureSupport(Design, Catalog, Foundation, Error)))
    {
        AddError(Error);
        return false;
    }
    Base->InvalidateSupport();
    Base->RefreshSupport(Foundation);
    TestEqual(TEXT("The ordinary Base brick supports the entire hangar"),
        Hangar->GetAliveShellBrickCount(), Hangar->GetShellBrickCount());
    TestEqual(TEXT("No artificial hangar foundation is required"), Base->GetDetachedGroupCount(), 0);

    // A streamed Building uses exactly the same modules, support rules, condition query and repair path.
    auto* Building = World->SpawnActor<ABTBStructureActor>();
    for (const auto& Part : Design.Parts)
    {
        Building->AddModule(Part.LocalTransform, Properties.Durability, false, *Mesh, nullptr, TEXT("metal"));
    }
    TestTrue(TEXT("Building configures the same graph"), Building->ConfigureSupport(Design, Catalog, Foundation, Error));
    const int32 Selected = Hangar->GetShellModuleIndex(1);
    for (auto* Structure : {Base, Building})
    {
        Structure->ApplyModuleDamage(*Structure->GetModuleComponent(Selected), 40);
        FVector Position;
        bool bDamaged, bDisconnected;
        TestTrue(TEXT("Both consumers expose the same damage-icon state"),
            Structure->GetLiveModuleCondition(Selected, true, Position, bDamaged, bDisconnected) && bDamaged);
        FDesignExplosionDefinition Explosion;
        Explosion.bEnabled = true;
        Explosion.RadiusCm = 1000;
        const FVector Center = Structure->GetModuleWorldTransform(Selected).GetLocation();
        Structure->ApplyModuleBlast(Center, 1000, 0, &Explosion);
        TArray<int32> Contacts;
        Structure->CaptureBrokenContacts(Contacts);
        TestEqual(TEXT("Probability zero preserves all connectors on both consumers"), Contacts.Num(), 0);
        Explosion.DisconnectProbability = 1;
        Structure->ApplyModuleBlast(Center, 1000, 0, &Explosion);
        Structure->CaptureBrokenContacts(Contacts);
        TestTrue(TEXT("Probability one cuts eligible block connectors on both consumers"), Contacts.Num() > 0);
        Structure->RestoreModules();
        Structure->ApplyModuleDamage(*Structure->GetModuleComponent(0), 100000);
        Structure->RefreshSupport(Foundation);
        TestTrue(TEXT("Removing the external foundation brick detaches the connected shell"),
            Structure->GetDetachedGroupCount() > 0);
        for (int32 Index = 1; Index < Structure->GetModuleCount(); ++Index)
        {
            TestFalse(TEXT("Every formerly supported shell module leaves its original owner"), Structure->IsModuleAlive(Index));
        }
        TestTrue(TEXT("Own fragments can be retired by the same repair instead of blocking it"),
            Structure->HasSpaceToRepair());
        auto* Obstacle = World->SpawnActor<AActor>();
        auto* Blocker = NewObject<UStaticMeshComponent>(Obstacle);
        Obstacle->SetRootComponent(Blocker);
        Obstacle->AddInstanceComponent(Blocker);
        Blocker->SetStaticMesh(Mesh);
        Blocker->SetWorldLocation(Structure->GetModuleWorldTransform(Selected).GetLocation());
        Blocker->SetCollisionObjectType(ECC_PhysicsBody);
        Blocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Blocker->RegisterComponent();
        TestFalse(TEXT("A foreign body occupying the missing tile still blocks repair"),
            Structure->HasSpaceToRepair());
        Obstacle->Destroy();
        Structure->RestoreModules();
        World->Tick(LEVELTICK_All, 1.0f / 60.0f);
        for (TActorIterator<AActor> It(World); It; ++It)
        {
            if (It->GetOwner() == Structure && Cast<UBTBHullBody>(It->GetRootComponent()))
            {
                TestFalse(TEXT("Repair cancels pending physical debris"), It->GetActorEnableCollision());
            }
        }
        Structure->RefreshSupport(Foundation);
        TestEqual(TEXT("Repair restores connections without immediate repeat collapse"), Structure->GetDetachedGroupCount(), 0);
    }
    TestEqual(TEXT("Repair restores all Base-owned hangar tiles"), Hangar->GetAliveShellBrickCount(), Hangar->GetShellBrickCount());
    return true;
}
#endif
