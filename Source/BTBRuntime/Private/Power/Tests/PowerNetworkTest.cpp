// Covers grid formation, shortfall splitting and the imported Finch power layout.
#include "Power/PowerNetwork.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

using namespace BTB::Design;
using namespace BTB::Power;

namespace
{
FPowerNode MakeGenerator(const FVector& Position, float OutputPower = 1000.0f)
{
    FPowerNode Node;
    Node.Role = EPowerRole::Generator;
    Node.LocalPositionCm = Position;
    Node.OutputPower = OutputPower;
    Node.bEnabled = true;
    return Node;
}

FPowerNode MakeRelay(const FVector& Position, float PowerRangeCm = 500.0f, float ConnectionRangeCm = 1000.0f)
{
    FPowerNode Node;
    Node.Role = EPowerRole::Relay;
    Node.LocalPositionCm = Position;
    Node.PowerRangeCm = PowerRangeCm;
    Node.ConnectionRangeCm = ConnectionRangeCm;
    Node.bEnabled = true;
    return Node;
}

FPowerNode MakeLoad(const FVector& Position, float MinWorkingPower = 10.0f, float StandardWorkingPower = 100.0f,
    bool bWorkRequested = true)
{
    FPowerNode Node;
    Node.Role = EPowerRole::Load;
    Node.LocalPositionCm = Position;
    Node.MinWorkingPower = MinWorkingPower;
    Node.StandardWorkingPower = StandardWorkingPower;
    Node.bWorkRequested = bWorkRequested;
    Node.bEnabled = true;
    return Node;
}

float ExpectedPower(const FPowerNode& Load)
{
    return FMath::Max(0.0f, FMath::Max(Load.MinWorkingPower, Load.StandardWorkingPower));
}

bool Covers(const FPowerNode& Load, const FPowerNode& Relay)
{
    const FVector Offset = Load.LocalPositionCm - Relay.LocalPositionCm;
    const double Range = FMath::Max(0.0f, Relay.PowerRangeCm);
    return FMath::Abs(Offset.X) <= Range && FMath::Abs(Offset.Y) <= Range && FMath::Abs(Offset.Z) <= Range;
}

bool SameState(const FPowerNodeState& First, const FPowerNodeState& Second)
{
    return First.CurrentPower == Second.CurrentPower && First.PotentialPower == Second.PotentialPower &&
        First.SupplyEfficiency == Second.SupplyEfficiency &&
        First.AvailableNetworkPower == Second.AvailableNetworkPower && First.bWorking == Second.bWorking;
}

const FDesignPartDefinition* FindPart(const FDesignCatalog& Catalog, const TCHAR* UnityPath)
{
    return Catalog.FindByPredicate([UnityPath](const FDesignPartDefinition& Entry)
    {
        return Entry.UnityPath.EndsWith(UnityPath);
    });
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBPowerNetworkTest, "BTB.Power.Network",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBPowerNetworkTest::RunTest(const FString& Parameters)
{
    FPowerNetwork Network;

    // One generator feeds two loads through one relay; the shortage splits by remaining demand.
    TArray<FPowerNode> Nodes = {MakeGenerator(FVector::ZeroVector, 100.0f), MakeRelay(FVector::ZeroVector),
        MakeLoad(FVector(100, 0, 0)), MakeLoad(FVector(-100, 0, 0))};
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Two loads share a short supply equally"), Network.GetState(2).CurrentPower, 50.0f, 0.001f);
    TestEqual(TEXT("Second load receives the same share"), Network.GetState(3).CurrentPower, 50.0f, 0.001f);
    TestEqual(TEXT("Relays report the grid output"), Network.GetState(1).AvailableNetworkPower, 100.0f, 0.001f);
    TestEqual(TEXT("Load reports the covering output"), Network.GetState(2).PotentialPower, 100.0f, 0.001f);
    TestEqual(TEXT("Half supply is half efficiency"), Network.GetState(2).SupplyEfficiency, 0.5f, 0.001f);
    TestTrue(TEXT("Load above its minimum works"), Network.GetState(2).bWorking);
    TestEqual(TEXT("Generators keep no load state"), Network.GetState(0).CurrentPower, 0.0f);

    // Unity's box comparisons are inclusive in every axis.
    Nodes = {MakeGenerator(FVector(1000, 0, 0)), MakeRelay(FVector::ZeroVector)};
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Relay connects at the connection limit"), Network.GetState(1).AvailableNetworkPower, 1000.0f);
    Nodes[0].LocalPositionCm = FVector(1000.5, 0, 0);
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Relay drops the generator past the limit"), Network.GetState(1).AvailableNetworkPower, 0.0f);

    Nodes = {MakeGenerator(FVector::ZeroVector, 100.0f), MakeRelay(FVector::ZeroVector),
        MakeLoad(FVector(500, 0, 0))};
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Load is covered at the power limit"), Network.GetState(2).CurrentPower, 100.0f, 0.001f);
    Nodes[2].LocalPositionCm = FVector(500.5, 0, 0);
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Load is uncovered past the power limit"), Network.GetState(2).CurrentPower, 0.0f);
    TestFalse(TEXT("Uncovered requested load does not work"), Network.GetState(2).bWorking);
    TestEqual(TEXT("Uncovered requested load reports no efficiency"), Network.GetState(2).SupplyEfficiency, 0.0f);

    // Coverage is measured in the hull frame. A diagonal pair that a world-aligned box would drop after a 45-degree
    // hull yaw stays covered because node positions never rotate with the hull.
    Nodes = {MakeGenerator(FVector::ZeroVector, 100.0f), MakeRelay(FVector::ZeroVector),
        MakeLoad(FVector(400, 400, 0))};
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Diagonal offset stays covered in the hull frame"), Network.GetState(2).CurrentPower, 100.0f,
        0.001f);
    const FVector WorldOffset = FQuat(FVector::UpVector, FMath::DegreesToRadians(45.0f)).RotateVector(
        FVector(400, 400, 0));
    TestTrue(TEXT("A world-aligned box would drop the diagonal load after a hull yaw"),
        FMath::Abs(WorldOffset.Y) > 500.0);

    // Working threshold and efficiency follow the source Power component.
    Nodes = {MakeGenerator(FVector::ZeroVector, 30.0f), MakeRelay(FVector::ZeroVector),
        MakeLoad(FVector::ZeroVector, 50.0f, 100.0f)};
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Short supply is delivered"), Network.GetState(2).CurrentPower, 30.0f, 0.001f);
    TestFalse(TEXT("Supply below the minimum does not start the load"), Network.GetState(2).bWorking);
    TestEqual(TEXT("A stalled load reports no efficiency"), Network.GetState(2).SupplyEfficiency, 0.0f);
    Nodes[2] = MakeLoad(FVector::ZeroVector, 10.0f, 100.0f);
    Network.Rebuild(Nodes);
    TestTrue(TEXT("Supply above the minimum starts the load"), Network.GetState(2).bWorking);
    TestEqual(TEXT("Partial supply scales efficiency"), Network.GetState(2).SupplyEfficiency, 0.3f, 0.001f);

    // Idle loads do not draw power; availability tracking registers coverage only.
    Nodes = {MakeGenerator(FVector::ZeroVector, 100.0f), MakeRelay(FVector::ZeroVector),
        MakeLoad(FVector::ZeroVector, 10.0f, 100.0f, false)};
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Idle load draws nothing"), Network.GetState(2).CurrentPower, 0.0f);
    TestEqual(TEXT("Idle load reports no coverage"), Network.GetState(2).PotentialPower, 0.0f);
    TestEqual(TEXT("Idle load is not short of power"), Network.GetState(2).SupplyEfficiency, 1.0f);
    Nodes[2].bTrackAvailability = true;
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Tracked idle load reports coverage"), Network.GetState(2).PotentialPower, 100.0f);
    TestEqual(TEXT("Tracked idle load still draws nothing"), Network.GetState(2).CurrentPower, 0.0f);

    // Two grids that both cover one load top it up without exceeding the request.
    Nodes = {MakeGenerator(FVector::ZeroVector, 100.0f), MakeRelay(FVector::ZeroVector, 10000.0f),
        MakeGenerator(FVector(10000, 0, 0), 200.0f), MakeRelay(FVector(10000, 0, 0), 10000.0f),
        MakeLoad(FVector(5000, 0, 0), 10.0f, 300.0f)};
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Two grids sum their available output"), Network.GetState(4).PotentialPower, 300.0f, 0.001f);
    TestEqual(TEXT("Two grids top up the same load"), Network.GetState(4).CurrentPower, 300.0f, 0.001f);
    TestEqual(TEXT("Topped-up load is fully efficient"), Network.GetState(4).SupplyEfficiency, 1.0f, 0.001f);

    // Overlapping relays inside one grid collect a load only once.
    Nodes = {MakeGenerator(FVector::ZeroVector, 100.0f), MakeRelay(FVector::ZeroVector),
        MakeRelay(FVector(100, 0, 0)), MakeLoad(FVector(50, 0, 0))};
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Overlapping relays assign one grid output"), Network.GetState(3).CurrentPower, 100.0f, 0.001f);
    TestEqual(TEXT("Overlapping relays report one grid output"), Network.GetState(3).PotentialPower, 100.0f);

    // Disabling a participant removes it from the grid and clears the unreachable load.
    Nodes = {MakeGenerator(FVector::ZeroVector, 100.0f), MakeRelay(FVector::ZeroVector), MakeLoad(FVector::ZeroVector)};
    Network.Rebuild(Nodes);
    TestTrue(TEXT("Powered load works before disabling"), Network.GetState(2).bWorking);
    Nodes[1].bEnabled = false;
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Disabled relay supplies nothing"), Network.GetState(2).CurrentPower, 0.0f);
    TestFalse(TEXT("Disabled relay stops the load"), Network.GetState(2).bWorking);
    Nodes[1].bEnabled = true;
    Nodes[0].bEnabled = false;
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Disabled generator supplies nothing"), Network.GetState(1).AvailableNetworkPower, 0.0f);
    TestFalse(TEXT("Disabled generator stops the load"), Network.GetState(2).bWorking);
    Nodes[0].bEnabled = true;
    Nodes[2].bEnabled = false;
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Disabled load keeps a cleared state"), Network.GetState(2).SupplyEfficiency, 1.0f);
    TestFalse(TEXT("Disabled load never works"), Network.GetState(2).bWorking);

    // A zero-output or negative-output generator contributes nothing.
    Nodes = {MakeGenerator(FVector::ZeroVector, -5.0f), MakeRelay(FVector::ZeroVector), MakeLoad(FVector::ZeroVector)};
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Negative output is clamped"), Network.GetState(1).AvailableNetworkPower, 0.0f);
    TestFalse(TEXT("Nothing starts without output"), Network.GetState(2).bWorking);

    // Rebuilds are deterministic and Clear drops the allocation.
    Nodes = {MakeGenerator(FVector::ZeroVector, 100.0f), MakeRelay(FVector::ZeroVector), MakeLoad(FVector::ZeroVector)};
    Network.Rebuild(Nodes);
    TArray<FPowerNodeState> FirstCopy;
    FirstCopy.Append(Network.GetStates().GetData(), Network.GetStates().Num());
    Network.Rebuild(Nodes);
    bool bStable = FirstCopy.Num() == Network.GetStates().Num();
    for (int32 Index = 0; bStable && Index < FirstCopy.Num(); ++Index)
    {
        bStable = SameState(FirstCopy[Index], Network.GetStates()[Index]);
    }
    TestTrue(TEXT("Repeated rebuilds match state for state"), bStable);
    Network.Clear();
    TestEqual(TEXT("Clear keeps the node count"), Network.GetStates().Num(), 3);
    TestEqual(TEXT("Clear removes the allocation"), Network.GetState(2).CurrentPower, 0.0f);
    TestEqual(TEXT("Clear restores neutral efficiency"), Network.GetState(2).SupplyEfficiency, 1.0f);
    TestEqual(TEXT("Clear removes relay output"), Network.GetState(1).AvailableNetworkPower, 0.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBPowerCatalogTest, "BTB.Power.Catalog",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBPowerCatalogTest::RunTest(const FString& Parameters)
{
    FDesignCatalog Catalog;
    FString Error;
    if (!TestTrue(TEXT("Load catalog with power definitions"),
        FDesignStore::LoadCatalog(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"), Catalog, Error)))
    {
        AddError(Error);
        return false;
    }
    const FDesignPartDefinition* Generator = FindPart(Catalog, TEXT("PowerGeneratingUnit.prefab"));
    const FDesignPartDefinition* Relay = FindPart(Catalog, TEXT("PowerTransmissionDevice.prefab"));
    const FDesignPartDefinition* DoubleTurret = FindPart(Catalog, TEXT("ProjectileTurretDouble.prefab"));
    TestTrue(TEXT("Generator metadata matches the pinned prefab"), Generator && Generator->Power.IsSet() &&
        Generator->Power->Role == EPowerRole::Generator && Generator->Power->OutputPower == 4000.0f);
    TestTrue(TEXT("Relay metadata matches the pinned prefab"), Relay && Relay->Power.IsSet() &&
        Relay->Power->Role == EPowerRole::Relay && Relay->Power->PowerRangeCm == 500.0f &&
        Relay->Power->ConnectionRangeCm == 1000.0f);
    TestTrue(TEXT("Load metadata matches the pinned prefab"), DoubleTurret && DoubleTurret->Power.IsSet() &&
        DoubleTurret->Power->Role == EPowerRole::Load && DoubleTurret->Power->MinWorkingPower == 75.0f &&
        DoubleTurret->Power->StandardWorkingPower == 150.0f);
    TestTrue(TEXT("Parts without power components stay unset"),
        FindPart(Catalog, TEXT("1x1x1.prefab")) && !FindPart(Catalog, TEXT("1x1x1.prefab"))->Power.IsSet());

    const FDesignPartDefinition* Main = FindPart(Catalog, TEXT("MainThruster.prefab"));
    const FDesignPartDefinition* MainBig = FindPart(Catalog, TEXT("MainThrusterBig.prefab"));
    const FDesignPartDefinition* Hover = FindPart(Catalog, TEXT("HoverThruster.prefab"));
    TestTrue(TEXT("The small hover part resolves the original prefab ID and carries its flight and power settings"),
        Hover && Hover->Id == TEXT("29eb1bce55e48f44d806a223863d6e14") &&
        Hover->GridSizeCells == FIntVector(1, 1, 1) && Hover->Thrust.IsSet() &&
        Hover->Thrust->Kind == BTB::Flight::EThrusterKind::Hover && Hover->Thrust->MaxThrustN == 200.0f &&
        Hover->Thrust->MaxThrustChangeRateNPerSec == 75.0f && Hover->Power.IsSet() &&
        Hover->Power->MinWorkingPower == 50.0f && Hover->Power->StandardWorkingPower == 100.0f);
    TestTrue(TEXT("Small main thruster retains its pinned force and power load"), Main && Main->Thrust.IsSet() &&
        Main->Thrust->Kind == BTB::Flight::EThrusterKind::Main && Main->Thrust->MaxThrustN == 500.0f &&
        Main->Power.IsSet() && Main->Power->Role == EPowerRole::Load && Main->Power->MinWorkingPower == 50.0f);
    TestTrue(TEXT("Large main thruster retains its pinned force and power load"), MainBig && MainBig->Thrust.IsSet() &&
        MainBig->Thrust->Kind == BTB::Flight::EThrusterKind::Main && MainBig->Thrust->MaxThrustN == 4000.0f &&
        MainBig->Power.IsSet() && MainBig->Power->Role == EPowerRole::Load);

    // Salvage modules are ordinary power loads exported from the same pinned prefabs.
    const FDesignPartDefinition* CargoHold = FindPart(Catalog, TEXT("CargoHold.prefab"));
    const FDesignPartDefinition* CoinHold = FindPart(Catalog, TEXT("CoinHold.prefab"));
    const FDesignPartDefinition* BotContainer = FindPart(Catalog, TEXT("CollectionBotContainer.prefab"));
    TestTrue(TEXT("CargoHold is a 2x2x2 power load"), CargoHold && CargoHold->Power.IsSet() &&
        CargoHold->Power->Role == EPowerRole::Load && CargoHold->GridSizeCells == FIntVector(2, 2, 2));
    TestTrue(TEXT("CoinHold is a 1x1x1 power load"), CoinHold && CoinHold->Power.IsSet() &&
        CoinHold->Power->Role == EPowerRole::Load && CoinHold->GridSizeCells == FIntVector(1, 1, 1));
    TestTrue(TEXT("CollectionBotContainer is a 1x1x1 power load"), BotContainer && BotContainer->Power.IsSet() &&
        BotContainer->Power->Role == EPowerRole::Load && BotContainer->GridSizeCells == FIntVector(1, 1, 1));

    // Malformed power data rejects the whole catalog and keeps the previous one.
    auto& Files = IFileManager::Get();
    const FString Dir = FPaths::ProjectSavedDir() / TEXT("PowerTests") / FGuid::NewGuid().ToString();
    if (!TestTrue(TEXT("Create isolated directory"), Files.MakeDirectory(*Dir, true)))
    {
        return false;
    }
    struct FCleanup
    {
        FString Dir;
        ~FCleanup() { IFileManager::Get().DeleteDirectory(*Dir, false, true); }
    } Cleanup{Dir};

    TSharedRef<FJsonObject> BadPart = MakeShared<FJsonObject>();
    BadPart->SetStringField(TEXT("partId"), TEXT("bad-power"));
    BadPart->SetStringField(TEXT("resourcePath"), TEXT("Assets/Resources/Blocks/1x1x1.prefab"));
    BadPart->SetStringField(TEXT("role"), TEXT("block"));
    BadPart->SetNumberField(TEXT("massKg"), 1.0);
    BadPart->SetNumberField(TEXT("durability"), 100.0);
    TArray<TSharedPtr<FJsonValue>> GridCells;
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        GridCells.Add(MakeShared<FJsonValueNumber>(1.0));
    }
    BadPart->SetArrayField(TEXT("gridSizeCells"), GridCells);
    TSharedRef<FJsonObject> BadCollision = MakeShared<FJsonObject>();
    TArray<TSharedPtr<FJsonValue>> SizeCm;
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        SizeCm.Add(MakeShared<FJsonValueNumber>(90.0));
    }
    BadCollision->SetArrayField(TEXT("sizeCm"), SizeCm);
    BadCollision->SetNumberField(TEXT("speedThresholdCmPerSec"), 200.0);
    BadCollision->SetNumberField(TEXT("damagePerJoule"), 0.1);
    BadPart->SetObjectField(TEXT("collision"), BadCollision);
    TSharedRef<FJsonObject> BadPower = MakeShared<FJsonObject>();
    BadPower->SetStringField(TEXT("role"), TEXT("generator"));
    BadPower->SetNumberField(TEXT("outputPower"), -1.0);
    TArray<TSharedPtr<FJsonValue>> Offset;
    Offset.Add(MakeShared<FJsonValueNumber>(0.0));
    Offset.Add(MakeShared<FJsonValueNumber>(0.0));
    Offset.Add(MakeShared<FJsonValueNumber>(0.0));
    BadPower->SetArrayField(TEXT("offsetCm"), Offset);
    BadPart->SetObjectField(TEXT("power"), BadPower);
    TSharedRef<FJsonObject> BadRoot = MakeShared<FJsonObject>();
    BadRoot->SetNumberField(TEXT("schemaVersion"), 1.0);
    TArray<TSharedPtr<FJsonValue>> Rows;
    Rows.Add(MakeShared<FJsonValueObject>(BadPart));
    BadRoot->SetArrayField(TEXT("parts"), Rows);
    FString Json;
    if (!TestTrue(TEXT("Serialize malformed catalog"),
        FJsonSerializer::Serialize(BadRoot, TJsonWriterFactory<>::Create(&Json))))
    {
        return false;
    }
    const FString Path = Dir / TEXT("bad-catalog.json");
    const FDesignPartDefinition* Previous = Catalog.GetData();
    if (!TestTrue(TEXT("Write malformed catalog"), FFileHelper::SaveStringToFile(Json, *Path)))
    {
        return false;
    }
    TestFalse(TEXT("Negative outputPower rejects the catalog"), FDesignStore::LoadCatalog(Path, Catalog, Error));
    TestTrue(TEXT("Rejected catalog keeps the previous definitions"), Catalog.GetData() == Previous);

    // Power offsets are placed by the part pose and the unit root, without grid scale.
    FDesignCatalog Synthetic;
    FDesignPartDefinition RelayDefinition;
    RelayDefinition.Id = TEXT("relay-part");
    RelayDefinition.UnityPath = TEXT("Assets/Resources/Blocks/PowerTransmissionDevice.prefab");
    FPowerPartDefinition RelayPower;
    RelayPower.Role = EPowerRole::Relay;
    RelayPower.OffsetCm = FVector(100, 0, 0);
    RelayPower.PowerRangeCm = 500.0f;
    RelayPower.ConnectionRangeCm = 1000.0f;
    RelayDefinition.Power = RelayPower;
    Synthetic.Add(RelayDefinition);

    FDesignDocument Design;
    FDesignPart Part;
    Part.Id = TEXT("only-part");
    Part.TypeId = TEXT("relay-part");
    Part.LocalTransform = FTransform(FQuat(FVector::UpVector, HALF_PI), FVector::ZeroVector, FVector(2, 1, 1));
    Design.Parts.Add(Part);

    TArray<FPowerNode> Nodes;
    if (!TestTrue(TEXT("Resolve power nodes in unit space"),
        FPowerNetwork::BuildNodes(Design, Synthetic, Nodes, Error)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Only power parts become nodes"), Nodes.Num(), 1);
    TestTrue(TEXT("Part rotation places the offset in unit space"),
        Nodes[0].LocalPositionCm.Equals(FVector(0, 100, 0)));
    TestEqual(TEXT("Node keeps its design part index"), Nodes[0].PartIndex, 0);
    TestTrue(TEXT("Build starts with no work request"), Nodes[0].bEnabled && !Nodes[0].bWorkRequested);

    Design.Parts[0].TypeId = TEXT("missing-part");
    const FPowerNode* PreviousNodes = Nodes.GetData();
    TestFalse(TEXT("Unknown catalog part rejects assembly"),
        FPowerNetwork::BuildNodes(Design, Synthetic, Nodes, Error));
    TestTrue(TEXT("Failed assembly keeps the previous nodes"), Nodes.GetData() == PreviousNodes);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBPowerFinchTest, "BTB.Power.Finch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBPowerFinchTest::RunTest(const FString& Parameters)
{
    FDesignCatalog Catalog;
    FDesignDocument Design;
    TArray<FPowerNode> Nodes;
    FString Error;
    if (!FDesignStore::LoadCatalog(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"), Catalog, Error) ||
        !FDesignStore::Load(FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json"), Catalog, Design,
            Error) ||
        !FPowerNetwork::BuildNodes(Design, Catalog, Nodes, Error))
    {
        AddError(Error);
        return false;
    }

    int32 GeneratorCount = 0;
    int32 RelayCount = 0;
    int32 LoadCount = 0;
    float TotalOutput = 0.0f;
    float TotalDemand = 0.0f;
    for (FPowerNode& Node : Nodes)
    {
        GeneratorCount += Node.Role == EPowerRole::Generator ? 1 : 0;
        RelayCount += Node.Role == EPowerRole::Relay ? 1 : 0;
        LoadCount += Node.Role == EPowerRole::Load ? 1 : 0;
        if (Node.Role == EPowerRole::Generator)
        {
            TotalOutput += Node.OutputPower;
        }
        if (Node.Role == EPowerRole::Load)
        {
            Node.bWorkRequested = true;
            TotalDemand += ExpectedPower(Node);
        }
    }
    TestEqual(TEXT("Finch generators"), GeneratorCount, 2);
    TestEqual(TEXT("Finch relays"), RelayCount, 8);
    TestEqual(TEXT("Finch loads"), LoadCount, 28);
    TestEqual(TEXT("Finch output matches the exported prefabs"), TotalOutput, 8000.0f);
    TestEqual(TEXT("Finch demand matches the exported prefabs"), TotalDemand, 3090.0f);

    FPowerNetwork Network;
    Network.Rebuild(Nodes);
    for (int32 Index = 0; Index < Nodes.Num(); ++Index)
    {
        const FPowerNode& Node = Nodes[Index];
        const FPowerNodeState& State = Network.GetState(Index);
        if (Node.Role == EPowerRole::Load)
        {
            const FString LoadLabel = FString::Printf(TEXT("Load %s is supplied"), *Design.Parts[Node.PartIndex].Id);
            TestEqual(LoadLabel, State.CurrentPower, ExpectedPower(Node), 0.001f);
            TestTrue(TEXT("Every Finch load works"), State.bWorking);
            TestEqual(TEXT("Every Finch load reports the full grid output"), State.PotentialPower, 8000.0f);
        }
        else if (Node.Role == EPowerRole::Relay)
        {
            TestEqual(TEXT("Every Finch relay reports the grid output"), State.AvailableNetworkPower, 8000.0f);
        }
    }

    // The parity case: moving the only relay that covers a load away clears its allocation and stops it.
    int32 SingleLoadIndex = INDEX_NONE;
    int32 OwnerRelayIndex = INDEX_NONE;
    for (int32 LoadIndex = 0; LoadIndex < Nodes.Num() && SingleLoadIndex == INDEX_NONE; ++LoadIndex)
    {
        if (Nodes[LoadIndex].Role != EPowerRole::Load)
        {
            continue;
        }
        int32 CoveredRelays = 0;
        for (int32 RelayIndex = 0; RelayIndex < Nodes.Num(); ++RelayIndex)
        {
            if (Nodes[RelayIndex].Role == EPowerRole::Relay && Covers(Nodes[LoadIndex], Nodes[RelayIndex]))
            {
                ++CoveredRelays;
                OwnerRelayIndex = RelayIndex;
            }
        }
        if (CoveredRelays == 1)
        {
            SingleLoadIndex = LoadIndex;
        }
    }
    if (!TestTrue(TEXT("Finch has a load covered by exactly one relay"), SingleLoadIndex != INDEX_NONE))
    {
        return false;
    }
    int32 SharedLoadIndex = INDEX_NONE;
    for (int32 LoadIndex = 0; LoadIndex < Nodes.Num() && SharedLoadIndex == INDEX_NONE; ++LoadIndex)
    {
        if (LoadIndex == SingleLoadIndex || Nodes[LoadIndex].Role != EPowerRole::Load)
        {
            continue;
        }
        int32 CoveredRelays = 0;
        for (const FPowerNode& Relay : Nodes)
        {
            CoveredRelays += Relay.Role == EPowerRole::Relay && Covers(Nodes[LoadIndex], Relay) ? 1 : 0;
        }
        if (CoveredRelays > 1)
        {
            SharedLoadIndex = LoadIndex;
        }
    }
    if (!TestTrue(TEXT("Finch has a load covered by several relays"), SharedLoadIndex != INDEX_NONE))
    {
        return false;
    }

    TArray<FPowerNodeState> Powered;
    Powered.Append(Network.GetStates().GetData(), Network.GetStates().Num());
    const FVector RelayHome = Nodes[OwnerRelayIndex].LocalPositionCm;
    Nodes[OwnerRelayIndex].LocalPositionCm += FVector(100000, 0, 0);
    Network.Rebuild(Nodes);
    TestEqual(TEXT("Removing the only covering relay clears the allocation"),
        Network.GetState(SingleLoadIndex).CurrentPower, 0.0f);
    TestEqual(TEXT("The uncovered load loses its coverage"), Network.GetState(SingleLoadIndex).PotentialPower, 0.0f);
    TestFalse(TEXT("The uncovered load stops"), Network.GetState(SingleLoadIndex).bWorking);
    TestEqual(TEXT("The uncovered load reports no efficiency"),
        Network.GetState(SingleLoadIndex).SupplyEfficiency, 0.0f);
    TestTrue(TEXT("Loads covered elsewhere keep working"), Network.GetState(SharedLoadIndex).bWorking);
    TestEqual(TEXT("Loads covered elsewhere keep their allocation"),
        Network.GetState(SharedLoadIndex).CurrentPower, Powered[SharedLoadIndex].CurrentPower, 0.001f);

    Nodes[OwnerRelayIndex].LocalPositionCm = RelayHome;
    Network.Rebuild(Nodes);
    bool bRestored = Powered.Num() == Network.GetStates().Num();
    for (int32 Index = 0; bRestored && Index < Powered.Num(); ++Index)
    {
        bRestored = SameState(Powered[Index], Network.GetStates()[Index]);
    }
    TestTrue(TEXT("Reconnecting the relay restores every allocation"), bRestored);

    // Losing all generation clears every load without leaving stale allocations.
    for (FPowerNode& Node : Nodes)
    {
        if (Node.Role == EPowerRole::Generator)
        {
            Node.bEnabled = false;
        }
    }
    Network.Rebuild(Nodes);
    for (int32 Index = 0; Index < Nodes.Num(); ++Index)
    {
        if (Nodes[Index].Role == EPowerRole::Relay)
        {
            TestEqual(TEXT("Relays report no output without generators"), Network.GetState(Index).AvailableNetworkPower, 0.0f);
        }
        else if (Nodes[Index].Role == EPowerRole::Load)
        {
            TestEqual(TEXT("No generator leaves loads unpowered"), Network.GetState(Index).CurrentPower, 0.0f);
            TestFalse(TEXT("No generator stops loads"), Network.GetState(Index).bWorking);
        }
    }
    return true;
}
#endif
