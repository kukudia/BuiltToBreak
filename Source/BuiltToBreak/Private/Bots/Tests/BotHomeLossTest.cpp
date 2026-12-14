// Fracture the collector's container while it owns a packet. Refit must replace only the lost drone.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Bots/BTBCollectionBot.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/BTBSalvageSession.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckBotHomeLoss, FAutomationTestBase*, Test);

bool FCheckBotHomeLoss::Update()
{
    const auto* Context = GEditor->GetPIEWorldContext();
    auto* World = Context ? Context->World() : nullptr;
    if (!World)
    {
        if (FPlatformTime::Seconds() - StartTime > 45.0)
        {
            Test->AddError(TEXT("Exploration PIE did not start"));
            return true;
        }
        return false;
    }
    auto* Ship = World->SpawnActor<ABTBVehicle>(FVector(0, 0, 35000), FRotator::ZeroRotator);
    if (!Test->TestNotNull(TEXT("Carrier"), Ship))
    {
        return true;
    }
    Ship->DesignFile.FilePath = TEXT("Docs/Migration/Fixtures/SalvageFinch.design.json");
    FString Error;
    if (!Ship->InitializeVehicle(Error))
    {
        Test->AddError(Error);
        return true;
    }
    const auto& Parts = Ship->GetDesign().Parts;
    const int32 Bay = Parts.IndexOfByPredicate([](const auto& Part)
    {
        return Part.ResourcePath.EndsWith(TEXT("/CollectionBotContainer.prefab"));
    });
    const int32 Hold = Parts.IndexOfByPredicate([](const auto& Part)
    {
        return Part.ResourcePath.EndsWith(TEXT("/CargoHold.prefab"));
    });
    auto* Session = NewObject<UBTBSalvageSession>(Ship);
    Session->RegisterComponent();
    Session->BindCarrier(*Ship, 10000);
    Session->UpdateCollection(0.01f);
    ABTBCollectionBot* Bot = nullptr;
    for (TActorIterator<ABTBCollectionBot> It(World); It; ++It)
    {
        if (It->GetOwner() == Ship)
        {
            Bot = *It;
            break;
        }
    }
    if (!Test->TestTrue(TEXT("Fixture has one collector and a hold"),
        Bot && Session->GetBotCount() == 1 && Bay != INDEX_NONE && Hold != INDEX_NONE))
    {
        return true;
    }
    BTB::Salvage::FCargoItem Cargo;
    Cargo.Kind = BTB::Salvage::ECargoKind::SpecialPart;
    Cargo.ResourcePath = TEXT("Assets/Resources/Blocks/CargoHold.prefab");
    Cargo.Amount = 1;
    auto* Drop = Session->SpawnDrop(Cargo, Ship->GetActorLocation() + FVector(0, 0, 800));
    if (!Test->TestTrue(TEXT("Collector reserves a hold"),
        Drop && Session->TryClaimLoot(Drop->GetDropId(), Parts[Hold].Id, Bot->GetBotId())))
    {
        return true;
    }
    Session->CarryLoot(Drop->GetDropId(), Bot);
    Test->TestTrue(TEXT("Carrying before loss"), Drop->IsCarried());
    Ship->GetDamageModel().ApplyDamage(Bay, 100000, World->GetTimeSeconds());
    Test->TestTrue(TEXT("Destroyed bay leaves hull"), Ship->FractureDestroyedParts() && !Ship->IsPartAlive(Bay));
    Test->TestTrue(TEXT("Gone without a tick"), !IsValid(Bot) && Session->GetBotCount() == 0);
    Test->TestTrue(TEXT("Packet immediately available"), Drop->IsAvailable() && !Drop->IsCarried());
    Ship->GetHull()->SetSimulatePhysics(false);
    if (!Ship->RefitAtDock(FTransform(FVector(0, 0, 100000)), Error))
    {
        Test->AddError(Error);
        return true;
    }
    Session->RestoreRefittedHolds(*Ship);
    Session->RestoreRefittedHolds(*Ship);
    Test->TestEqual(TEXT("Repeated refit restores exactly one collector"), Session->GetBotCount(), 1);
    Session->UnbindCarrier();
    Test->TestEqual(TEXT("Unbind clears the new home"), Session->GetBotCount(), 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBBotHomeLossTest, "BTB.Editor.BotHomeLoss",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBBotHomeLossTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBotHomeLoss(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
