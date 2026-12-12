// Exercises paid dock refits and one automatic settlement through the production Siege entry.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Siege/BTBSiegeStage.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBMainMenuWidget.h"

namespace
{
struct FFleetRefitProbe
{
    TWeakObjectPtr<ABTBVehicle> Defender;
    int32 Step = 0;
    int32 DamagedPart = INDEX_NONE;
    int32 LostPart = INDEX_NONE;
    int32 OriginalParts = 0;
    int64 PurchasePrice = 0;
    int64 SettlementBalance = 0;
    int64 AutomaticPrice = 0;
    double SettledAt = 0.0;
    FVector DockLocation = FVector::ZeroVector;
    bool bObservedPoweredRecovery = false;
    bool bObservedPoweredLaunch = false;
    int64 DockedPrice = INDEX_NONE;
    int32 ContactsBeforeRecovery = 0;
    FString SavePath;
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FRunBTBSiegeFleetRefit, FAutomationTestBase*, Test,
    TSharedRef<FFleetRefitProbe>, Probe);

bool FRunBTBSiegeFleetRefit::Update()
{
    using BTB::Siege::EPhase;
    const double Now = FPlatformTime::Seconds();
    if (Now - StartTime > 65.0)
    {
        Test->AddError(FString::Printf(TEXT("Fleet refit timed out at step %d"), Probe->Step));
        return true;
    }
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    if (!World)
    {
        return false;
    }
    if (Probe->Step == 0)
    {
        auto* Controller = Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController());
        auto* Menu = Controller ? Controller->GetMenuWidget() : nullptr;
        auto* Base = Menu ? Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("BaseCombo"))) : nullptr;
        auto* Design = Menu ? Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("DesignCombo"))) : nullptr;
        auto* Entry = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("SiegeButton"))) : nullptr;
        if (!Base || !Design || !Entry)
        {
            return false;
        }
        Base->SetSelectedOption(TEXT("Meridian Airworks  [Example]"));
        const FString Sample = FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/SalvageFinch.design.json");
        Probe->SavePath = FPaths::ProjectSavedDir() / TEXT("BTB/FleetRefitTest") /
            FGuid::NewGuid().ToString() / TEXT("SalvageFinch.design.json");
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Probe->SavePath), true);
        if (IFileManager::Get().Copy(*Probe->SavePath, *Sample) != COPY_OK)
        {
            Test->AddError(TEXT("Could not copy the isolated SalvageFinch settlement file."));
            return true;
        }
        Menu->SetDesignLibrary({Probe->SavePath});
        if (!Test->TestTrue(TEXT("Open the formal Meridian entry with an isolated SalvageFinch"),
            Menu->GetSelectedDesignPath() == Probe->SavePath && Entry->GetIsEnabled()))
        {
            return true;
        }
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
    const auto& Match = Stage->GetMatch();
    FString Status;
    if (Probe->Step == 1)
    {
        Stage->SetReturnDesignPath(Probe->SavePath);
        Stage->WaveWeatherChance = 0.0f;
        const int64 Balance = Match.GetCoins();
        if (!Test->TestTrue(TEXT("Deploy the Finch in bay 1"), Stage->DeployDefender(0, Status)))
        {
            Test->AddInfo(Status);
            return true;
        }
        Probe->PurchasePrice = Balance - Match.GetCoins();
        for (TActorIterator<ABTBVehicle> It(World); It; ++It)
        {
            if (It->GetOwner() == Stage)
            {
                Probe->Defender = *It;
                break;
            }
        }
        auto* Ship = Probe->Defender.Get();
        if (!Test->TestNotNull(TEXT("The stage owns the deployed defender"), Ship))
        {
            return true;
        }
        Probe->OriginalParts = Ship->GetRetainedPartCount();
        Probe->DockLocation = Ship->GetActorLocation();
        Probe->LostPart = Ship->GetDesign().Parts.IndexOfByPredicate([](const auto& Part)
        {
            return Part.ResourcePath.EndsWith(TEXT("/CoinHold.prefab"), ESearchCase::IgnoreCase);
        });
        Probe->DamagedPart = Ship->GetAssembly().CockpitPartIndex;
        if (!Test->TestTrue(TEXT("Fixture includes a cockpit and coin hold"),
            Probe->LostPart != INDEX_NONE && Probe->DamagedPart != INDEX_NONE))
        {
            return true;
        }
        auto& Damage = Ship->GetDamageModel();
        Damage.ApplyDamage(Probe->DamagedPart, 10.f, World->GetTimeSeconds());
        const int64 Quote = Stage->GetDefenderRepairQuote(0);
        const int64 BeforeRepair = Match.GetCoins();
        Test->TestEqual(TEXT("Ten missing health quotes one coin"), Quote, 1LL);

        auto* Obstacle = World->SpawnActor<AActor>();
        auto* Box = NewObject<UBoxComponent>(Obstacle);
        Obstacle->SetRootComponent(Box);
        Box->InitBoxExtent(FVector(20.0));
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->RegisterComponent();
        Box->SetWorldLocation(Ship->GetPartWorldTransform(Probe->DamagedPart).GetLocation());
        Test->TestFalse(TEXT("An occupied dock rejects the refit"), Stage->RepairDefender(0, Status));
        Test->TestEqual(TEXT("Rejected refit keeps the balance"), Match.GetCoins(), BeforeRepair);
        Test->TestEqual(TEXT("Rejected refit leaves the damage"), Stage->GetDefenderRepairQuote(0), Quote);
        Obstacle->Destroy();
        if (!Test->TestTrue(TEXT("Refit succeeds after removing the obstacle"), Stage->RepairDefender(0, Status)))
        {
            Test->AddInfo(Status);
            return true;
        }
        Test->TestEqual(TEXT("Manual refit charges exactly once"), Match.GetCoins(), BeforeRepair - Quote);
        Test->TestTrue(TEXT("Manual refit restores cockpit health"),
            Damage.GetDurability(Probe->DamagedPart) == Damage.GetMaxDurability(Probe->DamagedPart));
        if (!Test->TestTrue(TEXT("Begin the production wave"), Stage->BeginWave(Status)))
        {
            Test->AddInfo(Status);
            return true;
        }
        ++Probe->Step;
        return false;
    }

    auto* Ship = Probe->Defender.Get();
    if (!Test->TestNotNull(TEXT("The original defender still exists"), Ship))
    {
        return true;
    }
    auto& Damage = Ship->GetDamageModel();
    if (Probe->Step == 2)
    {
        if (Match.GetPhase() == EPhase::Battle && Stage->GetLaunchedCount() == 0 &&
            Ship->GetHull()->IsSimulatingPhysics() && Ship->HasPoweredHangarGuidance() &&
            FVector::Dist(Probe->DockLocation, Ship->GetActorLocation()) > 100.0)
        {
            Probe->bObservedPoweredLaunch = true;
        }
        if (Stage->GetAliveAttackerCount() > 0)
        {
            Stage->DestroyAttackers();
        }
        if (Match.GetPhase() != EPhase::Returning)
        {
            return false;
        }
        Probe->SettlementBalance = Match.GetCoins() + Match.GetPendingCoins();
        Probe->ContactsBeforeRecovery = Ship->GetHitEventCount();
        // Real brick contacts may damage the ship during launch. Establish the single-loss fixture
        // after launch; subsequent return contacts still contribute to the actual dock quotation.
        for (int32 Part = 0; Part < Damage.GetPartCount(); ++Part)
        {
            if (Ship->IsPartAlive(Part))
            {
                Damage.RepairPart(Part, Damage.GetMaxDurability(Part));
            }
        }
        Damage.ApplyDamage(Probe->LostPart, Damage.GetMaxDurability(Probe->LostPart), World->GetTimeSeconds());
        if (!Test->TestTrue(TEXT("The lost cargo hold fractures before settlement"),
            Ship->FractureDestroyedParts() && !Ship->IsPartAlive(Probe->LostPart)))
        {
            return true;
        }
        Probe->AutomaticPrice = FMath::CeilToInt64(static_cast<double>(Probe->PurchasePrice) / Probe->OriginalParts);
        Test->TestEqual(TEXT("One destroyed part quotes its share of the purchase price"),
            Ship->GetDockRefitQuote(Stage->BaseRepairCoinsPerHealth, Probe->PurchasePrice), Probe->AutomaticPrice);
        ++Probe->Step;
        return false;
    }
    if (Match.GetPhase() != EPhase::Intermission)
    {
        if (Match.GetPhase() == EPhase::Returning && Ship->GetHull()->IsSimulatingPhysics() &&
            Ship->HasPoweredHangarGuidance() && FVector::Dist(Probe->DockLocation, Ship->GetActorLocation()) > 100.0)
        {
            Test->TestEqual(TEXT("A powered defender outside its bay has not settled"), Stage->GetReturnSettlements(), 0);
            Probe->bObservedPoweredRecovery = true;
        }
        if (Match.GetPhase() == EPhase::Returning && !Ship->GetHull()->IsSimulatingPhysics())
        {
            Probe->DockedPrice = Ship->GetDockRefitQuote(Stage->BaseRepairCoinsPerHealth, Probe->PurchasePrice);
            Test->AddInfo(FString::Printf(TEXT("Refit before return: %lld; at dock: %lld; new hull contacts: %d"),
                Probe->AutomaticPrice, Probe->DockedPrice, Ship->GetHitEventCount() - Probe->ContactsBeforeRecovery));
        }
        return false;
    }
    if (Probe->SettledAt == 0.0)
    {
        Probe->SettledAt = Now;
    }
    if (Now - Probe->SettledAt < 0.25)
    {
        return false;
    }
    Test->TestEqual(TEXT("Return settles only once"), Stage->GetReturnSettlements(), 1);
    Test->TestTrue(TEXT("The defender launched under power with Chaos active"), Probe->bObservedPoweredLaunch);
    Test->TestTrue(TEXT("The returning ship flew under power with Chaos active"), Probe->bObservedPoweredRecovery);
    Test->TestTrue(TEXT("A docked defender is parked at its original berth"),
        !Ship->GetHull()->IsSimulatingPhysics() && Ship->GetActorLocation().Equals(Probe->DockLocation, 1.0));
    Test->TestTrue(TEXT("Automatic refit restores the original hull and hold"),
        Ship->GetRetainedPartCount() == Probe->OriginalParts && Ship->IsPartAlive(Probe->LostPart) &&
        Damage.GetDurability(Probe->LostPart) == Damage.GetMaxDurability(Probe->LostPart));
    Test->TestEqual(TEXT("Repaired ship no longer has a refit quote"), Stage->GetDefenderRepairQuote(0), 0LL);
    Test->TestTrue(TEXT("The berth provides the actual quote before settlement"),
        Probe->DockedPrice >= Probe->AutomaticPrice);
    Test->TestEqual(TEXT("The reward settles before exactly one automatic charge"), Match.GetCoins(),
        Probe->SettlementBalance - Probe->DockedPrice);
    Test->TestTrue(TEXT("Return saves cargo to the isolated Design"), Stage->WasReturnCargoSaved());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegeFleetRefitTest, "BTB.Editor.SiegeFleetRefit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegeFleetRefitTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FRunBTBSiegeFleetRefit(this, MakeShared<FFleetRefitProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
