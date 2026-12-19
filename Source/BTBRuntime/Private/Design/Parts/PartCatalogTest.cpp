// Proves authored table and asset edits reach the runtime together, or fail as one snapshot.
#include "Design/Parts/PartCatalog.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Design/Parts/PartCatalogAsset.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBPartCatalogTest, "BTB.Design.PartCatalog",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBPartCatalogTest::RunTest(const FString& Parameters)
{
    using namespace BTB::Design;
    FDesignCatalog Catalog;
    FString Error;
    if (!TestTrue(TEXT("Load shipped catalog"), LoadPartCatalog(Catalog, Error)))
    {
        AddError(Error);
        return false;
    }
    const auto* Wing = Catalog.FindByPredicate([](const FDesignPartDefinition& Part)
    {
        return Part.Id == TEXT("btb.flight-wing");
    });
    const auto* WingController = Catalog.FindByPredicate([](const FDesignPartDefinition& Part)
    {
        return Part.Id == TEXT("btb.wing-surface-controller");
    });
    TestTrue(TEXT("Wing is registered with aerodynamic settings"), Wing && Wing->Wing.IsSet() &&
        Wing->Wing->AreaM2 > 0.0f);
    TestTrue(TEXT("Wing keeps the requested 2x2x1 footprint"), Wing &&
        Wing->GridSizeCells == FIntVector(2, 2, 1));
    TestTrue(TEXT("Wing controller is a powered load"), WingController && WingController->WingController.IsSet() &&
        WingController->Power.IsSet() && WingController->Power->Role == EBTBPartPowerRole::Load);
    TestTrue(TEXT("Wing controller keeps the requested 2x2x2 footprint"), WingController &&
        WingController->GridSizeCells == FIntVector(2, 2, 2));

    TestTrue(TEXT("Wing mesh and connectors span both horizontal axes"), Wing && Wing->Connection.IsSet() &&
        Wing->Connection->Connectors.Num() == 16 && Wing->Mesh.LoadSynchronous() &&
        Wing->Mesh->GetBounds().BoxExtent.Equals(FVector(100,100,21), 0.1));
    TestTrue(TEXT("Controller has full size housing"), WingController && WingController->Mesh.LoadSynchronous() &&
        WingController->Mesh->GetBounds().BoxExtent.Equals(FVector(100), 0.1));

    auto* Table = NewObject<UDataTable>();
    Table->RowStruct = FBTBPartStatsRow::StaticStruct();
    auto* Part = NewObject<UBTBPartAsset>();
    Part->PartId = TEXT("authoring-probe");
    Part->bHasConnections = true;
    Part->Connection.Connectors.Add({FVector(50, 0, 0), FVector::ForwardVector});
    Part->bHasPower = true;
    Part->Power.Role = EBTBPartPowerRole::Generator;
    Part->Power.OutputPower = 175;
    Part->Mesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube")));

    FBTBPartStatsRow Row;
    Row.Part = Part;
    Row.MassKg = 9;
    Row.MaxDurability = 225;
    const FName RowName(TEXT("DesignerFriendlyName"));
    Table->AddRow(RowName, Row);
    if (!TestTrue(TEXT("Resolve combined table and asset"), ResolvePartCatalog(*Table, Catalog, Error)) ||
        !TestEqual(TEXT("Only the registered row is visible"), Catalog.Num(), 1))
    {
        AddError(Error);
        return false;
    }
    const auto& Definition = Catalog[0];
    TestEqual(TEXT("Row name does not replace persisted part ID"), Definition.Id, Part->PartId);
    TestEqual(TEXT("Mass comes from the table"), Definition.MassKg, 9.0f);
    TestEqual(TEXT("Durability comes from the table"), Definition.MaxDurability, 225.0f);
    TestTrue(TEXT("Mesh comes from the asset"), Definition.Mesh.ToSoftObjectPath() == Part->Mesh.ToSoftObjectPath());
    TestTrue(TEXT("Connection comes from the asset"), Definition.Connection.IsSet() &&
        Definition.Connection->Connectors.Num() == 1 &&
        Definition.Connection->Connectors[0].PositionCm == FVector(50, 0, 0));
    TestTrue(TEXT("Power comes from the asset"), Definition.Power.IsSet() && Definition.Power->OutputPower == 175);

    const auto* Previous = Catalog.GetData();
    Part->Power.OutputPower = -1;
    TestFalse(TEXT("Invalid functional tuning rejects catalog"), ResolvePartCatalog(*Table, Catalog, Error));
    TestTrue(TEXT("Error names the bad row and parameter"), Error.Contains(RowName.ToString()) && Error.Contains(TEXT("power")));
    TestTrue(TEXT("Invalid part leaves prior snapshot intact"), Catalog.GetData() == Previous);
    Part->Power.OutputPower = 175;
    Table->AddRow(TEXT("Duplicate"), Row);
    TestFalse(TEXT("Duplicate stable part ID rejects catalog"), ResolvePartCatalog(*Table, Catalog, Error));
    TestTrue(TEXT("Duplicate leaves prior snapshot intact"), Catalog.GetData() == Previous);
    return true;
}
#endif
