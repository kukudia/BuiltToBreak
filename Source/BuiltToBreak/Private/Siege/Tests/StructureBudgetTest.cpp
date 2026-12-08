// W01-5: a large deployed structure must submit as a small set of visible batches.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/InstancedStaticMeshComponent.h"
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

#endif
