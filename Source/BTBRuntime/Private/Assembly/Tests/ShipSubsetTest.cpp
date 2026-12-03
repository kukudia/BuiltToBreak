// Covers fragment body extraction: renumbered parts, recomputed mass properties and cockpit remapping.
#include "Assembly/ShipAssembly.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::Assembly;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBShipSubsetTest, "BTB.Assembly.Subset",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBShipSubsetTest::RunTest(const FString& Parameters)
{
    FShipBody Source;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        FPartPhysics& Part = Source.Parts.AddDefaulted_GetRef();
        Part.PartIndex = Index;
        Part.MassKg = 2.0f + Index;
        Part.Box.SizeCm = FVector(100.0);
        Part.Box.CenterCm = FVector(Index * 100.0, 0.0, 0.0);
        Part.bCockpit = Index == 2;
    }
    Source.MassKg = 2.0f + 3.0f + 4.0f + 5.0f;
    Source.CockpitPartIndex = 2;
    Source.HoverControllerPartIndex = 3;

    FShipBody Fragment;
    FString Error;
    if (!TestTrue(TEXT("A valid subset builds"), FShipBody::Subset(Source, {1, 2}, Fragment, Error)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("The fragment keeps both parts"), Fragment.Parts.Num(), 2);
    TestEqual(TEXT("Parts are renumbered from zero"), Fragment.Parts[0].PartIndex, 0);
    TestEqual(TEXT("The second part is renumbered"), Fragment.Parts[1].PartIndex, 1);
    TestEqual(TEXT("Mass is recomputed"), Fragment.MassKg, 7.0f, 1e-5f);
    TestEqual(TEXT("The cockpit is remapped"), Fragment.CockpitPartIndex, 1);
    TestEqual(TEXT("A missing hover controller becomes none"), Fragment.HoverControllerPartIndex, INDEX_NONE);
    TestEqual(TEXT("Center of mass follows the subset"), static_cast<float>(Fragment.CenterOfMassCm.X), 157.142853f, 1e-3f);

    TestFalse(TEXT("An empty subset is rejected"), FShipBody::Subset(Source, {}, Fragment, Error));
    TestTrue(TEXT("An empty subset reports an error"), !Error.IsEmpty());
    TestFalse(TEXT("An out-of-range index is rejected"), FShipBody::Subset(Source, {9}, Fragment, Error));

    if (!TestTrue(TEXT("The hover controller remaps when present"),
        FShipBody::Subset(Source, {3}, Fragment, Error)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("The hover controller index follows the new order"), Fragment.HoverControllerPartIndex, 0);
    TestEqual(TEXT("A cockpit-less fragment reports none"), Fragment.CockpitPartIndex, INDEX_NONE);
    return true;
}
#endif
