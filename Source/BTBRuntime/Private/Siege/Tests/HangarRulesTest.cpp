// Covers hangar sizing, shell tiling and cost, upright/count validation, Finch clear-space fit, the dock pose
// and the deployment bay scan against the Meridian hangar layout.
#include "Siege/HangarRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Assembly/ShipAssembly.h"
#include "Design/DesignStore.h"
#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

using namespace BTB::Siege;

namespace
{
bool LoadMeridianHangars(TArray<FHangarPlacement>& Out, FString& OutError)
{
    const FString Path = FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/MeridianHangars.json");
    FString Text;
    if (!FFileHelper::LoadFileToString(Text, *Path))
    {
        OutError = FString::Printf(TEXT("Could not read %s"), *Path);
        return false;
    }

    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
    {
        OutError = TEXT("Meridian hangar fixture is not valid JSON.");
        return false;
    }

    const TArray<TSharedPtr<FJsonValue>>* Hangars = nullptr;
    if (!Root->TryGetArrayField(TEXT("hangars"), Hangars) || Hangars == nullptr)
    {
        OutError = TEXT("Meridian fixture has no hangar list.");
        return false;
    }

    for (const TSharedPtr<FJsonValue>& Value : *Hangars)
    {
        const TSharedPtr<FJsonObject> Object = Value.IsValid() ? Value->AsObject() : nullptr;
        if (!Object.IsValid())
        {
            OutError = TEXT("Meridian fixture contains a non-object hangar.");
            return false;
        }

        FHangarPlacement Hangar;
        Hangar.Id = Object->GetStringField(TEXT("id"));
        Hangar.Size.WidthM = static_cast<int32>(Object->GetNumberField(TEXT("widthM")));
        Hangar.Size.HeightM = static_cast<int32>(Object->GetNumberField(TEXT("heightM")));
        Hangar.Size.DepthM = static_cast<int32>(Object->GetNumberField(TEXT("depthM")));
        Hangar.Entrance = Object->GetStringField(TEXT("entrance")) == TEXT("roof")
            ? EHangarEntrance::Roof
            : EHangarEntrance::Front;
        Out.Add(Hangar);
    }

    return Out.Num() == 4;
}

bool LoadFinchBody(BTB::Assembly::FShipBody& Out, FString& OutError)
{
    BTB::Design::FDesignCatalog Catalog;
    if (!BTB::Design::FDesignStore::LoadCatalog(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"), Catalog, OutError))
    {
        return false;
    }

    BTB::Design::FDesignDocument Design;
    if (!BTB::Design::FDesignStore::Load(FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json"),
        Catalog, Design, OutError))
    {
        return false;
    }

    return BTB::Assembly::FShipBody::Build(Design, Catalog, Out, OutError);
}

int32 CountUniqueTileCenters(const TArray<FTransform>& Tiles)
{
    TSet<FIntVector> Centers;
    for (const FTransform& Tile : Tiles)
    {
        const FVector Location = Tile.GetLocation();
        Centers.Add(FIntVector(FMath::RoundToInt(Location.X), FMath::RoundToInt(Location.Y),
            FMath::RoundToInt(Location.Z)));
    }

    return Centers.Num();
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegeHangarRulesTest, "BTB.Siege.Hangar",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegeHangarRulesTest::RunTest(const FString& Parameters)
{
    FString Error;

    // Even sizing and design-grid conversion.
    TestEqual(TEXT("Zero floors to the minimum"), EvenHangarSize(0), 4);
    TestEqual(TEXT("Odd sizes round up to the shell grid"), EvenHangarSize(5), 6);
    TestEqual(TEXT("The authored maximum is kept"), EvenHangarSize(64), 64);
    TestEqual(TEXT("Oversized bays clamp to the building limit"), EvenHangarSize(65), 64);
    TestEqual(TEXT("Odd authored bays round up"), EvenHangarSize(21), 22);

    FHangarSize DesignMapped = FHangarSize::FromDesignGrid(FIntVector(32, 22, 12));
    TestTrue(TEXT("The design grid maps X to depth"), DesignMapped.DepthM == 32);
    TestTrue(TEXT("The design grid maps Y to width"), DesignMapped.WidthM == 22);
    TestTrue(TEXT("The design grid maps Z to height"), DesignMapped.HeightM == 12);
    TestTrue(TEXT("The design grid round-trips"), DesignMapped.ToDesignGrid() == FIntVector(32, 22, 12));

    // Shell tiling counts, uniqueness and bounds.
    FHangarSize Small;
    Small.WidthM = 4;
    Small.HeightM = 4;
    Small.DepthM = 4;
    TArray<FTransform> SmallTiles = HangarShellTiles(Small, EHangarEntrance::Front);
    TestEqual(TEXT("A 4x4x4 bay needs thirteen tiles"), HangarTileCount(Small, EHangarEntrance::Front), 13);
    TestEqual(TEXT("The 4x4x4 tiling matches its count"), SmallTiles.Num(), 13);
    TestEqual(TEXT("No shell tile center is duplicated"), CountUniqueTileCenters(SmallTiles), 13);
    for (const FTransform& Tile : SmallTiles)
    {
        const FVector Location = Tile.GetLocation();
        TestTrue(TEXT("Shell tiles stay inside the bay footprint"),
            FMath::Abs(Location.X) <= 200.0 + 0.1 && FMath::Abs(Location.Z) <= 200.0 + 0.1 &&
            FMath::Abs(Location.Y) <= 200.0 + 0.1);
    }

    FHangarSize Bay;
    Bay.WidthM = 20;
    Bay.HeightM = 10;
    Bay.DepthM = 24;
    const int32 FrontTiles = HangarTileCount(Bay, EHangarEntrance::Front);
    const int32 RoofTiles = HangarTileCount(Bay, EHangarEntrance::Roof);
    TestEqual(TEXT("The front tiling keeps the source count"), FrontTiles, 372);
    TestEqual(TEXT("The roof tiling swaps height and depth"), RoofTiles, 309);
    TestEqual(TEXT("Front tiles match the count"), HangarShellTiles(Bay, EHangarEntrance::Front).Num(), FrontTiles);
    TArray<FTransform> RoofTileList = HangarShellTiles(Bay, EHangarEntrance::Roof);
    TestEqual(TEXT("Roof tiles match the count"), RoofTileList.Num(), RoofTiles);
    TestEqual(TEXT("Roof tiles do not overlap"), CountUniqueTileCenters(RoofTileList), RoofTiles);

    // Shell cost: metal tiles plus the outer-surface assembly fee.
    FHangarPlacement FrontBay;
    FrontBay.Id = TEXT("bay");
    FrontBay.Size = Bay;
    FrontBay.Entrance = EHangarEntrance::Front;
    FHangarLimits Limits;
    Limits.MaximumCount = 6;
    Limits.ShellCoinsPerSquareMetre = 1;
    Limits.MetalCoinsPerCell = 5;
    TestEqual(TEXT("The front shell cost matches the source formula"), HangarShellCost(FrontBay, Limits),
        static_cast<int64>(372 * 4 * 5 + (20 * 24 * 2 + 10 * (20 + 24) * 2)));
    FHangarPlacement RoofBay = FrontBay;
    RoofBay.Entrance = EHangarEntrance::Roof;
    TestEqual(TEXT("A roof entrance costs fewer metal tiles"), HangarShellCost(RoofBay, Limits),
        static_cast<int64>(309 * 4 * 5 + (20 * 24 * 2 + 10 * (20 + 24) * 2)));

    // Meridian fixture: four hangars, two heavy front bays and two lighter roof bays.
    TArray<FHangarPlacement> Meridian;
    if (!LoadMeridianHangars(Meridian, Error))
    {
        AddError(FString::Printf(TEXT("Meridian hangar fixture: %s"), *Error));
        return false;
    }

    TestEqual(TEXT("Meridian exposes four hangars"), Meridian.Num(), 4);
    TestTrue(TEXT("The Meridian hangars pass validation"), ValidateHangars(Meridian, Limits, Error));
    TestTrue(TEXT("The heavy bay is front-facing"), Meridian[0].Entrance == EHangarEntrance::Front);
    TestTrue(TEXT("The lift bay is roof-facing"), Meridian[1].Entrance == EHangarEntrance::Roof);
    TestTrue(TEXT("The fixture keeps the 22 m heavy bay"), Meridian[0].Size.WidthM == 22);

    // Six is the supported ceiling: the seventh is rejected below with the same limits.
    TArray<FHangarPlacement> Six = Meridian;
    Six.Add(Meridian[0]);
    Six.Add(Meridian[1]);
    TestEqual(TEXT("A six-hangar base keeps six slots"), Six.Num(), 6);
    TestTrue(TEXT("Six hangars fit the default budget"), ValidateHangars(Six, Limits, Error));

    // Validation rejects a tilted, undersized or over-budget base.
    {
        TArray<FHangarPlacement> Tilted = Meridian;
        Tilted[0].Rotation = FQuat(FVector::RightVector, static_cast<float>(FMath::DegreesToRadians(10.0)));
        TestFalse(TEXT("A tilted hangar is rejected"), ValidateHangars(Tilted, Limits, Error));
        TestTrue(TEXT("The upright rejection is explained"), Error.Contains(TEXT("upright")));

        TArray<FHangarPlacement> Tiny = Meridian;
        Tiny[0].Size = FHangarSize{2, 2, 2};
        TestFalse(TEXT("An undersized bay is rejected"), ValidateHangars(Tiny, Limits, Error));

        TArray<FHangarPlacement> TooMany = Meridian;
        TooMany.Add(Meridian[0]);
        TooMany.Add(Meridian[1]);
        TooMany.Add(Meridian[2]);
        TestFalse(TEXT("Seven hangars exceed the default budget"), ValidateHangars(TooMany, Limits, Error));
        TestTrue(TEXT("The hangar budget is explained"), Error.Contains(TEXT("at most 6")));

        FHangarLimits Generous = Limits;
        Generous.MaximumCount = 99;
        TestFalse(TEXT("The configured count is clamped to six"), ValidateHangars(TooMany, Generous, Error));
    }

    // Finch clearance uses real assembled bounds.
    BTB::Assembly::FShipBody Finch;
    TestTrue(TEXT("The Finch body assembles"), LoadFinchBody(Finch, Error));
    const FVector FinchSize = Finch.BoundsCm.GetSize();
    TestTrue(TEXT("Finch is 17.9 m wide"), FMath::IsNearlyEqual(FinchSize.Y, 1790.0, 2.0));
    TestTrue(TEXT("Finch is 7.4 m tall"), FMath::IsNearlyEqual(FinchSize.Z, 740.0, 2.0));
    TestTrue(TEXT("Finch is 17.9 m deep"), FMath::IsNearlyEqual(FinchSize.X, 1790.0, 2.0));

    FHangarPlacement HeavyBay = Meridian.Num() > 0 ? Meridian[0] : FHangarPlacement{};
    FHangarPlacement LiftBay = Meridian.Num() > 1 ? Meridian[1] : FHangarPlacement{};
    TestTrue(TEXT("Finch fits the heavy Meridian bay"), HangarFitsBlueprint(HeavyBay.Size, FinchSize));
    TestFalse(TEXT("Finch does not fit the lift bay"), HangarFitsBlueprint(LiftBay.Size, FinchSize));
    TestFalse(TEXT("An empty blueprint never fits"), HangarFitsBlueprint(HeavyBay.Size, FVector::ZeroVector));

    // Dock pose: center the hull and lift its lowest point just above the floor.
    const FTransform HangarTransform(FQuat::Identity, FVector(1000.0, 2000.0, 3000.0));
    const FTransform Dock = GetHangarDockTransform(HangarTransform, HeavyBay.Size, Finch.BoundsCm);
    TestTrue(TEXT("The dock pose keeps the hangar orientation"), Dock.GetRotation().Equals(HangarTransform.GetRotation()));
    TestTrue(TEXT("The dock pose centers the hull under the bay"),
        FMath::IsNearlyEqual(Dock.GetLocation().X, 1000.0 + -Finch.BoundsCm.GetCenter().X, 0.5) &&
        FMath::IsNearlyEqual(Dock.GetLocation().Y, 2000.0 + -Finch.BoundsCm.GetCenter().Y, 0.5));
    const double ExpectedFloorZ = 3000.0 - HeavyBay.Size.InnerSizeM().Y * 100.0 * 0.5 - Finch.BoundsCm.Min.Z;
    TestTrue(TEXT("The dock pose keeps the hull above the floor"),
        FMath::IsNearlyEqual(Dock.GetLocation().Z, ExpectedFloorZ, 0.5));

    // Deployment scan: the two heavy bays accept Finch, the lift bays report a clearance failure.
    TArray<FDeploymentSlotState> Slots;
    for (const FHangarPlacement& Hangar : Meridian)
    {
        FDeploymentSlotState Slot;
        Slot.bHasHangar = true;
        Slot.bOperational = true;
        Slot.bOccupied = false;
        Slot.HangarSizeM = Hangar.Size;
        Slots.Add(Slot);
    }

    FString Reason;
    TestEqual(TEXT("The first free heavy bay is selected"), FindDeploymentSlot(Slots, FinchSize, INDEX_NONE, Reason), 0);
    TestTrue(TEXT("A successful scan has no reason"), Reason.IsEmpty());
    if (Slots.Num() == 4)
    {
        Slots[0].bOccupied = true;
        TestEqual(TEXT("An occupied bay is skipped"), FindDeploymentSlot(Slots, FinchSize, INDEX_NONE, Reason), 2);
        Slots[0].bOccupied = false;

        TestEqual(TEXT("A requested lift bay is rejected"), FindDeploymentSlot(Slots, FinchSize, 1, Reason), INDEX_NONE);
        TestTrue(TEXT("The clearance rejection is explained"), Reason.Contains(TEXT("clear size")));

        for (FDeploymentSlotState& Slot : Slots)
        {
            Slot.bOccupied = true;
        }

        TestEqual(TEXT("A fully occupied base is rejected"), FindDeploymentSlot(Slots, FinchSize, INDEX_NONE, Reason),
            INDEX_NONE);
        TestTrue(TEXT("The occupancy rejection is explained"), Reason.Contains(TEXT("occupied")));

        for (FDeploymentSlotState& Slot : Slots)
        {
            Slot.bOccupied = false;
        }

        TestEqual(TEXT("An out-of-range request is rejected"), FindDeploymentSlot(Slots, FinchSize, 4, Reason), INDEX_NONE);
        TestTrue(TEXT("The range rejection is explained"), Reason.Contains(TEXT("Unknown deployment position")));

        TArray<FDeploymentSlotState> Pads = Slots;
        for (FDeploymentSlotState& Slot : Pads)
        {
            Slot.bHasHangar = false;
            Slot.bOperational = false;
            Slot.HangarSizeM = FHangarSize{4, 4, 4};
        }

        TestEqual(TEXT("A pad without a hangar accepts any hull"), FindDeploymentSlot(Pads, FinchSize, INDEX_NONE, Reason), 0);

        Slots[2].bOperational = false;
        TestEqual(TEXT("A destroyed hangar is rejected"), FindDeploymentSlot(Slots, FinchSize, 2, Reason), INDEX_NONE);
        TestTrue(TEXT("The destroyed hangar is explained"), Reason.Contains(TEXT("destroyed")));
    }

    return true;
}
#endif
