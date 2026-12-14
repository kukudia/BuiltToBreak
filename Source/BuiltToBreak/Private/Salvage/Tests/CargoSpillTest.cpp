// Checks that a destroyed carrier cargo hold spills its contents through the production fracture path.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Design/DesignStore.h"

#include "Design/Parts/PartCatalog.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Bots/BTBCollectionBot.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/BTBSalvageSession.h"
#include "Sim/BTBVehicle.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckCargoSpill, FAutomationTestBase*, Test);

bool FCheckCargoSpill::Update()
{
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    if (!World)
    {
        if (FPlatformTime::Seconds() - StartTime > 60.0)
        {
            Test->AddError(TEXT("Exploration PIE did not start"));
            return true;
        }
        return false;
    }

    BTB::Design::FDesignCatalog Catalog;
    BTB::Design::FDesignDocument Design;
    FString Error;
    if (!Test->TestTrue(TEXT("Read the salvage catalog"),
        BTB::Design::LoadPartCatalog(Catalog, Error) &&
            BTB::Design::FDesignStore::Load(
                FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/SalvageFinch.design.json"),
                Catalog, Design, Error)))
    {
        Test->AddError(Error);
        return true;
    }

    int32 CoinHoldIndex = INDEX_NONE;
    int32 SpecialHoldIndex = INDEX_NONE;
    for (int32 Index = 0; Index < Design.Parts.Num(); ++Index)
    {
        const FString& Path = Design.Parts[Index].ResourcePath;
        if (Path.EndsWith(TEXT("CoinHold.prefab"), ESearchCase::IgnoreCase))
        {
            CoinHoldIndex = Index;
        }
        else if (SpecialHoldIndex == INDEX_NONE &&
            (Path.EndsWith(TEXT("CargoHold.prefab"), ESearchCase::IgnoreCase) ||
                Path.EndsWith(TEXT("TechnologyHold.prefab"), ESearchCase::IgnoreCase)))
        {
            SpecialHoldIndex = Index;
        }
    }
    if (!Test->TestTrue(TEXT("The fixture owns a coin hold and a special hold"),
        CoinHoldIndex != INDEX_NONE && SpecialHoldIndex != INDEX_NONE))
    {
        return true;
    }
    BTB::Salvage::FCargoItem Authored;
    Authored.Kind = BTB::Salvage::ECargoKind::Coins;
    Authored.Amount = 7;
    Design.Parts[CoinHoldIndex].Cargo = TArray<BTB::Salvage::FCargoItem>{Authored};
    BTB::Salvage::FCargoItem SpecialA;
    SpecialA.Kind = BTB::Salvage::ECargoKind::SpecialPart;
    SpecialA.ResourcePath = TEXT("Assets/Resources/Blocks/Turret.prefab");
    SpecialA.Amount = 1;
    BTB::Salvage::FCargoItem SpecialB = SpecialA;
    SpecialB.ResourcePath = TEXT("Assets/Resources/Blocks/CargoHold.prefab");
    Design.Parts[SpecialHoldIndex].Cargo = TArray<BTB::Salvage::FCargoItem>{SpecialA, SpecialB};

    ABTBVehicle* Ship = World->SpawnActor<ABTBVehicle>(FVector(0, 0, 35000), FRotator::ZeroRotator);
    if (!Test->TestNotNull(TEXT("Cargo carrier"), Ship) ||
        !Test->TestTrue(TEXT("The carrier assembles with the authored hold"), Ship->InitializeFromDesign(Design, Catalog, Error)))
    {
        Test->AddError(Error);
        return true;
    }
    Ship->SetHoverRequested(true);

    AActor* Owner = World->SpawnActor<AActor>();
    UBTBSalvageSession* Session = NewObject<UBTBSalvageSession>(Owner);
    if (!Test->TestNotNull(TEXT("Salvage session owner"), Owner) ||
        !Test->TestNotNull(TEXT("Salvage session"), Session))
    {
        return true;
    }
    Session->RegisterComponent();
    Session->Start(17);
    Session->BindCarrier(*Ship, 10000.0f);
    Test->TestEqual(TEXT("Binding restores the authored coins"), Session->CountRetainedCargo(BTB::Salvage::ECargoKind::Coins), 7);

    int32 ExpectedHolds = 0;
    for (const BTB::Design::FDesignPart& Part : Design.Parts)
    {
        if (Part.ResourcePath.EndsWith(TEXT("CargoHold.prefab"), ESearchCase::IgnoreCase) ||
            Part.ResourcePath.EndsWith(TEXT("CoinHold.prefab"), ESearchCase::IgnoreCase) ||
            Part.ResourcePath.EndsWith(TEXT("TechnologyHold.prefab"), ESearchCase::IgnoreCase))
        {
            ++ExpectedHolds;
        }
    }
    Session->UpdateCollection(1.0f / 60.0f);
    Test->TestEqual(TEXT("Every bound hold gets a gauge and a power lamp"),
        Session->GetCargoVisualCount(), ExpectedHolds);
    float CoinFill = -1.0f;
    bool bCoinPowered = false;
    Test->TestTrue(TEXT("The coin gauge reads the bound contents"),
        Session->TryGetCargoVisual(Design.Parts[CoinHoldIndex].Id, CoinFill, bCoinPowered) &&
        FMath::IsNearlyEqual(CoinFill, 7.0f / 100.0f, 0.005f));
    int32 SpecialCount = -1;
    Test->TestTrue(TEXT("The special hold shows one marker per stored part"),
        Session->TryGetCargoSpecialCount(Design.Parts[SpecialHoldIndex].Id, SpecialCount) &&
        SpecialCount == 2);
    int32 CoinSpecials = -1;
    Test->TestTrue(TEXT("The coin hold has no special markers"),
        Session->TryGetCargoSpecialCount(Design.Parts[CoinHoldIndex].Id, CoinSpecials) && CoinSpecials == 0);

    const int32 CargoIndex = Design.Parts.IndexOfByPredicate([](const auto& Part)
    {
        return Part.ResourcePath.EndsWith(TEXT("/CargoHold.prefab"), ESearchCase::IgnoreCase);
    });
    ABTBCollectionBot* Collector = nullptr;
    for (TActorIterator<ABTBCollectionBot> It(World); It; ++It)
    {
        if (It->GetOwner() == Owner)
        {
            Collector = *It;
            break;
        }
    }
    if (Test->TestTrue(TEXT("Recovery fixture has a collector and compatible hold"), Collector && CargoIndex != INDEX_NONE))
    {
        const auto* Bay = Design.Parts.FindByPredicate([](const auto& Part)
        {
            return Part.ResourcePath.EndsWith(TEXT("/CollectionBotContainer.prefab"), ESearchCase::IgnoreCase);
        });
        if (Test->TestNotNull(TEXT("Collector retains its authored container"), Bay))
        {
            const FVector Dock = Ship->GetActorTransform().TransformPosition(
                Bay->LocalTransform.TransformPositionNoScale(FVector(0, 0, 10)));
            Test->TestTrue(TEXT("Collector docks at its container instead of hovering two metres above it"),
                Collector->IsDocked() && Collector->GetActorLocation().Equals(Dock, 1.0));
        }
        const int32 StoredBefore = Session->CountRetainedCargo(BTB::Salvage::ECargoKind::SpecialPart);
        auto* Pending = Session->SpawnDrop(SpecialA, Ship->GetActorLocation() + FVector(300, 0, 0));
        Test->TestTrue(TEXT("The collector can reserve a pending special part"), Session->TryClaimLoot(
            Pending->GetDropId(), Design.Parts[CargoIndex].Id, Collector->GetBotId()));
        Test->TestFalse(TEXT("Reserved packets cannot merge"), Pending->TryStack(SpecialA));
        Session->CarryLoot(Pending->GetDropId(), Collector);
        Session->FinishRecovery();
        Test->TestTrue(TEXT("Deadline recovery makes all collectors idle"), Session->AreBotsIdle() && Collector->IsDocked());
        Test->TestTrue(TEXT("Undelivered cargo stays available in the field"), Pending->IsAvailable() && !Pending->IsCarried());
        Test->TestEqual(TEXT("Recovery preserves already stored special cargo"),
            Session->CountRetainedCargo(BTB::Salvage::ECargoKind::SpecialPart), StoredBefore);
        Test->TestEqual(TEXT("Recovery preserves already stored coins"),
            Session->CountRetainedCargo(BTB::Salvage::ECargoKind::Coins), 7);
        Test->TestFalse(TEXT("Collection pauses during intermission"), Session->IsCollectionActive());
        Session->ResumeCollection();
        Test->TestTrue(TEXT("The next wave can collect again"), Session->IsCollectionActive());
        TArray<int32> Generators;
        const auto Nodes = Ship->GetPowerNodes();
        for (int32 Node = 0; Node < Nodes.Num(); ++Node)
        {
            if (Nodes[Node].Role == BTB::Power::EPowerRole::Generator && Nodes[Node].bEnabled)
            {
                Generators.Add(Node);
                Ship->SetPowerNodeEnabled(Node, false);
            }
        }
        Session->UpdateCollection(0.01f);
        Collector->Tick(0.01f);
        Test->TestTrue(TEXT("The powerless collector stays docked even with a target"),
            Collector->IsDocked() && Collector->GetMission().HasTarget());
        Test->TestTrue(TEXT("A powerless docked collector and nearby special loot cannot deadlock return"),
            Session->AreBotsIdle());
        Session->FinishRecovery();
        Test->TestTrue(TEXT("Recovery releases the powerless launch claim"), Pending->IsAvailable());
        for (const int32 Node : Generators)
        {
            Ship->SetPowerNodeEnabled(Node, true);
        }
        Session->ResumeCollection();
        Test->TestTrue(TEXT("A collector can reserve cargo again before it is destroyed"), Session->TryClaimLoot(
            Pending->GetDropId(), Design.Parts[CargoIndex].Id, Collector->GetBotId()));
        Collector->Destroy();
        Session->UpdateCollection(0.01f);
        Test->TestTrue(TEXT("Nearby special loot without a live collector cannot block settlement"), Session->AreBotsIdle());
        Session->FinishRecovery();
        Test->TestTrue(TEXT("Recovery also releases claims orphaned by destroyed collectors"), Pending->IsAvailable());
        Session->ResumeCollection();
        Test->TestFalse(TEXT("Different parts remain separate"), Pending->TryStack(SpecialB));
        Test->TestTrue(TEXT("Unclaimed identical parts preserve their combined amount"),
            Pending->TryStack(SpecialA) && Pending->GetItem().Amount == 2);
        Pending->Destroy();
    }

    const int32 DropsBefore = Session->GetDropCount();
    const FTransform HoldPose = Ship->GetPartWorldTransform(CoinHoldIndex);
    Ship->ApplyWeaponHit(HoldPose.GetLocation(), 1.0e6f, World->GetTimeSeconds());
    const bool bFractured = Ship->FractureDestroyedParts();
    Test->TestTrue(TEXT("The damaged hold leaves the carrier"), bFractured && !Ship->IsPartAlive(CoinHoldIndex));

    Test->TestEqual(TEXT("A destroyed hold spills exactly one packet"), Session->GetDropCount(), DropsBefore + 1);
    const auto& Drops = Session->GetDrops();
    const ABTBLootDrop* Drop = Drops.IsEmpty() ? nullptr : Drops.Last().Get();
    Test->TestTrue(TEXT("The packet carries the hold contents"),
        Drop && Drop->GetItem().Kind == BTB::Salvage::ECargoKind::Coins && Drop->GetItem().Amount == 7);
    Test->TestEqual(TEXT("The released hold no longer counts its coins"),
        Session->CountRetainedCargo(BTB::Salvage::ECargoKind::Coins), 0);

    Test->TestFalse(TEXT("A second fracture without new damage does nothing"), Ship->FractureDestroyedParts());
    Test->TestEqual(TEXT("The destroyed hold never spills twice"), Session->GetDropCount(), DropsBefore + 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBCargoSpillTest, "BTB.Editor.CargoSpill",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBCargoSpillTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckCargoSpill(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
