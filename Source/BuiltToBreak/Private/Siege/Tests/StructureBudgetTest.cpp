// W01-5: a large deployed structure must submit as a small set of visible batches.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/InstancedStaticMeshComponent.h"
#include "Build/PartArt.h"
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
