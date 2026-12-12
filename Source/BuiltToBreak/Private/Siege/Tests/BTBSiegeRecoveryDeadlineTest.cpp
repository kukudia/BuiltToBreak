// Exercises a collector stranded after the fleet docks through the real Meridian settlement path.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Bots/BTBCollectionBot.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/BTBSalvageSession.h"
#include "Siege/BTBSiegeStage.h"
#include "Sim/BTBVehicle.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBMainMenuWidget.h"

namespace
{
struct FRecoveryProbe
{
    int32 Step = 0;
    FString Save;
    TWeakObjectPtr<ABTBLootDrop> Pending;
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckRecoveryDeadline, FAutomationTestBase*, Test,
    TSharedRef<FRecoveryProbe>, Probe);

bool FCheckRecoveryDeadline::Update()
{
    using BTB::Siege::EPhase;
    if (FPlatformTime::Seconds() - StartTime > 75.0)
    {
        Test->AddError(FString::Printf(TEXT("Recovery deadline fixture timed out at step %d"), Probe->Step));
        return true;
    }
    const auto* Context = GEditor->GetPIEWorldContext();
    auto* World = Context ? Context->World() : nullptr;
    if (!World)
    {
        return false;
    }
    if (Probe->Step == 0)
    {
        auto* PC = Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController());
        auto* Menu = PC ? PC->GetMenuWidget() : nullptr;
        auto* Base = Menu ? Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("BaseCombo"))) : nullptr;
        auto* Entry = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("SiegeButton"))) : nullptr;
        if (!Base || !Entry)
        {
            return false;
        }
        Probe->Save = FPaths::ProjectSavedDir() / TEXT("BTB/RecoveryDeadline") /
            FGuid::NewGuid().ToString() / TEXT("SalvageFinch.design.json");
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Probe->Save), true);
        const FString Source = FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/SalvageFinch.design.json");
        if (!Test->TestTrue(TEXT("Create an isolated cargo save"),
            IFileManager::Get().Copy(*Probe->Save, *Source) == COPY_OK))
        {
            return true;
        }
        Menu->SetDesignLibrary({Probe->Save});
        Base->SetSelectedOption(TEXT("Meridian Airworks  [Example]"));
        Entry->OnClicked.Broadcast();
        ++Probe->Step;
        return false;
    }
    auto* Mode = World->GetAuthGameMode<ABTBWorldGameMode>();
    auto* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    if (!Stage || !Stage->IsStageReady())
    {
        return false;
    }
    Stage->SetDefenderShipAIEnabled(false);
    if (Probe->Step == 1)
    {
        Stage->SetReturnDesignPath(Probe->Save);
        Stage->WaveWeatherChance = 0.0f;
        Stage->bAutoAdvanceWaves = false;
        FString Status;
        if (!Test->TestTrue(TEXT("Deploy and begin the production wave"),
            Stage->DeployDefender(0, Status) && Stage->BeginWave(Status)))
        {
            Test->AddInfo(Status);
            return true;
        }
        ++Probe->Step;
    }
    if (Probe->Step == 2)
    {
        if (Stage->GetMatch().GetPhase() == EPhase::Battle)
        {
            Stage->DestroyAttackers();
            return false;
        }
        if (Stage->GetMatch().GetPhase() != EPhase::Returning)
        {
            Test->AddError(TEXT("The fixture must reach Returning before settlement"));
            return true;
        }
        auto* Session = Stage->FindComponentByClass<UBTBSalvageSession>();
        auto* Carrier = Session ? Session->GetCarrier() : nullptr;
        ABTBCollectionBot* Collector = nullptr;
        for (TActorIterator<ABTBCollectionBot> It(World); It; ++It)
        {
            if (It->GetOwner() == Stage)
            {
                Collector = *It;
                break;
            }
        }
        if (!Test->TestTrue(TEXT("The live cargo carrier owns a collector"), Carrier && Collector))
        {
            return true;
        }
        Session->FinishRecovery();
        Session->ResumeCollection();
        BTB::Salvage::FCargoItem Item;
        Item.Kind = BTB::Salvage::ECargoKind::SpecialPart;
        Item.Amount = 1;
        Item.ResourcePath = TEXT("Assets/Resources/Blocks/Turret.prefab");
        Probe->Pending = Session->SpawnDrop(Item, Carrier->GetActorLocation() + FVector(2500, 0, 500));
        BTB::Bots::FCollectionBotConfig Config;
        Config.bRequiresPower = false;
        Collector->Initialize(Session, Carrier, FVector(0, 0, 200), Config, Collector->GetBotId());
        Collector->Tick(0.01f);
        Collector->SetActorTickEnabled(false);
        if (!Test->TestFalse(TEXT("A stranded airborne collector blocks normal settlement"), Session->AreBotsIdle()))
        {
            return true;
        }
        ++Probe->Step;
    }
    if (Probe->Step == 3)
    {
        if (Stage->GetWaveClearAge() < 4.0 || Stage->GetDeployedCount() == 0 ||
            Stage->GetDockedCount() != Stage->GetDeployedCount())
        {
            return false;
        }
        auto* Session = Stage->FindComponentByClass<UBTBSalvageSession>();
        // The accelerated deadline tick also advances normal coin attraction. Keep uncollected
        // coins out of range so this fixture measures preservation, not legitimate new deposits.
        for (TActorIterator<ABTBLootDrop> It(World); It; ++It)
        {
            if (It->GetItem().Kind == BTB::Salvage::ECargoKind::Coins && !It->IsConsumed())
            {
                It->SetActorLocation(FVector(0, 0, 1000000));
            }
        }
        const int32 Cargo = Session->CountRetainedCargo(BTB::Salvage::ECargoKind::Coins);
        const int64 Expected = Stage->GetMatch().GetCoins() + Stage->GetMatch().GetPendingCoins();
        Stage->Tick(static_cast<float>(Stage->GetPhaseClock().GetRemainingSeconds() + 0.1));
        Test->TestTrue(TEXT("The global deadline settles even with a stranded collector"),
            Stage->GetMatch().GetPhase() == EPhase::Intermission && Stage->GetReturnSettlements() == 1);
        Test->TestTrue(TEXT("Pending reward settles and the return clock stops"),
            Stage->GetMatch().GetCoins() <= Expected && Stage->GetMatch().GetPendingCoins() == 0 &&
            !Stage->GetPhaseClock().IsActive());
        Test->TestEqual(TEXT("Deadline recovery preserves cargo already aboard the docked ship"),
            Session->CountRetainedCargo(BTB::Salvage::ECargoKind::Coins), Cargo);
        Test->TestTrue(TEXT("The isolated cargo save is written"), Stage->WasReturnCargoSaved());
        Test->TestTrue(TEXT("Undelivered special loot remains in the world"),
            Probe->Pending.IsValid() && Probe->Pending->IsAvailable());
        Stage->Tick(0.1f);
        Test->TestEqual(TEXT("Repeated ticks cannot settle the wave twice"), Stage->GetReturnSettlements(), 1);
        return true;
    }
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBRecoveryDeadlineTest, "BTB.Editor.SiegeRecoveryDeadline",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBRecoveryDeadlineTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckRecoveryDeadline(this, MakeShared<FRecoveryProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
