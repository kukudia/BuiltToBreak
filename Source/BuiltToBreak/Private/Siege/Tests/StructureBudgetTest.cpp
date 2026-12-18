// W01-5: a large deployed structure must submit as a small set of visible batches.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/InstancedStaticMeshComponent.h"
#include "Assembly/ChunkConnectivity.h"
#include "Sim/BTBHullBody.h"
#include "PhysicsEngine/BodySetup.h"
#include "Build/PartArt.h"
#include "Sim/Presentation/VehicleVisuals.h"
#include "Design/Parts/PartCatalog.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "HAL/FileManager.h"
#include "Power/PowerNetwork.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Siege/BTBStructureActor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStructureDebrisShapeTest, "BTB.Editor.StructureDebrisShapes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FStructureDebrisShapeTest::RunTest(const FString&)
{
    BTB::Assembly::FShipBody Body;
    for (int32 X : {0, 200, 600})
    {
        const int32 Index = Body.Parts.Num();
        auto& Part = Body.Parts.AddDefaulted_GetRef();
        Part.PartIndex = Index;
        Part.MassKg = 10;
        Part.BrickSizeCm = FVector(200);
        Part.Box.SizeCm = FVector(198);
        Part.Box.CenterCm = FVector(X, 0, 0);
    }
    auto* Hull = NewObject<UBTBHullBody>();
    FString Error;
    if (!Hull->InitializeDebris(Body, Error))
    {
        AddError(Error);
        return false;
    }
    const auto& Boxes = Hull->GetBodySetup()->AggGeom.BoxElems;
    TestTrue(TEXT("Two neighbors pack without sealing a missing tile"), Boxes.Num() == 2 &&
        Boxes[0].X == 398 && Boxes[0].Center.X == 100 && Boxes[1].Center.X == 600);
    TestEqual(TEXT("Logical membership survives compression"), Hull->GetActivePartIndices().Num(), 3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStructureChunkTest, "BTB.Editor.StructureChunkConnectivity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FStructureChunkTest::RunTest(const FString&)
{
    // Chain 0--1--2--3 crosses two boundaries. Part 4 shares a cell but no connector.
    BTB::Assembly::FChunkConnectivity Graph;
    const double X[] = {-1, 0, 700, 800, 200};
    Graph.Initialize(5, [&](int32 I) { return FVector(X[I], 0, 0); });
    bool bBridge = true;
    bool bGround = true;
    TArray<TArray<int32>> Groups;
    const TArray<int32> Roots = {1, 2, 4};
    auto CheckGraph = [&](bool bFull)
    {
        Graph.Update([](int32) { return true; }, [&](int32 I, TFunctionRef<void(int32)> Emit)
        {
            if (I > 0 && I <= 3 && (I != 2 || bBridge))
            {
                Emit(I - 1);
            }
            if (I < 3 && (I != 1 || bBridge))
            {
                Emit(I + 1);
            }
        }, [&](int32 I) { return bGround && I == 0; });
        Graph.Collect(Roots, bFull, Groups);
    };
    CheckGraph(true);
    TestEqual(TEXT("Negative coordinates floor to a separate cell"), Graph.Rebuilt, 3);
    TestTrue(TEXT("Isolated part stays separate"), Groups == TArray<TArray<int32>>{{4}});
    bBridge = false;
    Graph.Dirty(1);
    Graph.Dirty(2);
    CheckGraph(false);
    TestEqual(TEXT("One dirty cell for both endpoints"), Graph.Rebuilt, 1);
    TestTrue(TEXT("Severed branch includes the next cell"), Groups == TArray<TArray<int32>>{{2, 3}, {4}});
    bBridge = true;
    Graph.Dirty(1);
    CheckGraph(false);
    TestTrue(TEXT("Restored bridge reaches ground"), Groups == TArray<TArray<int32>>{{4}});
    bGround = false;
    Graph.Dirty(0);
    CheckGraph(false);
    TestTrue(TEXT("Lost anchor releases entire chain"), Groups == TArray<TArray<int32>>{{0, 1, 2, 3}, {4}});
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDemoServiceTest, "BTB.Editor.DemoServices",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDemoServiceTest::RunTest(const FString&)
{
    using namespace BTB::Power;
    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!BTB::Design::LoadPartCatalog(Catalog, Error))
    {
        AddError(Error);
        return false;
    }
    for (const auto* Folder : {TEXT("Buildings"), TEXT("Bases")})
    {
        const FString Root = FPaths::ProjectContentDir() / TEXT("Demo") / Folder;
        TArray<FString> Files;
        IFileManager::Get().FindFiles(Files, *(Root / TEXT("*.json")), true, false);
        TestTrue(Folder, !Files.IsEmpty());
        for (const auto& File : Files)
        {
            BTB::Design::FDesignDocument Design;
            TArray<FPowerNode> Nodes;
            if (!BTB::Design::FDesignStore::Load(Root / File, Catalog, Design, Error) ||
                !FPowerNetwork::BuildNodes(Design, Catalog, Nodes, Error))
            {
                AddError(File + TEXT(" ") + Error);
                continue;
            }
            int32 Turrets = 0;
            int32 Repair = 0;
            int32 Collection = 0;
            for (auto& Node : Nodes)
            {
                Node.bWorkRequested = Node.Role == EPowerRole::Load;
                const auto& Part = Design.Parts[Node.PartIndex];
                Turrets += Part.bTurret;
                Repair += Part.ResourcePath.EndsWith(TEXT("/RepairBotContianer.prefab"));
                Collection += Part.ResourcePath.EndsWith(TEXT("/CollectionBotContainer.prefab"));
            }
            FPowerNetwork Grid;
            Grid.Rebuild(Nodes);
            for (int32 Index = 0; Index < Nodes.Num(); ++Index)
            {
                if (Nodes[Index].bWorkRequested && (!Grid.GetState(Index).bWorking || Grid.GetState(Index).SupplyEfficiency < 0.999f))
                {
                    AddError(File + TEXT(" insufficient power at ") + Design.Parts[Nodes[Index].PartIndex].Id);
                }
            }
            const int32 Minimum = FString(Folder) == TEXT("Bases") ? 24 : 6;
            AddInfo(FString::Printf(TEXT("%s turrets=%d repair=%d collection=%d"), *File, Turrets, Repair, Collection));
            TestTrue(File, FMath::Min3(Turrets, Repair, Collection) >= Minimum);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBStructureBudgetTest, "BTB.Editor.StructureBudget",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBStructureBudgetTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("The editor world hosts the structure"), World))
    {
        return true;
    }
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!TestNotNull(TEXT("The fixture cube loads"), Mesh) ||
        !TestNotNull(TEXT("The fixture material loads"), Material))
    {
        return true;
    }
    ABTBStructureActor* Structure = World->SpawnActor<ABTBStructureActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("The structure spawns"), Structure))
    {
        return true;
    }

    constexpr int32 ModuleCount = 113;
    const double Start = FPlatformTime::Seconds();
    for (int32 Index = 0; Index < ModuleCount; ++Index)
    {
        const FTransform Pose(FRotator::ZeroRotator,
            FVector((Index % 10) * 150.0, (Index / 10) * 150.0, 0.0));
        Structure->AddModule(Pose, 100.0f, Index == 0, *Mesh, Material, TEXT("metal"));
    }
    Structure->BuildModuleVisualBatches();
    const double BuildMs = (FPlatformTime::Seconds() - Start) * 1000.0;

    TestEqual(TEXT("Every authored module is kept"), Structure->GetModuleCount(), ModuleCount);
    TestEqual(TEXT("Shared mesh and material collapse to one visible batch"), Structure->GetVisualBatchCount(), 1);
    TestEqual(TEXT("Every module keeps one batch instance"), Structure->GetVisualInstanceCount(), ModuleCount);
    TestTrue(FString::Printf(TEXT("A 113-module structure builds within the editor budget (%.2f ms)"), BuildMs),
        BuildMs < 250.0);
    AddInfo(FString::Printf(
        TEXT("Structure budget: %d modules, %d batch(es), %d instances, %.2f ms (draw-call proxy %d)"),
        Structure->GetModuleCount(), Structure->GetVisualBatchCount(), Structure->GetVisualInstanceCount(),
        BuildMs, Structure->GetVisualBatchCount()));

    Structure->Destroy();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSharedBrickSurfaceTest, "BTB.Editor.StructureSharedBrick",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSharedBrickSurfaceTest::RunTest(const FString&)
{
    auto* Wall = GEditor->GetEditorWorldContext().World()->SpawnActor<ABTBStructureActor>();
    ON_SCOPE_EXIT { Wall->Destroy(); };
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    BTB::Design::FDesignPartDefinition Definition;
    BTB::Design::FDesignPart Part;
    Part.ResourcePath = TEXT("Assets/Resources/Blocks/2x2x2.prefab");
    BTB::Assembly::FPartPhysics Physics;
    Physics.Box.SizeCm = FVector(198);
    BTB::Presentation::FVehicleVisualBatch Vehicle(2);
    for (int32 I = 0; I < 2; ++I)
    {
        Part.Id = FString::FromInt(I);
        Part.LocalTransform = FTransform(FQuat::Identity, FVector(I * 200, 0, 0), FVector(2));
        Wall->AddDesignModule(Part, Definition, 100, false, *Cube, Cube->GetMaterial(0));
        Vehicle.Add(Physics, BTB::Presentation::PartTint(Part, &Definition, true), Part, nullptr);
    }
    Wall->BuildModuleVisualBatches();
    auto* Batch = Wall->FindComponentByClass<UInstancedStaticMeshComponent>();
    auto* Hull = NewObject<UInstancedStaticMeshComponent>(Wall);
    Hull->SetStaticMesh(Cube);
    Hull->SetNumCustomDataFloats(6);
    Hull->RegisterComponent();
    TMap<UStaticMesh*, UInstancedStaticMeshComponent*> Art;
    Vehicle.Submit(*Hull, Art);
    FTransform A, B;
    TestTrue(TEXT("Both hosts draw one full-width brick pair with shared finish"),
        Batch && Batch->GetMaterial(0) == BTB::Presentation::HullFinish() && Batch->GetInstanceCount() == 1 &&
        Hull->GetInstanceCount() == 1 && Batch->GetInstanceTransform(0, A) && Hull->GetInstanceTransform(0, B) &&
        Batch->PerInstanceSMCustomData.Num() == 6 && Batch->PerInstanceSMCustomData == Hull->PerInstanceSMCustomData &&
        Batch->PerInstanceSMCustomData[3] == 2 && Batch->PerInstanceSMCustomData[4] == 1 &&
        Batch->PerInstanceSMCustomData[5] == 1 &&
        A.Equals(B) && B.GetScale3D().Equals(FVector(4, 2, 2)) && B.GetLocation().Equals(FVector(100, 0, 0)));
    if (Batch && Batch->PerInstanceSMCustomData.Num() == 6)
    {
        Wall->ApplyModuleDamage(*Wall->GetModuleComponent(0), 101);
        TestEqual(TEXT("One survivor has one panel"), Batch->PerInstanceSMCustomData[3], 1.f);
        Wall->RestoreModules();
        TestEqual(TEXT("Repair restores both panels"), Batch->PerInstanceSMCustomData[3], 2.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBMeshRunTest, "BTB.Editor.StructureMeshRuns",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBMeshRunTest::RunTest(const FString&)
{
    auto* World = GEditor->GetEditorWorldContext().World();
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Wall = World->SpawnActor<ABTBStructureActor>();
    ON_SCOPE_EXIT { Wall->Destroy(); };
    for (int32 I = -1; I <= 1; ++I)
    {
        Wall->AddModule(FTransform(FVector(100.0 * I, 0, 0)), 100, false, *Cube, Cube->GetMaterial(0));
    }
    Wall->BuildModuleVisualBatches();
    auto* Batch = Wall->FindComponentByClass<UInstancedStaticMeshComponent>();
    FTransform A, B;
    TestTrue(TEXT("Three solid bricks share one mesh"), Batch && Batch->GetInstanceCount() == 1 &&
        Batch->GetInstanceTransform(0, A) && A.GetScale3D().Equals(FVector(3, 1, 1)));
    for (int32 Cycle = 0; Cycle < 2; ++Cycle)
    {
        Wall->ApplyModuleDamage(*Wall->GetModuleComponent(1), 101);
        TestTrue(TEXT("The middle opens without shifting survivors"), Batch && Batch->GetInstanceCount() == 2 &&
            Batch->GetInstanceTransform(0, A) && Batch->GetInstanceTransform(1, B) &&
            A.Equals(FTransform(FVector(-100, 0, 0))) && B.Equals(FTransform(FVector(100, 0, 0))));
        Wall->RestoreModules();
        TestTrue(TEXT("Repair repacks and hides the spare slot"), Batch && Batch->GetInstanceTransform(0, A) &&
            Batch->GetInstanceTransform(1, B) && A.GetScale3D().Equals(FVector(3, 1, 1)) && B.GetScale3D().IsNearlyZero());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBStructureArtTest, "BTB.Editor.StructureArt",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBStructureArtTest::RunTest(const FString&)
{
    auto* World = GEditor->GetEditorWorldContext().World();
    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!World || !BTB::Design::LoadPartCatalog(Catalog, Error))
    {
        AddError(TEXT("Cannot load structure fixture: ") + Error);
        return false;
    }
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    for (const auto* File : {TEXT("Buildings/North Watch.json"), TEXT("Bases/Harbor.json")})
    {
        BTB::Design::FDesignDocument Design;
        if (!BTB::Design::FDesignStore::Load(FPaths::ProjectContentDir() / TEXT("Demo") / File, Catalog, Design, Error))
        {
            AddError(Error);
            return false;
        }
        const auto* Part = Design.Parts.FindByPredicate([](const auto& Item)
        {
            return Item.ResourcePath.EndsWith(TEXT("/CargoHold.prefab"));
        });
        if (!TestNotNull(File, Part))
        {
            return false;
        }
        const auto* Definition = Catalog.FindByPredicate([Part](const auto& Entry) { return Entry.Id == Part->TypeId; });
        auto* Art = BTB::PartArt::LoadMesh(*Definition);
        if (!TestTrue(TEXT("Catalog provides a dedicated cargo mesh"), Cube && Art && Art != Cube))
        {
            return false;
        }
        auto* Structure = World->SpawnActor<ABTBStructureActor>();
        ON_SCOPE_EXIT { Structure->Destroy(); };
        Structure->AddDesignModule(*Part, *Definition, 100, false, *Cube, Cube->GetMaterial(0));
        Structure->BuildModuleVisualBatches();
        auto* Batch = Structure->FindComponentByClass<UInstancedStaticMeshComponent>();
        auto* Proxy = Structure->GetModuleComponent(0);
        FTransform Pose;
        if (!TestTrue(TEXT("Visible batch uses catalog mesh, grid keeps its collider"),
            Batch && Proxy && Batch->GetStaticMesh() == Art && Proxy->GetStaticMesh() == Cube &&
            Batch->GetInstanceTransform(0, Pose) && Pose.Equals(BTB::PartArt::FitMesh(*Art, Part->LocalTransform), 0.01)))
        {
            return false;
        }
        for (int32 Slot = 0; Slot < Art->GetStaticMaterials().Num(); ++Slot)
        {
            TestTrue(TEXT("Authored material slot preserved"), Batch->GetMaterial(Slot) == Art->GetMaterial(Slot));
        }
        Structure->ApplyModuleDamage(*Proxy, 200);
        FTransform Updated;
        TestTrue(TEXT("Destroyed visual hidden"), Batch->GetInstanceTransform(0, Updated) && Updated.GetScale3D().IsNearlyZero());
        Structure->RestoreModules();
        TestTrue(TEXT("Repair restores art pose"), Batch->GetInstanceTransform(0, Updated) && Updated.Equals(Pose, 0.01));
    }
    return true;
}
#endif
