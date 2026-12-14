// W01-5: a large deployed structure must submit as a small set of visible batches.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/InstancedStaticMeshComponent.h"
#include "Build/PartArt.h"
#include "Design/Parts/PartCatalog.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Siege/BTBStructureActor.h"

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
