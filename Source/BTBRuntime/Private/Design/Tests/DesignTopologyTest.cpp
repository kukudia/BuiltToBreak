// Covers the imported Finch graph and geometry cases that can silently split an assembly.
#include "Design/DesignTopology.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Combat/ExplosionSeparation.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

using namespace BTB::Design;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBDesignTopologyTest, "BTB.Design.Topology",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBDesignTopologyTest::RunTest(const FString& Parameters)
{
    FDesignDocument Design;
    FDesignCatalog Catalog;
    FBlockGraph Graph;
    FString Error;
    if (!FDesignStore::LoadCatalog(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"), Catalog, Error) ||
        !FDesignStore::Load(FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json"), Catalog, Design, Error) ||
        !FBlockGraph::Build(Design, Catalog, Graph, Error))
    {
        AddError(Error);
        return false;
    }
    const auto FinchComponents = Graph.FindComponents();
    TestEqual(TEXT("Finch is one assembly"), FinchComponents.Num(), 1);
    if (FinchComponents.Num() == 1)
    {
        TestEqual(TEXT("Assembly contains all Finch parts"), FinchComponents[0].Num(), 95);
    }
    TestTrue(TEXT("Adjacent hull panels share one deduplicated edge"), Graph.GetNeighbors(2).Contains(3) &&
        Graph.GetNeighbors(3).Contains(2));
    for (int32 PartIndex = 0; PartIndex < Design.Parts.Num(); ++PartIndex)
    {
        int32 Previous = INDEX_NONE;
        for (const int32 Neighbor : Graph.GetNeighbors(PartIndex))
        {
            if (Neighbor == PartIndex || Neighbor <= Previous || !Graph.GetNeighbors(Neighbor).Contains(PartIndex))
            {
                AddError(FString::Printf(TEXT("Invalid adjacency row for %s"), *Design.Parts[PartIndex].Id));
                return false;
            }
            Previous = Neighbor;
        }
    }

    const auto Definition = Catalog.FindByPredicate([](const FDesignPartDefinition& Entry)
    {
        return Entry.UnityPath.EndsWith(TEXT("/HoverFlightController.prefab"));
    });
    if (!TestTrue(TEXT("Controller has one enabled connector"),
        Definition && Definition->Connection.IsSet() && Definition->Connection->Connectors.Num() == 1))
    {
        return false;
    }
    // Use three real 2 m hull panels, rotate the bridge and remove it to partition the graph.
    FDesignDocument Chain;
    Chain.Parts = {Design.Parts[2], Design.Parts[3], Design.Parts[4]};
    const FQuat QuarterTurn(FVector::UpVector, HALF_PI);
    const FVector Origin = Chain.Parts[1].LocalTransform.GetLocation();
    Chain.Parts[1].LocalTransform.SetRotation(QuarterTurn);
    if (!FBlockGraph::Build(Chain, Catalog, Graph, Error))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Rotated bridge retains both links"), Graph.GetEdgeCount(), 2);
    FDesignExplosionDefinition Explosion;
    Explosion.bEnabled = true;
    Explosion.RadiusCm = 1000.0f;
    const auto UnexpectedSample = [this]
    {
        AddError(TEXT("A deterministic blast outcome consumed a random sample"));
        return 0.0f;
    };
    using BTB::Combat::ShouldSeparatePart;
    TestFalse(TEXT("Probability zero preserves links"), ShouldSeparatePart(Explosion, 0.0, UnexpectedSample));
    Explosion.DisconnectProbability = 1.0f;
    TestTrue(TEXT("Probability one includes the radius boundary"),
        ShouldSeparatePart(Explosion, FMath::Square(1000.0), UnexpectedSample));
    TestFalse(TEXT("Probability one cannot cut outside the radius"),
        ShouldSeparatePart(Explosion, FMath::Square(1000.01), UnexpectedSample));
    Explosion.DisconnectProbability = 0.375f;
    TestFalse(TEXT("A sample equal to the probability preserves the links"),
        ShouldSeparatePart(Explosion, FMath::Square(999.99), [] { return 0.375f; }));
    TestFalse(TEXT("An out of range part does not consume a sample"),
        ShouldSeparatePart(Explosion, FMath::Square(1000.01), UnexpectedSample));
    FBlockGraph BlastGraph = Graph;
    TBitArray<> Selected(false, Chain.Parts.Num());
    Selected[1] = ShouldSeparatePart(Explosion, FMath::Square(1000.0), [] { return 0.374f; });
    BlastGraph.DisconnectParts(Selected);
    TestEqual(TEXT("Blast clears both links of the selected bridge"), BlastGraph.GetEdgeCount(), 0);
    TestEqual(TEXT("All three stable part indices survive separation"), BlastGraph.FindComponents().Num(), 3);
    TestEqual(TEXT("The input graph still has both links"), Graph.GetEdgeCount(), 2);
    Chain.Parts.RemoveAt(1);
    if (!FBlockGraph::Build(Chain, Catalog, Graph, Error))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Removing bridge leaves two components"), Graph.FindComponents().Num(), 2);
    TestEqual(TEXT("No phantom edge across the gap"), Graph.GetEdgeCount(), 0);

    // Different normals on a single authored face distinguish orientation from box overlap.
    FDesignPart Controller = Chain.Parts[0];
    Controller.TypeId = Definition->Id;
    Controller.LocalTransform = FTransform(FQuat::Identity, Origin, FVector::OneVector);
    const FDesignConnector& Socket = Definition->Connection->Connectors[0];
    FDesignPart Opposite = Controller;
    Opposite.Id = TEXT("other-controller");
    Opposite.LocalTransform.SetLocation(Origin + FVector(10, 0, 0));
    Chain.Parts = {Controller, Opposite};
    if (!FBlockGraph::Build(Chain, Catalog, Graph, Error))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Same direction connectors do not link"), Graph.GetEdgeCount(), 0);
    Chain.Parts[0].TypeId = TEXT("missing-geometry");
    TestFalse(TEXT("Missing metadata fails graph build"), FBlockGraph::Build(Chain, Catalog, Graph, Error));
    TestEqual(TEXT("Failure preserves the previous graph"), Graph.FindComponents().Num(), 2);

    Opposite.LocalTransform.SetLocation(Origin + Socket.Normal * 100.0);
    Opposite.LocalTransform.SetRotation(FQuat(FVector::ForwardVector, PI));
    Chain.Parts = {Controller, Opposite};
    if (!FBlockGraph::Build(Chain, Catalog, Graph, Error))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Opposite rotated connectors link"), Graph.GetEdgeCount(), 1);
    return true;
}
#endif
