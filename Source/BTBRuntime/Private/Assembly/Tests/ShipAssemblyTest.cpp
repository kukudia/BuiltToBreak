// Covers mass properties, the Finch assembly, and the fracture partition used after a part is destroyed.
#include "Assembly/ShipAssembly.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

using namespace BTB::Assembly;
using namespace BTB::Design;

namespace
{
FDesignPartDefinition MakeAssemblyDefinition(const TCHAR* Id, float MassKg, const FVector& SizeCm, bool bCockpit = false,
    float Durability = 100.0f)
{
    FDesignPartDefinition Definition;
    Definition.Id = Id;
    Definition.UnityPath = FString::Printf(TEXT("Assets/Resources/Blocks/%s.prefab"), Id);
    Definition.MassKg = MassKg;
    Definition.MaxDurability = Durability;
    Definition.bCockpit = bCockpit;
    Definition.GridSizeCells = FIntVector(1, 1, 1);
    Definition.Collision.SizeCm = SizeCm;
    FDesignConnectionDefinition Connection;
    Connection.ProbeCenterCm = FVector::ZeroVector;
    Connection.Connectors.Add({FVector(50, 0, 0), FVector(1, 0, 0)});
    Connection.Connectors.Add({FVector(-50, 0, 0), FVector(-1, 0, 0)});
    Definition.Connection = Connection;
    return Definition;
}

FDesignPart MakeAssemblyPart(const TCHAR* Id, const TCHAR* TypeId, const FVector& CenterCm)
{
    FDesignPart Part;
    Part.Id = Id;
    Part.TypeId = TypeId;
    Part.LocalTransform = FTransform(FQuat::Identity, CenterCm, FVector::OneVector);
    return Part;
}

// A four-block chain where the first part is the cockpit unless another index is requested.
bool BuildAssemblyChain(int32 CockpitIndex, FDesignDocument& Design, FDesignCatalog& Catalog, FBlockGraph& Graph)
{
    Catalog.Add(MakeAssemblyDefinition(TEXT("cockpit"), 1.0f, FVector(90.0), true, 500.0f));
    Catalog.Add(MakeAssemblyDefinition(TEXT("block"), 1.0f, FVector(90.0)));
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const TCHAR* Type = Index == CockpitIndex ? TEXT("cockpit") : TEXT("block");
        Design.Parts.Add(MakeAssemblyPart(*FString::Printf(TEXT("part-%d"), Index), Type, FVector(Index * 100.0, 0, 0)));
    }
    FString Error;
    return FBlockGraph::Build(Design, Catalog, Graph, Error);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBShipAssemblyTest, "BTB.Assembly.Ship",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBShipAssemblyTest::RunTest(const FString& Parameters)
{
    // Hand-computable pair: a 200x100x100 box at the origin and a 90 cube two meters out.
    FDesignCatalog Synthetic;
    Synthetic.Add(MakeAssemblyDefinition(TEXT("wide"), 2.0f, FVector(200, 100, 100)));
    Synthetic.Add(MakeAssemblyDefinition(TEXT("small"), 1.0f, FVector(90, 90, 90)));
    FDesignDocument Pair;
    Pair.Parts.Add(MakeAssemblyPart(TEXT("a"), TEXT("wide"), FVector::ZeroVector));
    Pair.Parts.Add(MakeAssemblyPart(TEXT("b"), TEXT("small"), FVector(200, 0, 0)));

    FShipBody Body;
    FString Error;
    if (!TestTrue(TEXT("Synthetic pair assembles"), FShipBody::Build(Pair, Synthetic, Body, Error)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Part count"), Body.Parts.Num(), 2);
    TestEqual(TEXT("Mass sums part masses"), Body.MassKg, 3.0f, 0.001f);
    TestTrue(TEXT("Center of mass is mass weighted"), Body.CenterOfMassCm.Equals(FVector(200.0 / 3.0, 0, 0), 0.01));
    TestEqual(TEXT("Inertia XX about the center of mass"), Body.InertiaKgCm2.XX, 4683.333, 0.01);
    TestEqual(TEXT("Inertia YY includes the parallel-axis term"), Body.InertiaKgCm2.YY, 36350.0, 0.01);
    TestEqual(TEXT("Inertia ZZ matches YY for the offset along X"), Body.InertiaKgCm2.ZZ, 36350.0, 0.01);
    TestTrue(TEXT("Products of inertia stay zero"), FMath::IsNearlyZero(Body.InertiaKgCm2.XY) &&
        FMath::IsNearlyZero(Body.InertiaKgCm2.XZ) && FMath::IsNearlyZero(Body.InertiaKgCm2.YZ));
    TestTrue(TEXT("Bounds include both boxes"), Body.BoundsCm.Min.Equals(FVector(-100, -50, -50), 0.01) &&
        Body.BoundsCm.Max.Equals(FVector(245, 50, 50), 0.01));
    TestEqual(TEXT("A cockpit-less design reports no cockpit"), Body.CockpitPartIndex, INDEX_NONE);

    // A rotated part must rotate its inertia and its box, not just its center.
    FDesignCatalog RotatedCatalog;
    RotatedCatalog.Add(MakeAssemblyDefinition(TEXT("slab"), 4.0f, FVector(200, 100, 20)));
    FDesignDocument Rotated;
    FDesignPart Slab = MakeAssemblyPart(TEXT("slab"), TEXT("slab"), FVector::ZeroVector);
    Slab.LocalTransform.SetRotation(FQuat(FVector::UpVector, HALF_PI));
    Rotated.Parts.Add(Slab);
    if (!TestTrue(TEXT("Rotated slab assembles"), FShipBody::Build(Rotated, RotatedCatalog, Body, Error)))
    {
        AddError(Error);
        return false;
    }
    // A quarter turn about up swaps the local X and Y extents.
    TestEqual(TEXT("Rotated inertia swaps the long axis"), Body.InertiaKgCm2.XX, 13466.667, 0.01);
    TestEqual(TEXT("Rotated inertia takes the short axis"), Body.InertiaKgCm2.YY, 3466.667, 0.01);
    TestEqual(TEXT("Rotation about up keeps the vertical axis"), Body.InertiaKgCm2.ZZ, 16666.667, 0.01);

    // Failure paths must keep the previous body.
    const FShipBody Previous = Body;
    FDesignDocument Broken = Pair;
    Broken.Parts[0].TypeId = TEXT("missing");
    TestFalse(TEXT("Unknown part type fails"), FShipBody::Build(Broken, Synthetic, Body, Error));
    TestEqual(TEXT("Failed assembly keeps the previous part count"), Body.Parts.Num(), Previous.Parts.Num());

    FDesignCatalog TwoCockpits;
    TwoCockpits.Add(MakeAssemblyDefinition(TEXT("cockpit"), 1.0f, FVector(90.0), true, 500.0f));
    FDesignDocument DoubleCockpit;
    DoubleCockpit.Parts.Add(MakeAssemblyPart(TEXT("a"), TEXT("cockpit"), FVector::ZeroVector));
    DoubleCockpit.Parts.Add(MakeAssemblyPart(TEXT("b"), TEXT("cockpit"), FVector(200, 0, 0)));
    TestFalse(TEXT("Two cockpits are rejected"), FShipBody::Build(DoubleCockpit, TwoCockpits, Body, Error));

    // The real Finch fixture carries the exported mass and durability of 15 part types.
    FDesignCatalog Catalog;
    FDesignDocument Finch;
    if (!TestTrue(TEXT("Load catalog"), FDesignStore::LoadCatalog(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"),
            Catalog, Error)) ||
        !TestTrue(TEXT("Load Finch"), FDesignStore::Load(FPaths::ProjectDir() /
            TEXT("Docs/Migration/Fixtures/Finch.design.json"), Catalog, Finch, Error)) ||
        !TestTrue(TEXT("Assemble Finch"), FShipBody::Build(Finch, Catalog, Body, Error)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Finch has 95 parts"), Body.Parts.Num(), 95);
    TestEqual(TEXT("Finch weighs 592 kg"), Body.MassKg, 592.0f, 0.001f);
    TestTrue(TEXT("Finch center of mass matches the exported prefab masses"),
        Body.CenterOfMassCm.Equals(FVector(1.858, 0.0, -141.064), 0.01));
    TestEqual(TEXT("Finch cockpit is instance 45"), Body.CockpitPartIndex, 45);
    const auto& CockpitExplosion = Body.Parts[45].Explosion;
    TestTrue(TEXT("The assembled cockpit keeps its authored explosion"), CockpitExplosion.bEnabled);
    TestEqual(TEXT("Cockpit impulse in N s"), CockpitExplosion.ImpulseNs, 1000.0f);
    TestEqual(TEXT("Cockpit terrain energy"), CockpitExplosion.TerrainEnergy, 100.0f);
    TestEqual(TEXT("Cockpit blast radius in cm"), CockpitExplosion.RadiusCm, 1000.0f);
    TestEqual(TEXT("Cockpit disconnection chance"), CockpitExplosion.DisconnectProbability, 0.375f);
    TestTrue(TEXT("Finch cockpit part is flagged"), Body.Parts[45].bCockpit);
    TestEqual(TEXT("Finch hover controller is instance 60"), Body.HoverControllerPartIndex, 60);
    TestEqual(TEXT("Finch publishes 38 power nodes"), Body.PowerNodeCount, 38);
    TestTrue(TEXT("Finch inertia is finite and positive"), Body.InertiaKgCm2.XX > 0.0 &&
        Body.InertiaKgCm2.YY > 0.0 && Body.InertiaKgCm2.ZZ > 0.0);

    // Fracture: remove the bridge between the cockpit and the tail.
    FDesignCatalog ChainCatalog;
    FDesignDocument Chain;
    FBlockGraph Graph;
    if (!TestTrue(TEXT("Build the chain graph"), BuildAssemblyChain(0, Chain, ChainCatalog, Graph)))
    {
        return false;
    }
    FShipBody ChainBody;
    if (!TestTrue(TEXT("Assemble the chain"), FShipBody::Build(Chain, ChainCatalog, ChainBody, Error)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("The chain is one component"), Graph.FindComponents().Num(), 1);

    FFracturePlan Plan;
    if (!TestTrue(TEXT("Plan a fracture"),
        FFracturePlan::Plan(ChainBody, Graph, {1}, Plan, Error)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Cockpit group keeps the unit"), Plan.RetainedPartIndices.Num(), 1);
    TestEqual(TEXT("Retained group is the cockpit"), Plan.RetainedPartIndices[0], 0);
    TestEqual(TEXT("Retained mass follows the remaining part"), Plan.RetainedMassKg, 1.0f, 0.001f);
    TestEqual(TEXT("One fragment breaks away"), Plan.Fragments.Num(), 1);
    if (Plan.Fragments.Num() == 1)
    {
        TestEqual(TEXT("Fragment keeps both tail blocks"), Plan.Fragments[0].PartIndices.Num(), 2);
        TestEqual(TEXT("Fragment mass is the tail mass"), Plan.Fragments[0].MassKg, 2.0f, 0.001f);
        TestTrue(TEXT("Fragment center of mass is halfway down the tail"),
            Plan.Fragments[0].CenterOfMassCm.Equals(FVector(250, 0, 0), 0.01));
    }

    // Losing the cockpit promotes the largest group instead of dropping the unit.
    FDesignCatalog HeadlessCatalog;
    FDesignDocument Headless;
    FBlockGraph HeadlessGraph;
    if (!TestTrue(TEXT("Build the headless chain"), BuildAssemblyChain(2, Headless, HeadlessCatalog, HeadlessGraph)))
    {
        return false;
    }
    FShipBody HeadlessBody;
    if (!TestTrue(TEXT("Assemble the headless chain"),
        FShipBody::Build(Headless, HeadlessCatalog, HeadlessBody, Error)))
    {
        AddError(Error);
        return false;
    }
    if (!TestTrue(TEXT("Plan a cockpit loss"), FFracturePlan::Plan(HeadlessBody, HeadlessGraph, {2}, Plan, Error)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Largest group is retained"), Plan.RetainedPartIndices.Num(), 2);
    TestEqual(TEXT("The retained group is the near pair"), Plan.RetainedPartIndices[0], 0);
    TestEqual(TEXT("The far block becomes a fragment"), Plan.Fragments.Num(), 1);

    TestTrue(TEXT("A fully destroyed hull plans nothing"),
        FFracturePlan::Plan(ChainBody, Graph, {0, 1, 2, 3}, Plan, Error) && Plan.RetainedPartIndices.IsEmpty() &&
        Plan.Fragments.IsEmpty());
    TestFalse(TEXT("An out-of-range destroyed index is rejected"),
        FFracturePlan::Plan(ChainBody, Graph, {9}, Plan, Error));
    FDesignCatalog ShortCatalog;
    FDesignDocument ShortDesign;
    FBlockGraph ShortGraph;
    if (!TestTrue(TEXT("Build a short graph"), BuildAssemblyChain(0, ShortDesign, ShortCatalog, ShortGraph)))
    {
        return false;
    }
    ShortDesign.Parts.RemoveAt(3);
    FShipBody ShortBody;
    if (!TestTrue(TEXT("Assemble the short chain"), FShipBody::Build(ShortDesign, ShortCatalog, ShortBody, Error)) ||
        !TestTrue(TEXT("Build the short chain graph"), FBlockGraph::Build(ShortDesign, ShortCatalog, ShortGraph, Error)))
    {
        AddError(Error);
        return false;
    }
    TestFalse(TEXT("A graph that does not cover the body is rejected"),
        FFracturePlan::Plan(ChainBody, ShortGraph, {1}, Plan, Error));

    // Velocity inheritance at a body point must include omega cross r.
    const FVector Velocity = VelocityAtPoint(FVector(100, 0, 0), FVector(0, 0, 1), FVector(0, 100, 0),
        FVector::ZeroVector);
    TestTrue(TEXT("Velocity at a point follows omega cross r"), Velocity.Equals(FVector(0, 0, 0), 0.001));
    return true;
}
#endif
