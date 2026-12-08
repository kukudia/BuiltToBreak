// Covers cluster partitioning, greedy face merging, material boundaries and the dirty queue budget.
#include "Render/ClusterBuilder.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Render;

namespace
{
TArray<FClusterCell> MakeSolidCube(int32 Size, uint16 Material = 1)
{
    TArray<FClusterCell> Cells;
    for (int32 Z = 0; Z < Size; ++Z)
    {
        for (int32 Y = 0; Y < Size; ++Y)
        {
            for (int32 X = 0; X < Size; ++X)
            {
                FClusterCell Cell;
                Cell.Cell = FIntVector(X, Y, Z);
                Cell.MaterialId = Material;
                Cells.Add(Cell);
            }
        }
    }
    return Cells;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBClusterBuilderTest, "BTB.Render.ClusterBuilder",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBClusterBuilderTest::RunTest(const FString& Parameters)
{
    FClusterBuildResult Result = FClusterBuilder::Build(MakeSolidCube(4), 8, 100.0f);
    TestEqual(TEXT("A 4-cube is one cluster"), Result.Clusters.Num(), 1);
    TestEqual(TEXT("A 4-cube has 64 cells"), Result.CellCount, 64);
    TestEqual(TEXT("Greedy merging collapses each outer plane to one quad"), Result.Quads, 6);
    TestEqual(TEXT("Quads become triangles"), Result.Triangles, 12);
    TestTrue(TEXT("Merging removes at least 70 percent of triangles"), Result.TriangleReduction >= 0.70f);
    TestEqual(TEXT("The cluster knows its bounds"), Result.Clusters[0].BoundsCm.GetSize(), FVector(400.0), 0.01f);

    Result = FClusterBuilder::Build({FClusterCell{FIntVector::ZeroValue, 3}}, 8, 100.0f);
    TestEqual(TEXT("A single cell keeps six faces"), Result.Quads, 6);
    TestEqual(TEXT("A single cell has twelve triangles"), Result.Triangles, 12);
    TestEqual(TEXT("A single cell has no reduction"), Result.TriangleReduction, 0.0f, 1e-6f);

    TArray<FClusterCell> Materials;
    Materials.Add(FClusterCell{FIntVector(0, 0, 0), 1});
    Materials.Add(FClusterCell{FIntVector(1, 0, 0), 2});
    Result = FClusterBuilder::Build(Materials, 8, 100.0f);
    TestEqual(TEXT("A material change exposes both shared faces"), Result.ExposedFaces, 12);
    TestEqual(TEXT("The material boundary is not merged across"), Result.Quads, 12);

    TArray<FClusterCell> Hollow = MakeSolidCube(3);
    Hollow.RemoveAll([](const FClusterCell& Cell)
    {
        return Cell.Cell == FIntVector(1, 1, 1);
    });
    Result = FClusterBuilder::Build(Hollow, 8, 100.0f);
    TestEqual(TEXT("A hollow 3-cube has 26 cells"), Result.CellCount, 26);
    TestEqual(TEXT("Six outer planes plus six cavity faces merge to twelve quads"), Result.Quads, 12);
    TestEqual(TEXT("The cavity stays open"), Result.ExposedFaces, 60);

    TArray<FClusterCell> Split;
    Split.Add(FClusterCell{FIntVector(0, 0, 0), 1});
    Split.Add(FClusterCell{FIntVector(8, 0, 0), 1});
    Result = FClusterBuilder::Build(Split, 8, 100.0f);
    TestEqual(TEXT("Cells eight apart land in different clusters"), Result.Clusters.Num(), 2);
    TestEqual(TEXT("The two clusters do not hide each other's boundary"), Result.Quads, 12);

    FClusterDirtyQueue Queue;
    const FIntVector A(0, 0, 0);
    const FIntVector B(1, 0, 0);
    Queue.Mark(A);
    Queue.Mark(B);
    Queue.Mark(A);
    TestEqual(TEXT("Dirty marks are deduplicated"), Queue.NumPending(), 2);
    TArray<FIntVector> Batch;
    TestTrue(TEXT("A budgeted batch drains"), Queue.PopBatch(1, Batch));
    TestEqual(TEXT("The batch respects its budget"), Batch.Num(), 1);
    TestEqual(TEXT("The queue is FIFO"), Batch[0], A);
    TestEqual(TEXT("One dirty cluster remains"), Queue.NumPending(), 1);
    TestTrue(TEXT("The rest drains next batch"), Queue.PopBatch(8, Batch));
    TestEqual(TEXT("The second batch holds the remaining cluster"), Batch.Num(), 1);
    TestEqual(TEXT("The second cluster is next"), Batch[0], B);
    TestFalse(TEXT("An empty queue returns nothing"), Queue.PopBatch(8, Batch));
    TestFalse(TEXT("A zero budget returns nothing"), Queue.PopBatch(0, Batch));
    return true;
}
#endif
