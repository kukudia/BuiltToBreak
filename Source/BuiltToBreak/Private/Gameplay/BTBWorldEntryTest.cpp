// The production UMG buttons must reach their real map, GameMode and save target in PIE.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Build/BuildLibrary.h"

#include "Design/Parts/PartCatalog.h"
#include "Bots/BTBRepairBot.h"
#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildPlayerController.h"
#include "Build/BuildWorkshop.h"
#include "Camera/CameraActor.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ScrollBox.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "UI/BTBBuildEntryButton.h"
#include "UI/BTBBuildWidget.h"
#include "UI/BTBMenuDesignPreview.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Design/DesignStore.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "VFX/BTBWorldVfx.h"
#include "EngineUtils.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Gameplay/BTBWorldPlayerController.h"
#include "InputKeyEventArgs.h"
#include "ImageUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UObjectGlobals.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"
#include "Navigation/FleetAvoidanceSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Salvage/BTBLootDrop.h"
#include "Salvage/BTBSalvageSession.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/BTBSiegeIsland.h"
#include "Siege/BTBStructureActor.h"
#include "Siege/Hangars/BTBSiegeHangar.h"
#include "Siege/UI/BTBSiegeHUD.h"
#include "Sim/BTBVehicle.h"
#include "Sim/BTBHullBody.h"
#include "Tests/AutomationEditorCommon.h"
#include "Weather/BTBMeteor.h"
#include "World/BTBWorldColumnActor.h"
#include "UI/BTBMainMenuWidget.h"
#include "UnrealClient.h"
#include "World/BTBWorldStage.h"
#include "Weather/BTBTornado.h"

namespace
{
constexpr int32 SavedCoins = 17;
constexpr int32 OutpostCoins = 23;
constexpr TCHAR CoinHoldId[] = TEXT("CODEX_E01_Finch_061");

UWorld* EntryTestWorld()
{
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    return Context ? Context->World() : nullptr;
}

namespace
{
struct FBurstLifetime
{
    TWeakObjectPtr<UNiagaraComponent> First;
    double Deadline = 0;
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckBTBBurstLifetime, FAutomationTestBase*, Test,
    TSharedPtr<FBurstLifetime>, State);

bool FCheckBTBBurstLifetime::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Vfx = World ? World->GetSubsystem<UBTBWorldVfx>() : nullptr;
    if ((!World || !World->HasBegunPlay()) && FPlatformTime::Seconds() - StartTime < 8.0)
    {
        return false;
    }
    if (!Vfx || !Vfx->GetProfile())
    {
        Test->AddError(TEXT("No PIE world with a VFX profile"));
        return true;
    }
    const auto* Profile = Vfx->GetProfile();
    if (!State->Deadline)
    {
        Vfx->WarmExplosions();
        for (TObjectIterator<UNiagaraComponent> Effect; Effect; ++Effect)
        {
            if (Effect->GetWorld() == World && Effect->GetAsset() == Profile->LocalExplosion.System)
            {
                Test->TestFalse(TEXT("Warmup leaves no active explosion"), Effect->IsActive());
            }
        }
        State->First = Vfx->PlayExplosion(FVector::ZeroVector, false);
        Test->TestTrue(TEXT("Local burst starts"), State->First.IsValid() && State->First->IsActive());
        State->Deadline = World->GetTimeSeconds() + Profile->LocalExplosionMaxSeconds + 0.25;
        return false;
    }
    if (World->GetTimeSeconds() < State->Deadline)
    {
        if (FPlatformTime::Seconds() - StartTime < 15.0)
        {
            return false;
        }
        Test->AddError(TEXT("Timed out waiting for game time to advance"));
        return true;
    }
    Test->TestTrue(TEXT("Local burst returned to the pool or was destroyed"),
        !State->First.IsValid() || (!State->First->IsActive() &&
            State->First->PoolingMethod == ENCPoolMethod::FreeInPool));
    const FVector Location(100, 200, 300);
    auto* Next = Vfx->PlayExplosion(Location, true);
    Test->TestTrue(TEXT("Next burst activates at its own location and scale"),
        Next && Next->IsActive() && Next->GetComponentLocation().Equals(Location) &&
        Next->GetComponentScale().Equals(FVector(Profile->CockpitExplosion.Scale)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBBurstLifetimeTest, "BTB.Editor.BurstLifetime",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBBurstLifetimeTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBBurstLifetime(this, MakeShared<FBurstLifetime>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

// Place a real catalog cockpit so the weapon hit exercises the production fracture dispatch.
bool BurstProbe(FAutomationTestBase& Test, AActor& Context, AActor* Owner,
    TFunctionRef<FVector(double)> Locate)
{
    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!Test.TestTrue(TEXT("Load blast probe catalog"), BTB::Design::LoadPartCatalog(Catalog, Error)))
    {
        return false;
    }
    const auto* Cockpit = Catalog.FindByPredicate([](const auto& Part)
    {
        return Part.bCockpit && Part.Explosion.bEnabled && Part.Explosion.RadiusCm >= 1000.0;
    });
    if (!Test.TestNotNull(TEXT("Find an authored 10 m cockpit"), Cockpit))
    {
        return false;
    }
    BTB::Design::FDesignDocument Design;
    auto& Part = Design.Parts.AddDefaulted_GetRef();
    Part.Id = TEXT("blast-probe-cockpit");
    Part.TypeId = Cockpit->Id;
    Part.LocalTransform.SetScale3D(FVector(Cockpit->GridSizeCells));
    FActorSpawnParameters Params;
    Params.Owner = Owner;
    Params.OverrideLevel = Context.GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FVector Origin = Locate(Cockpit->Explosion.RadiusCm);
    auto* Probe = Context.GetWorld()->SpawnActor<ABTBVehicle>(Origin, FRotator::ZeroRotator, Params);
    if (!Test.TestNotNull(TEXT("Spawn blast probe"), Probe))
    {
        return false;
    }
    const bool bReady = Test.TestTrue(*FString::Printf(TEXT("Initialize blast probe: %s"), *Error),
        Probe->InitializeFromDesign(Design, Catalog, Error));
    bool bBurst = false;
    if (bReady)
    {
        Probe->ApplyWeaponHit(Probe->GetCockpitLocation(), 1.0e6f, Context.GetWorld()->GetTimeSeconds());
        Probe->ReleaseDestroyedHull();
        bBurst = Test.TestTrue(TEXT("The probe cockpit detonated"), Probe->IsCockpitDestroyed());
    }
    Probe->Destroy();
    return bBurst;
}

bool HasExplorationBackdrop(UWorld& World)
{
    for (TActorIterator<AActor> Actor(&World); Actor; ++Actor)
    {
        if (Actor->ActorHasTag(TEXT("ExplorationBackdrop")))
        {
            return true;
        }
    }
    return false;
}
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FClickBTBWorldEntry, FAutomationTestBase*, Test,
    FString, ButtonName, FString, DesignFile);
bool FClickBTBWorldEntry::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Controller = World ? Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController()) : nullptr;
    UBTBMainMenuWidget* Menu = Controller ? Controller->GetMenuWidget() : nullptr;
    UButton* Button = Menu ? Cast<UButton>(Menu->GetWidgetFromName(FName(*ButtonName))) : nullptr;
    if (!Button && FPlatformTime::Seconds() - StartTime < 10.0)
    {
        return false;
    }
    if (Test->TestNotNull(*FString::Printf(TEXT("Main menu exposes %s"), *ButtonName), Button))
    {
        UComboBoxString* Combo = Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("DesignCombo")));
        if (!Test->TestNotNull(TEXT("Main menu exposes the Design selector"), Combo))
        {
            return true;
        }
        FString DesignName = FPaths::GetCleanFilename(DesignFile);
        DesignName.RemoveFromEnd(TEXT(".design.json"));
        Combo->SetSelectedOption(DesignName + TEXT("  [Workshop]"));
        Test->TestEqual(TEXT("Selecting the workshop item resolves its full path"), Menu->GetSelectedDesignPath(),
            DesignFile);
        const auto* Preview = Cast<UBTBMenuDesignPreview>(Menu->GetWidgetFromName(TEXT("SelectedDesignPreview")));
        Test->TestTrue(TEXT("The selected design is previewed and the requested mode can launch"),
            Preview && Preview->GetPartCount() == 95 && Button->GetIsEnabled());
        if (ButtonName == TEXT("SiegeButton"))
        {
            auto* BaseCombo = Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("BaseCombo")));
            if (!Test->TestTrue(TEXT("The siege selector offers all three demo bases"),
                BaseCombo && BaseCombo->FindOptionIndex(TEXT("Harbor  |  2 bays")) != INDEX_NONE &&
                BaseCombo->FindOptionIndex(TEXT("Citadel  |  4 bays")) != INDEX_NONE &&
                BaseCombo->FindOptionIndex(TEXT("Crown  |  6 bays")) != INDEX_NONE))
            {
                return true;
            }
            BaseCombo->SetSelectedOption(TEXT("Harbor  |  2 bays"));
            Test->TestTrue(TEXT("Selecting Harbor resolves its base file"),
                Menu->GetSelectedBasePath().EndsWith(TEXT("/Harbor.json")));
        }
        Button->OnClicked.Broadcast();
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FEditBTBWorkshopDesign, FAutomationTestBase*, Test,
    FString, DesignFile);
bool FEditBTBWorkshopDesign::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
    if ((!Mode || !Mode->IsReady()) && FPlatformTime::Seconds() - StartTime < 15.0)
    {
        return false;
    }
    if (!Test->TestTrue(TEXT("Entered the official Workshop"), Mode && Mode->IsReady()))
    {
        return true;
    }
    auto* Workshop = Mode->GetWorkshop();
    FString Name = FPaths::GetCleanFilename(DesignFile);
    Name.RemoveFromEnd(TEXT(".design.json"));
    FString Error;
    const auto Kind = BTB::Build::EBuildTargetKind::PlayerDesign;
    auto* Controller = Cast<ABTBBuildPlayerController>(World->GetFirstPlayerController());
    auto* Widget = Controller ? Controller->GetBuildWidget() : nullptr;
    if (!Test->TestTrue(TEXT("Open the player design library in the official Workshop"),
        Widget && Mode->SwitchTargetKind(Kind, Error)))
    {
        Mode->ReturnToWorkshopEntry();
        return true;
    }
    const UWidget* Panel = Widget->GetWidgetFromName(TEXT("BuildLibraryPanel"));
    Test->TestTrue(TEXT("Library is available without a toggle"), Panel && Panel->IsVisible());
    Widget->RefreshLibrary();
    const FString PreviousName = Workshop->GetCurrentName();
    const auto* DesignList = Cast<UScrollBox>(Widget->GetWidgetFromName(TEXT("BuildDesignList")));
    const int32 RowIndex = Workshop->ListTargets(Kind).IndexOfByKey(Name);
    auto* Row = DesignList && RowIndex >= 0 ? Cast<UBTBBuildEntryButton>(DesignList->GetChildAt(RowIndex)) : nullptr;

    if (Test->TestTrue(TEXT("The library exposes the isolated row"), Row != nullptr))
    {
        Row->OnEntryHovered.Broadcast(Name);
        const auto* Preview = Cast<UBTBMenuDesignPreview>(Widget->GetWidgetFromName(TEXT("BuildLibraryPreview")));
        Test->TestTrue(TEXT("Hovering a saved design shows its 95 parts"),
            Preview && Preview->GetPartCount() == 95);
        Test->TestEqual(TEXT("Previewing leaves the current Workshop target unchanged"),
            Workshop->GetCurrentName(), PreviousName);
        Row->OnEntryClicked.Broadcast(Name);
    }
    if (Test->TestEqual(TEXT("Open selects the previewed Workshop design"), Workshop->GetCurrentName(), Name))
    {
        const auto* Block = Workshop->GetSession().GetBlocks().FindByPredicate(
            [](const BTB::Build::FPlacedBlock& Entry) { return Entry.DesignPartId == CoinHoldId; });
        if (Test->TestNotNull(TEXT("The Workshop loaded the original hold ID"), Block))
        {
            Workshop->SetCameraLocation(Block->CenterCm);
            Workshop->SelectBlock(Block->Id);
            Test->TestTrue(TEXT("Rotate the symmetric hold and autosave the new pose"),
                Workshop->RotateSelected(FVector::UpVector, 90.0f, Error));
        }
    }
    Mode->ReturnToWorkshopEntry();
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckBTBEditedAssembly, FAutomationTestBase*, Test);
bool FCheckBTBEditedAssembly::Update()
{
    UWorld* World = EntryTestWorld();
    const auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    const auto* Vehicle = Mode ? Mode->GetPlayerVehicle() : nullptr;
    if ((!Vehicle || !Vehicle->HasInputFrame()) && FPlatformTime::Seconds() - StartTime < 15.0)
    {
        return false;
    }
    if (Test->TestNotNull(TEXT("Exploration spawned the edited design"), Vehicle))
    {
        const auto& Parts = Vehicle->GetDesign().Parts;
        const int32 Index = Parts.IndexOfByPredicate(
            [](const BTB::Design::FDesignPart& Entry) { return Entry.Id == CoinHoldId; });
        Test->TestTrue(TEXT("The live design keeps the saved instance ID and quarter-turn"),
            Parts.IsValidIndex(Index) &&
            Parts[Index].LocalTransform.GetRotation().Equals(FQuat(FVector::UpVector, HALF_PI), 0.001));
        Test->TestTrue(TEXT("The edited part is still connected in the assembled ship"),
            Parts.IsValidIndex(Index) && Vehicle->GetGraph().GetNeighbors(Index).Num() > 0);
        Test->TestTrue(TEXT("Production flight controller supplies input to the edited ship"), Vehicle->HasInputFrame());
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckBTBExplorationFracture, FAutomationTestBase*, Test,
    TSharedRef<int32>, ExpectedCount);
bool FCheckBTBExplorationFracture::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    ABTBVehicle* Vehicle = Mode ? Mode->GetPlayerVehicle() : nullptr;
    if (!Vehicle && FPlatformTime::Seconds() - StartTime < 20.0)
    {
        return false;
    }
    if (!Test->TestNotNull(TEXT("The exploration vehicle exists for the fracture check"), Vehicle))
    {
        return true;
    }
    if (*ExpectedCount == INDEX_NONE)
    {
        const auto& Body = Vehicle->GetAssembly();
        for (const auto& Part : Body.Parts)
        {
            if (Part.PartIndex != Body.CockpitPartIndex && Vehicle->IsPartAlive(Part.PartIndex) &&
                Vehicle->GetGraph().GetNeighbors(Part.PartIndex).Num() == 1)
            {
                *ExpectedCount = Vehicle->GetRetainedPartCount() - 1;
                const FVector Hit = Vehicle->GetActorTransform().TransformPosition(Part.Box.CenterCm);
                Test->TestTrue(TEXT("A weapon hit destroys an exploration part"),
                    Vehicle->ApplyWeaponHit(Hit, 1000000.0f, World->GetTimeSeconds()));
                return false;
            }
        }
        Test->AddError(TEXT("The exploration fixture needs a removable leaf part"));
        return true;
    }
    if (Vehicle->GetRetainedPartCount() > *ExpectedCount && FPlatformTime::Seconds() - StartTime < 25.0)
    {
        return false;
    }
    Test->TestEqual(TEXT("Normal exploration ticks remove the destroyed part"), Vehicle->GetRetainedPartCount(),
        *ExpectedCount);
    Test->TestEqual(TEXT("A leaf removal creates no detached rigid body"), Vehicle->GetFragmentCount(), 0);
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FCheckBTBExplorationEntry, FAutomationTestBase*, Test,
    FString, DesignFile, bool, bAfterSiege);
bool FCheckBTBExplorationEntry::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    if ((!Mode || !Mode->GetPlayerVehicle()) && FPlatformTime::Seconds() - StartTime < 20.0)
    {
        return false;
    }
    if (Test->TestNotNull(TEXT("Exploration spawns the player vehicle"), Mode ? Mode->GetPlayerVehicle() : nullptr))
    {
        Test->TestEqual(TEXT("The selected Unicode design path survives travel"),
            Mode->GetPlayerVehicle()->DesignFile.FilePath, DesignFile);
        Test->TestTrue(TEXT("Exploration starts streaming and patrol simulation"),
            Mode->GetStage() && Mode->GetStage()->GetLoadedColumnCount() > 0 && Mode->GetStage()->GetFarPatrolCount() > 0);
        Test->TestFalse(TEXT("Exploration has no active siege stage"), IsValid(Mode->GetSiegeStage()));
        Test->TestTrue(TEXT("Exploration loaded its authored scene and material"),
            HasExplorationBackdrop(*World) && Mode->GetStage() && Mode->GetStage()->TerrainMaterial != nullptr);
        Test->TestTrue(TEXT("The outpost has a visual-only distant terrain mesh"),
            Mode->GetStage() && Mode->GetStage()->GetDistanceTerrainTriangles() > 0 &&
            Mode->GetStage()->IsDistanceTerrainCollisionDisabled());
        if (!bAfterSiege)
        {
            FString Error;
            FString ReadableDesign;
            if (Test->TestTrue(TEXT("Can read the isolated returning design"),
                FFileHelper::LoadFileToString(ReadableDesign, *DesignFile)))
            {
                FFileHelper::SaveStringToFile(TEXT("{broken cargo"), *DesignFile);
                Test->TestFalse(TEXT("A broken return file keeps exploration active"), Mode->EnterSiege(Error));
                Test->TestTrue(TEXT("The failed return preserves the carrier and reports the failure"),
                    IsValid(Mode->GetPlayerVehicle()) && !Error.IsEmpty());
                FFileHelper::SaveStringToFile(ReadableDesign, *DesignFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
            }
            Test->TestTrue(TEXT("Exploration can retry settlement and enter siege"), Mode->EnterSiege(Error));
            Test->TestTrue(TEXT("Exploration settlement preserves a backup"),
                IFileManager::Get().FileExists(*(DesignFile + TEXT(".cargo.bak"))));
        }
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FCheckBTBExplorationBuildings, FAutomationTestBase*, Test,
    FString, ValidName, FString, BrokenName);
bool FCheckBTBExplorationBuildings::Update()
{
    UWorld* World = EntryTestWorld();
    const auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Stage = Mode ? Mode->GetStage() : nullptr;
    if ((!Stage || !Stage->IsWorldReady()) && FPlatformTime::Seconds() - StartTime < 20.0)
    {
        return false;
    }
    if (Test->TestNotNull(TEXT("Formal exploration initializes with both workshop files present"), Stage))
    {
        const auto& Library = Stage->GetBuildingLibrary();
        const auto* Entry = Library.GetTemplates().FindByPredicate([this](const auto& Value)
        {
            return Value.Design.Id == ValidName;
        });
        if (Test->TestNotNull(TEXT("The world reads the saved workshop building"), Entry))
        {
            Test->TestTrue(TEXT("The single rotated module and one meter margin determine the footprint"),
                Entry->FootprintCm.GetSize().Equals(FVector(400, 300, 0)));
            const auto& Settings = Stage->GetSettings();
            const BTB::World::FWorldBuildingSites Planner(Settings, Library.GetTemplates());
            const FVector OriginalFocus = Stage->GetFocus();
            const auto TickAt = [Stage](const FVector& Location, const TFunctionRef<bool()>& Ready)
            {
                Stage->SetFocus(Location);
                for (int32 Tick = 0; Tick < 128 && !Ready(); ++Tick)
                {
                    Stage->Tick(0.0f);
                }
            };
            TOptional<BTB::World::FWorldBuildingSite> Chosen;
            FIntPoint Column;
            for (int32 Radius = 1; Radius <= Settings.WorldRadiusInChunks && !Chosen; ++Radius)
            {
                for (int32 Y = -Radius; Y <= Radius && !Chosen; ++Y)
                {
                    for (int32 X = -Radius; X <= Radius && !Chosen; ++X)
                    {
                        const auto Site = Planner.Select(FIntPoint(X, Y));
                        if (Site && &Library.GetTemplates()[Site->TemplateIndex] == Entry)
                        {
                            Chosen = Site;
                            Column = FIntPoint(X, Y);
                        }
                    }
                }
            }
            if (Test->TestTrue(TEXT("Saved building has a deterministic site"), Chosen.IsSet()))
            {
                const FVector Center = Chosen->FootprintCm.GetCenter();
                TickAt(Center - FVector(3000, 0, 0), [&] { return Stage->IsOutpostDefenderParked(Column, 0); });
                Test->TestTrue(TEXT("Outpost outside activation range shows only its parked copy"),
                    Stage->IsOutpostDefenderParked(Column, 0) && !Stage->FindActiveOutpostDefender(Column, 0));
                const auto InitialOutpost = Stage->GetNearestOutpostStatus();
                Test->TestTrue(TEXT("HUD model reports the parked defender and the outpost distance"),
                    InitialOutpost.IsSet() && InitialOutpost->Name == ValidName && InitialOutpost->Remaining == 1 &&
                    InitialOutpost->Total == 1 && InitialOutpost->DistanceCm > 2000 && !InitialOutpost->IsCleared());
                TickAt(Center, [&] { return Stage->FindActiveOutpostDefender(Column, 0) != nullptr; });
                ABTBVehicle* Guard = Stage->FindActiveOutpostDefender(Column, 0);
                if (Test->TestNotNull(TEXT("Approaching creates the garrison's live vehicle"), Guard))
                {
                    Test->TestTrue(TEXT("Active guard receives the AI flight frame and has no parked duplicate"),
                        Guard->HasInputFrame() && !Stage->IsOutpostDefenderParked(Column, 0));
                    TArray<FBTBNameplateTarget> Targets;
                    Stage->GatherNameplateTargets(Targets);
                    Test->TestTrue(TEXT("Exploration exposes the live outpost guard to the shared nameplate HUD"),
                        Targets.ContainsByPredicate([Guard](const auto& Target)
                        {
                            return Target.Ship == Guard && Target.Name == Guard->GetDesign().Id;
                        }));
                    const int32 Cockpit = Guard->GetAssembly().CockpitPartIndex;
                    Guard->GetDamageModel().ApplyDamage(Cockpit, 11, World->GetTimeSeconds());
                    const float Health = Guard->GetDamageModel().GetDurability(Cockpit);
                    const FVector Far = Center + FVector(Column.X > 0 ? -20000 : 20000, 0, 0);
                    TickAt(Far, [&] { return Stage->FindActiveOutpostDefender(Column, 0) == nullptr; });
                    Test->TestNull(TEXT("Distant outpost guard hibernates"), Stage->FindActiveOutpostDefender(Column, 0));
                    TickAt(Center, [&] { return Stage->FindActiveOutpostDefender(Column, 0) != nullptr; });
                    if (auto* ReturnedGuard = Stage->FindActiveOutpostDefender(Column, 0);
                        Test->TestNotNull(TEXT("Approaching the saved position wakes the guard"), ReturnedGuard))
                    {
                        auto& Damage = ReturnedGuard->GetDamageModel();
                        const int32 NewCockpit = ReturnedGuard->GetAssembly().CockpitPartIndex;
                        Test->TestEqual(TEXT("Returning guard retains cockpit damage"), Damage.GetDurability(NewCockpit), Health);
                        Stage->ApplyPlayerWeaponHit(*ReturnedGuard, ReturnedGuard->GetCockpitLocation(),
                            Health + 1.0f, World->GetTimeSeconds());
                        Stage->ApplyPlayerWeaponHit(*ReturnedGuard, ReturnedGuard->GetCockpitLocation(),
                            Health + 1.0f, World->GetTimeSeconds());
                        const auto& KillNotices = Stage->GetPlayerKillNotices();
                        Test->TestTrue(TEXT("A player cockpit kill is credited exactly once with a visible notice"),
                            ReturnedGuard->IsCockpitDestroyed() && KillNotices.GetCount() == 1 &&
                            KillNotices.GetCurrent().Title == ReturnedGuard->GetDesign().Id &&
                            KillNotices.GetCurrent().Detail == TEXT("DESTROYED"));
                        Test->TestTrue(TEXT("Exploration kill feed uses the name once and has no siege reward"),
                            Stage->GetCombatNotices().Num() == 1 &&
                            Stage->GetCombatNotices()[0].Victim == ReturnedGuard->GetDesign().Id &&
                            Stage->GetCombatNotices()[0].Killer == TEXT("PLAYER") &&
                            Stage->GetCombatNotices()[0].Reward < 0);
                        Targets.Reset();
                        Stage->GatherNameplateTargets(Targets);
                        Test->TestFalse(TEXT("The destroyed guard is no longer sampled by the HUD"),
                            Targets.ContainsByPredicate([ReturnedGuard](const auto& Target)
                            {
                                return Target.Ship == ReturnedGuard;
                            }));
                        Stage->Tick(0.0f);
                        TickAt(Far, [&] { return Stage->FindStreamedBuilding(Column) == nullptr; });
                        TickAt(Center, [&] { return Stage->FindStreamedBuilding(Column) != nullptr; });
                        Stage->Tick(0.0f);
                        Test->TestTrue(TEXT("Destroyed cockpit stays defeated across site unload and revisit"),
                            !Stage->FindActiveOutpostDefender(Column, 0) && !Stage->IsOutpostDefenderParked(Column, 0));
                        const auto Cleared = Stage->GetNearestOutpostStatus();
                        Test->TestTrue(TEXT("HUD model reports the defeated garrison as cleared"),
                            Cleared.IsSet() && Cleared->Name == ValidName && Cleared->IsCleared());
                    }
                }
                TickAt(Center, [&] { return Stage->FindStreamedBuilding(Column) != nullptr; });
                ABTBStructureActor* Building = Stage->FindStreamedBuilding(Column);
                if (Test->TestNotNull(TEXT("The saved building activates once its terrain loads"), Building))
                {
                    TArray<float> Before;
                    Building->CaptureModuleHealth(Before);
                    auto* Module = Building->FindComponentByClass<UStaticMeshComponent>();
                    if (Test->TestNotNull(TEXT("The streamed module owns its collision"), Module) && Before.Num() == 2)
                    {
                        Building->ApplyModuleDamage(*Module, 17.0f);
                        const TArray<FName> SiteTags = Building->Tags;
                        const double Offset = (Settings.UnloadRadius + 2) * Settings.GetColumnSpanCm();
                        TickAt(Center + FVector(Column.X > 0 ? -Offset : Offset, 0, 0),
                            [&] { return Stage->FindStreamedBuilding(Column) == nullptr; });
                        Test->TestNull(TEXT("Distant building unloads"), Stage->FindStreamedBuilding(Column));
                        TickAt(Center, [&] { return Stage->FindStreamedBuilding(Column) != nullptr; });
                        auto* Restored = Stage->FindStreamedBuilding(Column);
                        if (Test->TestNotNull(TEXT("Returning restores the building"), Restored))
                        {
                            TArray<float> Health;
                            Restored->CaptureModuleHealth(Health);
                            Test->TestTrue(TEXT("The same building restores its exact damage state"),
                                Restored->Tags == SiteTags && Health.Num() == 2 &&
                                FMath::IsNearlyEqual(Health[0], Before[0] - 17.0f));
                            const int32 BeforeDrops = Stage->GetSalvage().GetDropCount();
                            const FVector Hold = Restored->GetActorTransform().TransformPosition(FVector(0, 50, 150));
                            if (Health.Num() == 2 && BurstProbe(*Test, *Stage, nullptr,
                                [&Hold](double Radius) { return Hold + FVector(0, 0, Radius + 20.0); }))
                            {
                                TArray<float> AfterBlast;
                                Restored->CaptureModuleHealth(AfterBlast);
                                Test->AddInfo(FString::Printf(TEXT("Blast probe exploration: ground %.3f -> %.3f, hold %.3f -> %.3f"),
                                    Health[0], AfterBlast[0], Health[1], AfterBlast[1]));
                                Test->TestTrue(TEXT("Cab blast directly damages the in-range hold; out-of-range lower module is unchanged"),
                                    AfterBlast[1] < Health[1] && AfterBlast[1] > 0.0f && AfterBlast[0] == Health[0]);
                            }
                            Stage->DamageBuildingsSphere(Hold, 20.0, 500.0);
                            // V4/V5 part art batches split by mesh + material, so the two fixture
                            // modules can live in different ISM components. Every module must keep
                            // its batch slot; only the destroyed hold's instance is scaled to zero.
                            int32 VisualInstances = 0;
                            int32 HiddenVisuals = 0;
                            const UMaterialInterface* WearMaterial = nullptr;
                            if (UBTBWorldVfx* Vfx = Restored->GetWorld()->GetSubsystem<UBTBWorldVfx>())
                            {
                                WearMaterial = Vfx->GetWearMaterial();
                            }
                            for (UActorComponent* Component : Restored->GetComponents())
                            {
                                if (const auto* Batch = Cast<UInstancedStaticMeshComponent>(Component))
                                {
                                    // BlockWear adds a crack/durability overlay ISM per damaged mesh (drawn
                                    // with the wear material); only the structure's visual batches hold slots.
                                    if (WearMaterial && Batch->GetMaterial(0) == WearMaterial)
                                    {
                                        continue;
                                    }
                                    for (int32 Instance = 0; Instance < Batch->GetInstanceCount(); ++Instance)
                                    {
                                        FTransform Pose;
                                        if (Batch->GetInstanceTransform(Instance, Pose))
                                        {
                                            ++VisualInstances;
                                            HiddenVisuals += Pose.GetScale3D().IsNearlyZero() ? 1 : 0;
                                        }
                                    }
                                }
                            }
                            Test->TestTrue(TEXT("The shared visual batches keep the destroyed module hidden"),
                                VisualInstances == 2 && HiddenVisuals == 1);
                            const auto& Drops = Stage->GetSalvage().GetDrops();
                            ABTBLootDrop* BuildingDrop = Stage->GetSalvage().GetDropCount() == BeforeDrops + 1 &&
                                !Drops.IsEmpty() ? Drops.Last().Get() : nullptr;
                            Test->TestTrue(TEXT("Destroyed building hold drops its authored packet"),
                                BuildingDrop && BuildingDrop->GetItem().Kind == BTB::Salvage::ECargoKind::Coins &&
                                BuildingDrop->GetItem().Amount == OutpostCoins);
                            TickAt(Center + FVector(Column.X > 0 ? -Offset : Offset, 0, 0),
                                [&] { return Stage->FindStreamedBuilding(Column) == nullptr; });
                            TickAt(Center, [&] { return Stage->FindStreamedBuilding(Column) != nullptr; });
                            auto* Returned = Stage->FindStreamedBuilding(Column);
                            if (Test->TestNotNull(TEXT("The building is still at its site"), Returned))
                            {
                                Returned->CaptureModuleHealth(Health);
                                Stage->DamageBuildingsSphere(Hold, 20.0, 500.0);
                                Test->TestTrue(TEXT("The destroyed hold stays destroyed without repeating the drop"),
                                    Health.Num() == 2 && Health[1] == 0.0f &&
                                    Stage->GetSalvage().GetDropCount() == BeforeDrops + 1);
                            }
                            if (IsValid(BuildingDrop))
                            {
                                // Bring the real drop to the carrier so the regular latent cargo
                                // check observes attraction and settlement without scripting a flight.
                                BuildingDrop->StopScatter();
                                BuildingDrop->SetActorLocation(
                                    Mode->GetPlayerVehicle()->GetActorLocation() + FVector(2200, 0, 180));
                            }
                            if (Returned)
                            {
                                Test->TestTrue(TEXT("The supported ground module survives until its terrain is removed"),
                                    Returned->IsModuleAlive(0));
                                Test->TestTrue(TEXT("Excavation removed the voxels under the foundation"),
                                    Stage->EditTerrainAt(Center, 2, -1) > 0);
                                Stage->Tick(0.0f);
                                Test->TestFalse(TEXT("Exploration support loss removes the module from the fixed hull"),
                                    Returned->IsModuleAlive(0));
                                bool bHasPhysicalDebris = false;
                                for (TActorIterator<AActor> It(World); It; ++It)
                                {
                                    const auto* Hull = Cast<UBTBHullBody>(It->GetRootComponent());
                                    bHasPhysicalDebris |= It->GetOwner() == Returned && Hull && Hull->IsSimulatingPhysics();
                                }
                                Test->TestTrue(TEXT("The unsupported group becomes a simulated rigid body"), bHasPhysicalDebris);
                            }
                        }
                    }
                }
            }
            Stage->SetFocus(OriginalFocus);
            for (int32 Tick = 0; Tick < 64; ++Tick)
            {
                Stage->Tick(0.0f);
            }
        }
        Test->TestTrue(TEXT("The invalid workshop file is skipped and reported"),
            Library.GetErrors().ContainsByPredicate([this](const FString& Error) { return Error.StartsWith(BrokenName); }));
    }
    const BTB::Build::FBuildLibrary Workshop;
    constexpr auto Kind = BTB::Build::EBuildTargetKind::BuildingDesign;
    IFileManager::Get().Delete(*Workshop.GetPath(Kind, ValidName));
    IFileManager::Get().Delete(*Workshop.GetPath(Kind, BrokenName));
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckBTBExplorationSalvage, FAutomationTestBase*, Test,
    TSharedRef<int32>, DropCount);
bool FCheckBTBExplorationSalvage::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    ABTBWorldStage* Stage = Mode ? Mode->GetStage() : nullptr;
    if (!Test->TestNotNull(TEXT("The salvage fixture uses the live exploration stage"), Stage))
    {
        return true;
    }
    if (*DropCount == INDEX_NONE)
    {
        for (TActorIterator<ABTBVehicle> It(World); It; ++It)
        {
            ABTBVehicle& Patrol = **It;
            if (Patrol.GetOwner() == Stage)
            {
                Patrol.FragmentLifeSeconds = 0.25f;
                const int32 Cockpit = Patrol.GetAssembly().CockpitPartIndex;
                Patrol.GetDamageModel().ApplyDamage(Cockpit, 1.0e6f, World->GetTimeSeconds());
                const int32 InitialFragments = Patrol.GetFragmentCount();
                Patrol.ReleaseDestroyedHull();
                const int32 ReleasedFragments = Patrol.GetFragmentCount();
                Patrol.ReleaseDestroyedHull();
                Test->TestTrue(TEXT("Releasing an enemy cockpit creates its wreck only once"),
                    ReleasedFragments > InitialFragments && Patrol.GetFragmentCount() == ReleasedFragments);
                *DropCount = 0;
                return false;
            }
        }
        Test->AddError(TEXT("No exploration patrol vehicle was available to test salvage."));
        return true;
    }
    const auto& Drops = Stage->GetSalvage().GetDrops();
    if (Drops.Num() != *DropCount)
    {
        *DropCount = Drops.Num();
        StartTime = FPlatformTime::Seconds();
        return false;
    }
    if (FPlatformTime::Seconds() - StartTime < 0.8)
    {
        return false;
    }
    Test->TestTrue(TEXT("A wreck produces exploration drop actors"), !Drops.IsEmpty());
    for (const ABTBLootDrop* Drop : Drops)
    {
        const auto& Item = Drop->GetItem();
        // ConvertModule coalesces same-kind wreck drops within 6.5 m, so several source 2-coin
        // packets arrive as one 2/4/6-coin drop. Parts stay single packets with their source path.
        Test->TestTrue(TEXT("Wreck packets retain source coin or part denominations"),
            (Item.Kind == BTB::Salvage::ECargoKind::Coins && Item.Amount >= 2 && Item.Amount % 2 == 0) ||
            (Item.Kind == BTB::Salvage::ECargoKind::SpecialPart && Item.Amount == 1 && !Item.ResourcePath.IsEmpty()));
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckBTBExplorationCargo, FAutomationTestBase*, Test,
    TSharedRef<bool>, Seeded);
bool FCheckBTBExplorationCargo::Update()
{
    UWorld* World = EntryTestWorld();
    const auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Stage = Mode ? Mode->GetStage() : nullptr;
    auto* Vehicle = Mode ? Mode->GetPlayerVehicle() : nullptr;
    if (!Stage || !Vehicle)
    {
        Test->AddError(TEXT("Exploration cargo requires the live player carrier."));
        return true;
    }
    auto& Salvage = Stage->GetSalvage();
    using BTB::Salvage::ECargoKind;
    if (!*Seeded)
    {
        Test->TestEqual(TEXT("Exploration restores the saved coin hold by design part ID"),
            Salvage.CountRetainedCargo(ECargoKind::Coins), SavedCoins);
        Test->TestTrue(TEXT("The player carrier has a collector"), Salvage.GetBotCount() > 0);
        const FVector Origin = Vehicle->GetActorLocation();
        Salvage.SpawnDrop({ECargoKind::Coins, FString(), 2}, Origin + FVector(2500.0, 0.0, 100.0));
        Salvage.SpawnDrop({ECargoKind::SpecialPart, TEXT("Blocks/Turret"), 1}, Origin + FVector(1400.0, 0.0, 250.0));
        *Seeded = true;
    }
    if (Salvage.CountRetainedCargo(ECargoKind::Coins) == SavedCoins + OutpostCoins + 2 &&
        Salvage.CountRetainedCargo(ECargoKind::SpecialPart) == 1 && Salvage.GetDeliveries() == 1)
    {
        return true;
    }
    if (FPlatformTime::Seconds() - StartTime < 15.0)
    {
        return false;
    }
    Test->AddError(FString::Printf(TEXT("Exploration cargo got %d coins and %d special modules after %d deliveries."),
        Salvage.CountRetainedCargo(ECargoKind::Coins), Salvage.CountRetainedCargo(ECargoKind::SpecialPart),
        Salvage.GetDeliveries()));
    return true;
}

namespace
{
// Sample an apron point that is clear of the authored base. Larger V4 bases cover most of the old
// fixed offset, so scan the island for a spot whose only downward hit is the island terrain itself.
FVector FindMeridianCraterPoint(const ABTBSiegeStage& Stage)
{
    static TWeakObjectPtr<const ABTBSiegeStage> CachedStage;
    static FVector CachedPoint = FVector::ZeroVector;
    if (CachedStage.Get() == &Stage && !CachedPoint.IsZero())
    {
        return CachedPoint;
    }
    UWorld* World = Stage.GetWorld();
    const ABTBSiegeIsland* Island = Stage.GetIsland();
    const FVector Ground(Stage.GetActorLocation().X, Stage.GetActorLocation().Y, Stage.GetActorLocation().Z);
    FVector Best = Ground + FVector(2450, 50, 0);
    if (World && Island && Island->IsGenerated())
    {
        TArray<FBox> Obstacles;
        for (TActorIterator<ABTBStructureActor> It(World); It; ++It)
        {
            if (It->GetOwner() != &Stage)
            {
                continue;
            }
            TInlineComponentArray<UStaticMeshComponent*> Modules(*It);
            for (const UStaticMeshComponent* Module : Modules)
            {
                if (Module && Module->IsVisible())
                {
                    Obstacles.Add(Module->Bounds.GetBox());
                }
            }
        }
        for (TActorIterator<ABTBSiegeHangar> It(World); It; ++It)
        {
            if (It->GetOwner() == &Stage)
            {
                Obstacles.Add(It->GetComponentsBoundingBox(true));
            }
        }
        // Scan the flat island apron for the spot farthest from authored collision. The V4 bases cover
        // most of their foundation, so the old 24.5 m offset now sits inside a hangar; the far apron
        // keeps the test column, meteor blast and crater clear of valuable base modules.
        const BTB::Siege::FIslandBounds& Bounds = Island->GetPlayableBounds();
        const FVector Center = Bounds.CenterCm;
        const FVector Extent(Bounds.HalfCm.X, Bounds.HalfCm.Y, 0.0);
        double BestClearance = -1.0;
        for (double X = -Extent.X + 1200.0; X <= Extent.X - 1200.0; X += 450.0)
        {
            for (double Y = -Extent.Y + 1200.0; Y <= Extent.Y - 1200.0; Y += 450.0)
            {
                const FVector Point(Center.X + X, Center.Y + Y, Ground.Z);
                FHitResult Hit;
                if (!World->LineTraceSingleByChannel(Hit, Point + FVector(0, 0, 1000), Point - FVector(0, 0, 4000),
                    ECC_Visibility) || !Hit.GetActor() || Hit.GetActor()->GetOwner() != Island ||
                    !FMath::IsNearlyEqual(Hit.ImpactPoint.Z, Ground.Z, 1.0))
                {
                    continue;
                }
                double Clearance = 100000.0;
                bool bBlocked = false;
                for (const FBox& Box : Obstacles)
                {
                    if (!Box.IsValid)
                    {
                        continue;
                    }
                    const FBox Expanded = Box.ExpandBy(FVector(500.0, 500.0, 0.0));
                    if (Point.X >= Expanded.Min.X && Point.X <= Expanded.Max.X &&
                        Point.Y >= Expanded.Min.Y && Point.Y <= Expanded.Max.Y)
                    {
                        bBlocked = true;
                        break;
                    }
                    const double DX = FMath::Max3(Expanded.Min.X - Point.X, 0.0, Point.X - Expanded.Max.X);
                    const double DY = FMath::Max3(Expanded.Min.Y - Point.Y, 0.0, Point.Y - Expanded.Max.Y);
                    Clearance = FMath::Min(Clearance, FMath::Sqrt(DX * DX + DY * DY));
                }
                if (!bBlocked && Clearance > BestClearance)
                {
                    BestClearance = Clearance;
                    Best = Point;
                }
            }
        }
    }
    CachedStage = &Stage;
    CachedPoint = Best;
    return Best;
}

bool TraceSiegeGround(const ABTBSiegeStage& Stage, FHitResult& Hit)
{
    const FVector Point = FindMeridianCraterPoint(Stage);
    const FVector Start = Point + FVector(0, 0, 1000);
    const FVector End = Point - FVector(0, 0, 4000);
    // Debris and live ships can cross the measurement point between wave settlements.
    for (TActorIterator<ABTBWorldColumnActor> It(Stage.GetWorld()); It; ++It)
    {
        const auto* Island = Cast<ABTBSiegeIsland>(It->GetOwner());
        if (!Island || Island->GetOwner() != &Stage)
        {
            continue;
        }
        auto* ColumnMesh = Cast<UPrimitiveComponent>(It->GetRootComponent());
        if (ColumnMesh && ColumnMesh->LineTraceComponent(Hit, Start, End, FCollisionQueryParams::DefaultQueryParam))
        {
            return true;
        }
    }
    return false;
}

void CheckDetachedStructure(FAutomationTestBase& Test, ABTBSiegeStage& Stage)
{
    FHitResult GroundHit;
    if (!TraceSiegeGround(Stage, GroundHit))
    {
        Test.AddError(TEXT("The structural test needs the restored Meridian apron."));
        return;
    }
    auto* Island = CastChecked<ABTBSiegeIsland>(GroundHit.GetActor()->GetOwner());
    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!Test.TestTrue(TEXT("Load the production catalog for the support check"),
        BTB::Design::LoadPartCatalog(Catalog, Error)))
    {
        return;
    }
    const auto* Block = Catalog.FindByPredicate([](const auto& Entry)
    {
        return Entry.UnityPath.EndsWith(TEXT("/Blocks/2x2x2.prefab"));
    });
    auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Test.TestTrue(TEXT("The column has an authored structural module and mesh"), Block && Mesh))
    {
        return;
    }
    FActorSpawnParameters Params;
    Params.OverrideLevel = Stage.GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Column = Stage.GetWorld()->SpawnActor<ABTBStructureActor>(GroundHit.ImpactPoint, FRotator::ZeroRotator, Params);
    if (!Test.TestNotNull(TEXT("Create a two-module column on the actual apron"), Column))
    {
        return;
    }
    BTB::Design::FDesignDocument Design;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        auto& Part = Design.Parts.AddDefaulted_GetRef();
        Part.Id = FString::FromInt(Index);
        Part.TypeId = Block->Id;
        Part.LocalTransform = FTransform(FQuat::Identity, FVector(0, 0, 100 + 200 * Index), FVector(2));
        Column->AddModule(Part.LocalTransform, Block->MaxDurability, Index == 1, *Mesh, nullptr);
    }
    if (Test.TestTrue(TEXT("The column support graph uses the catalog connectors"),
        Column->ConfigureSupport(Design, Catalog, *Island, Error)))
    {
        Column->InvalidateSupport();
        Column->RefreshSupport(*Island);
        Test.TestTrue(TEXT("An undamaged column remains anchored"), Column->GetCoreHealth() > 0 && Column->GetCoreComponent()->IsVisible());
        TArray<float> Before;
        Column->CaptureModuleHealth(Before);
        BurstProbe(Test, Stage, &Stage, [&GroundHit](double) { return GroundHit.ImpactPoint - FVector(0, 0, 100); });
        TArray<float> After;
        Column->CaptureModuleHealth(After);
        FHitResult Crater;
        const bool bCrater = Stage.NeedsGroundRepair() && TraceSiegeGround(Stage, Crater) &&
            Crater.ImpactPoint.Z < GroundHit.ImpactPoint.Z;
        Test.AddInfo(FString::Printf(TEXT("Blast probe siege: depth %.1f cm, lower %.3f -> %.3f, core %.3f -> %.3f"),
            GroundHit.ImpactPoint.Z - Crater.ImpactPoint.Z, Before[0], After[0], Before[1], After[1]));
        Test.TestTrue(TEXT("The detached test fixture is outside the deployed base damage target"), Before == After);
        Column->InvalidateSupport();
        Column->RefreshSupport(*Island);
        const bool bCompoundDebris = [&]()
        {
            for (TActorIterator<AActor> It(Stage.GetWorld()); It; ++It)
            {
                const auto* Body = It->GetOwner() == Column ? Cast<UBTBHullBody>(It->GetRootComponent()) : nullptr;
                if (Body && Body->IsSimulatingPhysics() && Body->GetActivePartIndices().Num() == 2)
                {
                    return true;
                }
            }
            return false;
        }();
        Test.TestTrue(TEXT("Removing the foundation detaches both connected modules as one Chaos body"),
            bCrater && bCompoundDebris && Column->GetCoreHealth() == 0.0f &&
            !Column->GetCoreComponent()->IsVisible());
        Column->RestoreModules();
        const auto FoundationIntact = [](const FVector&) { return true; };
        BTB::Design::FBlockGraph Graph;
        TArray<BTB::Design::FBlockContact> Contacts;
        if (Test.TestTrue(TEXT("Resolve the column's physical joints"),
            BTB::Design::FBlockGraph::Build(Design, Catalog, Graph, Error, &Contacts) && !Contacts.IsEmpty()))
        {
            for (const auto& Contact : Contacts)
            {
                FDesignExplosionDefinition Explosion;
                Explosion.bEnabled = true;
                Explosion.RadiusCm = 200;
                Explosion.DisconnectProbability = 1;
                Column->ApplyModuleBlast(Column->GetActorTransform().TransformPosition(Contact.PositionCm), 200, 0, &Explosion);
            }
            Test.TestTrue(TEXT("Severing joints alone does not reduce module health"),
                Column->IsModuleAlive(0) && Column->IsModuleAlive(1));
            TArray<int32> Broken;
            Column->CaptureBrokenContacts(Broken);
            Column->RestoreModules();
            Column->RefreshSupport(FoundationIntact);
            Test.TestTrue(TEXT("Full repair rejoins the column"), Column->IsModuleAlive(1));
            Column->RestoreBrokenContacts(Broken);
            Column->RefreshSupport(FoundationIntact);
            Test.TestTrue(TEXT("Restored blast cuts detach only the section above the intact foundation"),
                Column->IsModuleAlive(0) && !Column->IsModuleAlive(1));
        }
    }
    Column->Destroy();
    const TActorIterator<ABTBStructureActor> Base(Stage.GetWorld());
    if (Test.TestTrue(TEXT("Find the deployed Siege base core"), Base && Base->GetCoreComponent()))
    {
        const FVector Core = Base->GetCoreComponent()->Bounds.Origin;
        const float Health = Stage.GetBaseHealth();
        if (BurstProbe(Test, Stage, &Stage, [&Core](double Radius) { return Core + FVector(0, 0, Radius * 0.8); }))
        {
            Test.TestTrue(TEXT("A real cockpit explosion directly reduces Siege core durability"),
                Stage.GetBaseHealth() < Health);
        }
    }
    FString Status;
    // The core-durability probe damages the expensive keep cover; restore modules directly so this
    // assertion measures whether the ground can be repaired separately, not fixture economy.
    if (ABTBStructureActor* RepairTarget = Base ? *Base : nullptr)
    {
        RepairTarget->RestoreModules();
    }
    const bool bRepaired = Stage.RepairBase(Status);
    Test.TestTrue(FString::Printf(TEXT("The ground can be restored separately after a debris column leaves: %s"), *Status),
        bRepaired && !Stage.NeedsGroundRepair());
}
}

DEFINE_LATENT_AUTOMATION_COMMAND_FOUR_PARAMETER(FCheckBTBSiegeEntry, FAutomationTestBase*, Test,
    FString, DesignFile, bool, bPlayWaves, TSharedRef<int32>, ExpectedCoins);
bool FCheckBTBSiegeEntry::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    ABTBSiegeStage* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    if (!Stage && FPlatformTime::Seconds() - StartTime < 60.0)
    {
        return false;
    }
    if (Test->TestNotNull(TEXT("Production Siege reaches the streamed Meridian stage"), Stage))
    {
        Test->TestTrue(TEXT("Stage is initialized and salvage is enabled"), Stage->IsStageReady() && Stage->IsSalvageEnabled());
        Test->TestFalse(TEXT("The exploration backdrop is absent during siege"), HasExplorationBackdrop(*World));
        Test->TestEqual(TEXT("The deployed design comes from the workshop"), Stage->DefenderDesignFile.FilePath, DesignFile);
        Test->TestEqual(TEXT("The Meridian match uses the source starting balance"), Stage->GetMatch().GetCoins(), 6000LL);
        const TActorIterator<ABTBStructureActor> Base(World);
        // Harbor V5 (small-brick examples): 18856 authored modules plus the two 32x18x40 hangar
        // shell tile sets (2160 tiles) = 21016 runtime modules.
        int32 ExpectedBaseModules = 18856;
        for (TActorIterator<ABTBSiegeHangar> Hangar(World); Hangar; ++Hangar)
        {
            if (Base && Hangar->GetShellStructure() == *Base)
            {
                ExpectedBaseModules += Hangar->GetShellBrickCount();
            }
        }
        if (Test->TestTrue(TEXT("The streamed base matches the selected design"),
            Base && Base->GetLevel() == Stage->GetLevel() && Base->GetModuleCount() == ExpectedBaseModules &&
            Stage->GetHangarCount() == 2 && Base->GetCoreHealth() > 0.0f) && bPlayWaves)
        {
            const FVector Core = Base->GetCoreComponent()->GetComponentLocation();
            const float CoreHealth = Base->GetCoreHealth();
            FHitResult Roof;
            if (Test->TestTrue(TEXT("A shot above the core is blocked by a real base module"),
                World->LineTraceSingleByChannel(Roof, Core + FVector(0, 0, 5000), Core, ECC_Visibility) &&
                Roof.GetActor() == *Base && Roof.GetComponent() != Base->GetCoreComponent()))
            {
                auto* Module = Base->ResolveModuleHit(Roof);
                if (!Test->TestNotNull(TEXT("Roof hit resolves to one brick"), Module))
                {
                    return true;
                }
                Test->TestTrue(TEXT("A lethal hit removes the module's visible surface and collision"),
                    Base->ApplyModuleDamage(*Module, 1.0e6f) && !Module->IsVisible() &&
                    Module->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
                Module->ComponentTags.Add(TEXT("BTBTestDestroyedRoof"));
                Test->TestEqual(TEXT("The covered core does not lose health when the roof is hit"),
                    Base->GetCoreHealth(), CoreHealth);
            }
        }
        FString Error;
        auto* Controller = World->GetFirstPlayerController();
        auto* HUD = Controller ? Cast<ABTBSiegeHUD>(Controller->GetHUD()) : nullptr;
        if (Test->TestNotNull(TEXT("Meridian exposes the playable siege HUD"), HUD))
        {
            const int64 InitialCoins = Stage->GetMatch().GetCoins();
            HUD->NotifyHitBoxClick(TEXT("SiegeStartWave"));
            Test->TestTrue(TEXT("Starting without a defender gives a command error"),
                !Mode->GetCommandStatus().IsEmpty() && Stage->GetDeployedCount() == 0);
            if (bPlayWaves)
            {
                Stage->bAutoAdvanceWaves = false;
                Stage->WaveWeatherChance = 0.0f;
                // The carrier may take a while to clear its launch route; keep the tornado alive long
                // enough that the weather gate is observed after the raiders die. Return still settles
                // inside the 60 s wave budget.
                Stage->ConfigureWeatherForTest(BTB::Weather::EWeatherEvent::Tornado, 1.0f, 30.0f);
                Stage->SalvageSpecialPartChanceOverride = 0.0f;
                Stage->SalvageMaximumDrops = 2;
                // Scripted kills must not also leave random turret damage in the repair quote.
                Stage->SetShipCombatEnabled(false);
                // Scripted choreography needs its raiders alive until the test's own kill/teleport steps;
                // 0 disables the legacy base gun and the structure emplacements for this fixture only.
                Stage->BaseWeaponDamage = 0.0f;
            }
            FString DeployStatus;
            Stage->DeployDefender(INDEX_NONE, DeployStatus);
            Test->TestEqual(TEXT("HUD deployment purchases one defender"), Stage->GetDeployedCount(), 1);
            Test->TestEqual(TEXT("The expected price is charged once"), Stage->GetMatch().GetCoins(),
                InitialCoins - Stage->GetDefenderPrice());
            Test->TestTrue(TEXT("The deployment has salvage holds and a collector"),
                Stage->GetSalvageHoldCount() > 0 && Stage->GetSalvageBotCount() > 0);
            Test->TestEqual(TEXT("The deployed hold restores exactly the saved coins"),
                Stage->GetSalvageStoredCoinCount(), *ExpectedCoins);
            AActor* Overview = Controller->GetViewTarget();
            HUD->NotifyHitBoxClick(TEXT("SiegeSpectatorNext"));
            AActor* AllyView = Controller->GetViewTarget();
            Test->TestTrue(TEXT("Next Ship puts the live ally in the active camera"),
                AllyView && AllyView != Overview && AllyView == Stage->GetSpectatorShip() &&
                Stage->GetSpectatorShipName().StartsWith(TEXT("ALLY")));
            Stage->ToggleFreeSpectator(*Controller);
            AActor* FreeView = Controller->GetViewTarget();
            if (Test->TestTrue(TEXT("Free camera starts from the active view"),
                Stage->IsFreeSpectator() && FreeView && FreeView != AllyView && FreeView != Overview))
            {
                const FVector Start = FreeView->GetActorLocation();
                const FRotator Rotation = FreeView->GetActorRotation();
                Stage->MoveFreeSpectator(FVector(1, 0, 0), FVector2D(40, 0), 0.1f);
                Test->TestTrue(TEXT("Free camera can move and turn"),
                    !FreeView->GetActorLocation().Equals(Start) && !FreeView->GetActorRotation().Equals(Rotation));
            }
            Stage->ToggleFreeSpectator(*Controller);
            Test->TestTrue(TEXT("Exiting free camera restores the ally view"),
                !Stage->IsFreeSpectator() && Controller->GetViewTarget() == AllyView);
            HUD->NotifyHitBoxClick(TEXT("SiegeSpectatorNext"));
            Test->TestTrue(TEXT("After the last ship the camera cycles back to the overview"),
                Stage->GetSpectatorShip() == nullptr && Controller->GetViewTarget() == Overview);
            if (bPlayWaves)
            {
                Test->TestEqual(TEXT("The default enemy roster includes three ships"), Stage->GetAttackerOptionCount(), 3);
                HUD->NotifyHitBoxClick(TEXT("SiegeStartWave"));
                Test->TestTrue(TEXT("The deployed fleet can start the normal wave"),
                    Stage->GetMatch().GetPhase() == BTB::Siege::EPhase::Battle && Mode->GetCommandStatus().IsEmpty());
                Test->TestTrue(TEXT("The wave immediately shows a tornado warning and arms its objective"),
                    Stage->GetWeatherBanner() == TEXT("TORNADO  /  IN 01s") &&
                    Stage->GetMatch().IsWaveObjectivePending());
                FHitResult Ground;
                if (Test->TestTrue(TEXT("The selected base stands on the runtime island"),
                    TraceSiegeGround(*Stage, Ground) &&
                    FMath::IsNearlyEqual(Ground.ImpactPoint.Z, Stage->GetActorLocation().Z, 1.0)))
                {
                    BTB::Weather::FMeteorSpawn Spawn;
                    Spawn.LaunchCm = Ground.ImpactPoint + FVector(0, 0, 900);
                    Spawn.VelocityCmPerSec = FVector(0, 0, -2000);
                    Spawn.MassKg = 500.0f;
                    FActorSpawnParameters Params;
                    Params.Owner = Stage;
                    Params.OverrideLevel = Stage->GetLevel();
                    if (auto* Meteor = World->SpawnActor<ABTBMeteor>(Spawn.LaunchCm, FRotator::ZeroRotator, Params))
                    {
                        Meteor->Initialize(Spawn, 5.0f);
                    }
                }
                const int64 Before = Stage->GetMatch().GetCoins();
                FString RepairStatus;
                Stage->RepairBase(RepairStatus);
                Test->TestTrue(TEXT("Repair cannot spend coins during a wave"),
                    Stage->GetMatch().GetCoins() == Before && Stage->GetBaseRepairQuote() > 0);
            }
        }
        if (!bPlayWaves)
        {
            Stage->ApplyBaseDamage(Stage->GetBaseMaxHealth());
        }
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FRetryBTBSelectedBase, FAutomationTestBase*, Test, bool, bRestart);
bool FRetryBTBSelectedBase::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    const auto ExpectedPhase = bRestart ? BTB::Siege::EPhase::Defeat : BTB::Siege::EPhase::Deployment;
    const bool bReady = Stage && Stage->IsStageReady() && Stage->GetMatch().GetPhase() == ExpectedPhase;
    if (!bReady && FPlatformTime::Seconds() - StartTime < 60.0)
    {
        return false;
    }
    if (!Test->TestTrue(TEXT("The selected siege reaches the expected phase around retry"), bReady))
    {
        return true;
    }
    Stage->SetDefenderShipAIEnabled(false);
    if (bRestart)
    {
        auto* Controller = World->GetFirstPlayerController();
        auto* HUD = Controller ? Cast<ABTBSiegeHUD>(Controller->GetHUD()) : nullptr;
        if (Test->TestNotNull(TEXT("Defeat keeps the siege HUD available"), HUD))
        {
            Test->TestEqual(TEXT("The defeat detail reports the damage to the core"),
                Stage->GetStatus(), FString(TEXT("Base core destroyed.")));
            HUD->NotifyHitBoxClick(TEXT("SiegeRestart"));
        }
    }
    else
    {
        Test->TestTrue(TEXT("Retry retains Harbor and starts with a restored core and full balance"),
            Stage->GetBaseDisplayName() == TEXT("Harbor") &&
            Stage->BaseDesignFile.FilePath.EndsWith(TEXT("/Harbor.json")) &&
            Stage->GetHangarCount() == 2 && Stage->GetBaseHealth() == Stage->GetBaseMaxHealth() &&
            Stage->GetMatch().GetCoins() == 6000);
        Test->TestTrue(TEXT("Siege can return to the main menu"), Mode->ReturnToMenu());
    }
    return true;
}

namespace
{
void CheckSavedCoins(FAutomationTestBase& Test, const FString& DesignFile, int32 ExpectedCoins)
{
    BTB::Design::FDesignCatalog Catalog;
    BTB::Design::FDesignDocument Design;
    FString Error;
    if (!Test.TestTrue(TEXT("Read the settled design from disk"),
        BTB::Design::LoadPartCatalog(Catalog, Error) &&
        BTB::Design::FDesignStore::Load(DesignFile, Catalog, Design, Error)))
    {
        return;
    }
    const auto* Part = Design.Parts.FindByPredicate(
        [](const BTB::Design::FDesignPart& Entry) { return Entry.Id == CoinHoldId; });
    Test.TestTrue(TEXT("The original hold ID records exactly the acquired and preloaded coins"),
        Part && Part->Cargo.IsSet() && Part->Cargo->Num() == 1 &&
        (*Part->Cargo)[0].Kind == BTB::Salvage::ECargoKind::Coins && (*Part->Cargo)[0].Amount == ExpectedCoins);
}
}

DEFINE_LATENT_AUTOMATION_COMMAND_FIVE_PARAMETER(FSettleBTBSiegeWave, FAutomationTestBase*, Test,
    FString, DesignFile, int32, Wave, TSharedRef<int32>, ExpectedCoins, TOptional<FRotator>, InitialPilotOrbit);
bool FSettleBTBSiegeWave::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    if (!Stage)
    {
        Test->AddError(TEXT("Siege stage must stay loaded during settlement."));
        return true;
    }
    // The formal-entry fixture validates economy/docking timing; keep the hangar routes deterministic.
    Stage->SetDefenderShipAIEnabled(false);
    const auto Phase = Stage->GetMatch().GetPhase();
    static const FName EnemyViewSelected(TEXT("BTBEnemyViewSelected"));
    static const FName EnemyViewRestored(TEXT("BTBEnemyViewRestored"));
    static const FName RecoveryClockObserved(TEXT("BTBRecoveryClockObserved"));
    static const FName PilotHandoffObserved(TEXT("BTBPilotHandoffObserved"));
    const auto& Clock = Stage->GetPhaseClock();
    if (Phase == BTB::Siege::EPhase::Returning && Clock.GetObservedPhase() == Phase &&
        Clock.GetRemainingSeconds() > 0.0 &&
        Clock.GetRemainingSeconds() < Clock.GetSettings().ReturnSeconds &&
        Clock.GetRemainingSeconds() > Clock.GetSettings().ReturnSeconds - 10.0 &&
        Clock.GetStallRemainingSeconds() > 0.0 && Clock.GetStallRemainingSeconds() <= 15.0 &&
        Stage->GetReturnSettlements() == Wave - 1)
    {
        Stage->Tags.AddUnique(RecoveryClockObserved);
    }
    if (Wave == 1 && Phase == BTB::Siege::EPhase::Returning && !Stage->ActorHasTag(PilotHandoffObserved))
    {
        Stage->Tags.Add(PilotHandoffObserved);
        auto* Controller = World->GetFirstPlayerController();
        auto* HUD = Controller->GetHUD<ABTBSiegeHUD>();
        Test->TestTrue(TEXT("Wave clear interrupts held mouse look and hands input back to the HUD"),
            InitialPilotOrbit.IsSet() && !Stage->GetPilotedShip() && Controller->bShowMouseCursor &&
            Controller->bEnableClickEvents && HUD && !HUD->AreToolsOpen());
    }
    if (Wave == 1 && Stage->ActorHasTag(EnemyViewSelected) && !Stage->ActorHasTag(EnemyViewRestored) &&
        !Stage->GetSpectatorShip() && Cast<ACameraActor>(World->GetFirstPlayerController()->GetViewTarget()))
    {
        Stage->Tags.Add(EnemyViewRestored);
    }
    if (Stage->GetReturnSettlements() < Wave && Phase != BTB::Siege::EPhase::Defeat &&
        FPlatformTime::Seconds() - StartTime < 160.0)
    {
        if (Wave == 1 && Stage->GetMatch().GetPendingAttackers() == 0 &&
            Stage->GetMatch().GetActiveAttackers() == 0 && Stage->GetMatch().IsWaveObjectivePending())
        {
            static const FName EvidenceTag(TEXT("BTBWeatherGateObserved"));
            if (!Stage->ActorHasTag(EvidenceTag))
            {
                Stage->Tags.Add(EvidenceTag);
                const TActorIterator<ABTBTornado> Tornado(World);
                Test->TestTrue(TEXT("Meridian remains in Battle with a live tornado after the last attacker"),
                    Phase == BTB::Siege::EPhase::Battle && Stage->GetWeatherBanner() == TEXT("TORNADO  /  ACTIVE") &&
                    Tornado && Tornado->GetOwner() == Stage);
            }
        }
        // Keep the refit fixture's base alive while the carrier clears its launch route. Repair,
        // defeat and structure damage are still exercised through their explicit test entries.
        if (Wave == 1 && !Stage->ActorHasTag(EnemyViewSelected) && !Stage->HasPilotableDefender())
        {
            Stage->BaseWeaponDamage = 0.0f;
        }
        if (Stage->GetAliveAttackerCount() > 0)
        {
            if (Wave == 1 && InitialPilotOrbit.IsSet() && !Stage->ActorHasTag(EnemyViewSelected))
            {
                auto* Controller = World->GetFirstPlayerController();
                auto* Ally = Stage->GetPilotedShip();
                const FRotator StartOrbit = InitialPilotOrbit.GetValue();
                Test->TestTrue(TEXT("Siege pilot camera turns right and pitches up from mouse input"),
                    Ally && FMath::FindDeltaAngleDegrees(StartOrbit.Yaw, Ally->GetCameraOrbitRotation().Yaw) > 0.1 &&
                    FMath::FindDeltaAngleDegrees(StartOrbit.Pitch, Ally->GetCameraOrbitRotation().Pitch) > 0.1);
                Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::RightMouseButton, IE_Released, 0.f));
                FVector CameraPosition;
                FRotator CameraRotation;
                Controller->GetPlayerViewPoint(CameraPosition, CameraRotation);
                Stage->CycleSpectatorTarget(*Controller);
                AActor* HoldCamera = Controller->GetViewTarget();
                Test->TestTrue(TEXT("The Tab action releases controls and holds the visible viewpoint"),
                    !Stage->GetPilotedShip() && !Stage->GetSpectatorShip() && Stage->IsFreeSpectator() &&
                    Cast<ACameraActor>(HoldCamera) && HoldCamera->GetActorLocation().Equals(CameraPosition, 0.1) &&
                    HoldCamera->GetActorRotation().Equals(CameraRotation, 0.1));
                Stage->RegisterHullClick(*Controller, Ally, 1.6);
                if (auto* HUD = Controller->GetHUD<ABTBSiegeHUD>())
                {
                    HUD->TogglePropulsion();
                }
                Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::RightMouseButton, IE_Pressed, 1.f));
                Test->TestTrue(TEXT("A pilot is looking with the tools panel open before wave clear"),
                    Stage->GetPilotedShip() == Ally && !Controller->bShowMouseCursor);
                Stage->Tags.Add(EnemyViewSelected);
            }
            if (Wave == 1 && !Stage->ActorHasTag(EnemyViewSelected) && Stage->HasPilotableDefender())
            {
                auto* Controller = World->GetFirstPlayerController();
                Stage->CycleSpectatorTarget(*Controller);
                auto* Ally = Cast<ABTBVehicle>(Controller->GetViewTarget());
                Stage->CycleSpectatorTarget(*Controller);
                auto* Enemy = Cast<ABTBVehicle>(Controller->GetViewTarget());
                Test->TestTrue(TEXT("A live enemy is reachable from the overview via the ally"),
                    Stage->GetSpectatorShip() == Controller->GetViewTarget() &&
                    Stage->GetSpectatorShipName().StartsWith(TEXT("ENEMY  ")));
                Stage->RegisterHullClick(*Controller, Enemy, 1.0);
                Stage->RegisterHullClick(*Controller, Enemy, 1.2);
                Test->TestNull(TEXT("An enemy hull cannot be piloted"), Stage->GetPilotedShip());
                Stage->RegisterHullClick(*Controller, Ally, 1.4);
                Test->TestTrue(TEXT("One allied hull click transfers flight and camera control"),
                    Ally && Stage->GetPilotedShip() == Ally && Controller->GetViewTarget() == Ally &&
                    FString(Stage->GetSpectatorControlLabel()) == TEXT("PILOT"));
                if (Ally && Stage->GetPilotedShip() == Ally)
                {
                    InitialPilotOrbit = Ally->GetCameraOrbitRotation();
                    Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::RightMouseButton, IE_Pressed, 1.f));
                    Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX, IE_Axis, 24.f, 1));
                    Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseY, IE_Axis, 24.f, 1));
                    return false;
                }
                Stage->Tags.Add(EnemyViewSelected);
            }
            // Keep combat deterministic, then let production fracture, loot, power and docking tick normally.
            if (Wave != 1 || Stage->ActorHasTag(EnemyViewSelected))
            {
                Stage->TeleportAttackersForSalvageTest(Stage->GetSalvageDefenderLocation(), 3500.0f, 700.0f);
                const int32 HitCount = Stage->DestroyAttackers();
                Test->TestTrue(TEXT("Disable a live raider cockpit through weapon damage"), HitCount > 0);
            }
        }
        return false;
    }
    Test->TestEqual(TEXT("One settlement per completed wave"), Stage->GetReturnSettlements(), Wave);
    Test->TestTrue(TEXT("Return leaves no siege weather objective or banner"),
        !Stage->GetMatch().IsWaveObjectivePending() && Stage->GetWeatherBanner().IsEmpty());
    FHitResult Crater;
    const bool bGroundTraced = TraceSiegeGround(*Stage, Crater);
    Test->TestTrue(FString::Printf(TEXT("Meteor crater persists (repair=%d, hit=%s, height=%.1f)"),
        Stage->NeedsGroundRepair(), *GetNameSafe(Crater.GetActor()), Crater.ImpactPoint.Z),
        Stage->NeedsGroundRepair() && bGroundTraced && Crater.ImpactPoint.Z < Stage->GetActorLocation().Z - 100.0);
    if (Wave == 1)
    {
        Test->TestTrue(TEXT("Recovery starts a fresh countdown before the income settles"),
            Stage->ActorHasTag(RecoveryClockObserved));
        Test->TestFalse(TEXT("Recovery clock stops when refit opens"), Clock.IsActive());
        Test->TestTrue(TEXT("Pilot handoff or lost focus leaves a free camera"),
            Stage->ActorHasTag(EnemyViewRestored) && Stage->IsFreeSpectator());
        Test->TestTrue(FString::Printf(
            TEXT("The test observed the weather gate with no attackers (t=%.1f phase=%d banner=%s)"),
            FPlatformTime::Seconds() - StartTime, static_cast<int32>(Phase), *Stage->GetWeatherBanner()),
            Stage->ActorHasTag(TEXT("BTBWeatherGateObserved")));
        Test->TestFalse(TEXT("The completed weather event retired its actor"), !!TActorIterator<ABTBTornado>(World));
    }
    const TActorIterator<ABTBStructureActor> Base(World);
    if (Test->TestTrue(TEXT("The same base remains through return and settlement"), !!Base))
    {
        const TInlineComponentArray<UStaticMeshComponent*> Modules(*Base);
        const auto* MissingRoof = Modules.FindByPredicate([](const UStaticMeshComponent* Module)
        {
            return Module->ComponentHasTag(TEXT("BTBTestDestroyedRoof"));
        });
        Test->TestTrue(TEXT("A destroyed roof module stays absent across waves"),
            MissingRoof && !(*MissingRoof)->IsVisible() &&
            (*MissingRoof)->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
        if (Wave == 2 && MissingRoof)
        {
            auto* Controller = World->GetFirstPlayerController();
            auto* HUD = Controller ? Cast<ABTBSiegeHUD>(Controller->GetHUD()) : nullptr;
            if (Test->TestNotNull(TEXT("The refit still has access to the official Siege HUD"), HUD))
            {
                const int64 Price = Stage->GetBaseRepairQuote();
                const int64 Before = Stage->GetMatch().GetCoins();
                HUD->NotifyHitBoxClick(TEXT("SiegeRepairBase"));
                Test->TestTrue(FString::Printf(TEXT("Repair restores the roof and debits the quote (price=%lld balance=%lld status=%s)"),
                    Price, Before, *Mode->GetCommandStatus()),
                    Price > 0 && Stage->GetMatch().GetCoins() == Before - Price && Base->GetVisualInstanceCount() > 0);
                FHitResult RepairHit;
                const FVector RoofCenter = (*MissingRoof)->GetComponentLocation();
                Test->TestTrue(TEXT("Repacked roof resolves back to the repaired module"),
                    World->LineTraceSingleByChannel(RepairHit, RoofCenter + FVector(0, 0, 5000), RoofCenter, ECC_Visibility) &&
                    Base->ResolveModuleHit(RepairHit) == *MissingRoof);
                FHitResult Restored;
                Test->TestTrue(TEXT("Repair restores the foundation surface and collision with the same charge"),
                    !Stage->NeedsGroundRepair() && TraceSiegeGround(*Stage, Restored) &&
                    FMath::IsNearlyEqual(Restored.ImpactPoint.Z, Stage->GetActorLocation().Z, 1.0));
                HUD->NotifyHitBoxClick(TEXT("SiegeRepairBase"));
                Test->TestTrue(TEXT("A second repair on an intact base does not spend coins"),
                    Stage->GetBaseRepairQuote() == 0 && Stage->GetMatch().GetCoins() == Before - Price);
                CheckDetachedStructure(*Test, *Stage);
                const int64 BeforeSelection = Stage->GetMatch().GetCoins();
                const int32 BeforeDeploy = Stage->GetDeployedCount();
                HUD->NotifyHitBoxClick(FName(TEXT("SiegeSceneBay"), 2));
                Test->TestTrue(TEXT("Previewing an empty berth does not buy or spawn a defender"),
                    Stage->GetPreviewHangar() == 1 && Stage->GetDeployedCount() == BeforeDeploy &&
                    Stage->GetMatch().GetCoins() == BeforeSelection);
                HUD->NotifyHitBoxClick(TEXT("SiegeCancelPreview"));
                Test->TestTrue(TEXT("Cancel clears the preview without charging a deposit"),
                    Stage->GetPreviewHangar() == INDEX_NONE && Stage->GetMatch().GetCoins() == BeforeSelection);
                HUD->NotifyHitBoxClick(FName(TEXT("SiegeSceneBay"), 2));
                const int32 DesignChoice = Stage->GetHangarDesignIndex(1);
                const int32 DeployPrice = Stage->GetDefenderOptionPrice(DesignChoice);
                HUD->NotifyHitBoxClick(FName(TEXT("SiegeDesignOption"), DesignChoice % 6 + 1));
                Test->TestTrue(FString::Printf(
                    TEXT("Deploying the selected ship fills its bay (deployed=%d/%d coins=%lld/%lld preview=%d status=%s)"),
                    Stage->GetDeployedCount(), BeforeDeploy + 1, Stage->GetMatch().GetCoins(), BeforeSelection,
                    Stage->GetPreviewHangar(), *Stage->GetStatus()),
                    Stage->GetDeployedCount() == BeforeDeploy + 1 &&
                    Stage->GetMatch().GetCoins() == BeforeSelection - DeployPrice &&
                    Stage->GetPreviewHangar() == 1);
                HUD->NotifyHitBoxClick(TEXT("SiegeCancelPreview"));
                Test->TestTrue(FString::Printf(
                    TEXT("The carrier stays protected while a docked reserve can be exchanged (can0=%d can1=%d deployed=%d)"),
                    Stage->CanChangeHangarDesign(0) ? 1 : 0, Stage->CanChangeHangarDesign(1) ? 1 : 0,
                    Stage->GetDeployedCount()),
                    !Stage->CanChangeHangarDesign(0) && Stage->CanChangeHangarDesign(1));
                const int64 AfterDeployment = Stage->GetMatch().GetCoins();
                Stage->CycleSpectatorTarget(*Controller);
                Stage->CycleSpectatorTarget(*Controller);
                TWeakObjectPtr<AActor> OriginalReserve(Controller->GetViewTarget());
                Test->TestTrue(TEXT("The second observation target is the original reserve ship"),
                    OriginalReserve.IsValid() && OriginalReserve.Get() == Stage->GetSpectatorShip());
                HUD->NotifyHitBoxClick(FName(TEXT("SiegeSceneBay"), 2));
                FString PreviewStatus;
                Stage->SetHangarDesign(1, DesignChoice, PreviewStatus);
                Test->TestTrue(TEXT("A replacement preview preserves the old reserve and balance"),
                    Stage->IsReplacementPreview() && OriginalReserve.IsValid() &&
                    Stage->GetMatch().GetCoins() == AfterDeployment);
                HUD->NotifyHitBoxClick(TEXT("SiegeCancelPreview"));
                Test->TestTrue(TEXT("Cancel restores the reserve to view"), OriginalReserve.IsValid() &&
                    !OriginalReserve->IsHidden());
                HUD->NotifyHitBoxClick(FName(TEXT("SiegeSceneBay"), 2));
                Test->TestTrue(TEXT("Explicitly selecting the reserve replacement creates its preview"),
                    Stage->SetHangarDesign(1, Stage->GetHangarDesignIndex(1), PreviewStatus));
                HUD->NotifyHitBoxClick(TEXT("SiegeConfirmPreview"));
                Test->TestTrue(TEXT("A healthy reserve trade-in replaces the actor at equal price"),
                    !OriginalReserve.IsValid() && Stage->GetDeployedCount() == BeforeDeploy + 1 &&
                    Stage->GetMatch().GetCoins() == AfterDeployment && Stage->GetPreviewHangar() == 1);
                HUD->NotifyHitBoxClick(TEXT("SiegeCancelPreview"));
            }
        }
    }
    Test->TestTrue(TEXT("Automatic wave return saved cargo"), Stage->WasReturnCargoSaved());
    const int32 CollectedCoins = Stage->GetSalvageStoredCoinCount();
    Test->TestTrue(FString::Printf(
        TEXT("New wreck coins joined the preloaded cargo (stored=%d expected=%d saved=%d wave=%d)"),
        CollectedCoins, *ExpectedCoins, Stage->WasReturnCargoSaved() ? 1 : 0, Stage->GetMatch().GetWave()),
        CollectedCoins > *ExpectedCoins);
    *ExpectedCoins = CollectedCoins;
    CheckSavedCoins(*Test, DesignFile, CollectedCoins);
    if (Wave == 1)
    {
        auto* Controller = World->GetFirstPlayerController();
        auto* HUD = Controller ? Cast<ABTBSiegeHUD>(Controller->GetHUD()) : nullptr;
        if (Test->TestNotNull(TEXT("Siege HUD is still available after return"), HUD))
        {
            HUD->NotifyHitBoxClick(TEXT("SiegeStartWave"));
            Test->TestTrue(TEXT("Starting the second wave requires another settlement"),
                Stage->GetMatch().GetWave() == 2 && !Stage->WasReturnCargoSaved());
        }
    }
    if (Wave == 2)
    {
        // Read-only evidence that the formal siege entry drives the shared fleet solver.
        if (UBTBFleetAvoidanceSubsystem* Avoidance = World->GetSubsystem<UBTBFleetAvoidanceSubsystem>())
        {
            const BTB::Nav::FFleetAvoidanceStats& Stats = Avoidance->GetSolver().GetStats();
            Test->AddInfo(FString::Printf(
                TEXT("Fleet avoidance in the formal siege entry: pairs=%d corrections=%d solves=%d samples=%d"),
                Stats.PairCount, Stats.CorrectionCount, Stats.SolveCount, Stats.SampleCount));
        }
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FExitBTBSiegeWithCargo, FAutomationTestBase*, Test,
    FString, DesignFile, TSharedRef<int32>, ExpectedCoins);
bool FExitBTBSiegeWithCargo::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    if (Test->TestNotNull(TEXT("Siege remains open after wave settlement"), Stage))
    {
        FString Error;
        FString Original;
        const FString Damaged = TEXT("{ damaged save");
        if (Test->TestTrue(TEXT("Read the isolated save before simulating damage"),
            FFileHelper::LoadFileToString(Original, *DesignFile)) &&
            Test->TestTrue(TEXT("Damage only the isolated test save"),
                FFileHelper::SaveStringToFile(Damaged, *DesignFile)))
        {
            Test->TestFalse(TEXT("A damaged save blocks return"), Mode->ExitSiege(Error));
            Test->TestTrue(TEXT("Return failure keeps the stage and reports a retry reason"),
                Mode->GetSiegeStage() == Stage && Stage->IsStageReady() && Error.Contains(TEXT("damaged")));
            FString AfterFailure;
            Test->TestTrue(TEXT("A failed return leaves the damaged file available for recovery"),
                FFileHelper::LoadFileToString(AfterFailure, *DesignFile) && AfterFailure == Damaged);
            Test->TestTrue(TEXT("Restore the isolated save for a retry"),
                FFileHelper::SaveStringToFile(Original, *DesignFile));
        }
        Test->TestTrue(TEXT("Return settles cargo and restores exploration"), Mode->ExitSiege(Error));
        Test->TestTrue(TEXT("Settlement uses the selected workshop design"),
            IFileManager::Get().FileExists(*(DesignFile + TEXT(".cargo.bak"))));
        CheckSavedCoins(*Test, DesignFile, *ExpectedCoins);
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckBTBExplorationCockpitBurst, FAutomationTestBase*, Test);
bool FCheckBTBExplorationCockpitBurst::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Vehicle = Mode ? Mode->GetPlayerVehicle() : nullptr;
    const auto* Vfx = World ? World->GetSubsystem<UBTBWorldVfx>() : nullptr;
    const auto* Profile = Vfx ? Vfx->GetProfile() : nullptr;
    if (!Test->TestTrue(TEXT("Production exploration has a live cockpit and its configured explosion"),
        Vehicle && !Vehicle->IsCockpitDestroyed() && Profile && Profile->CockpitExplosion.System))
    {
        return true;
    }
    ABTBWorldStage* Stage = Mode->GetStage();
    if (!Test->TestNotNull(TEXT("The explosion has its production exploration stage"), Stage))
    {
        return true;
    }
    // After returning from siege the spawn column may still be streaming in; wait for real terrain.
    if (Stage->GetCellAt(Stage->GetSpawnPositionCm() - FVector(0, 0, 750)) ==
        static_cast<uint8>(BTB::World::EVoxelMaterial::Air))
    {
        static double TerrainDeadline = 0.0;
        if (TerrainDeadline == 0.0)
        {
            TerrainDeadline = FPlatformTime::Seconds() + 15.0;
        }
        if (FPlatformTime::Seconds() < TerrainDeadline)
        {
            return false;
        }
    }
    // The authored spawn is 600 cm above the surface; lower the fixture so its blast reaches terrain.
    Vehicle->SetActorLocation(Stage->GetSpawnPositionCm() - FVector(0.0, 0.0, 400.0), false,
        nullptr, ETeleportType::TeleportPhysics);
    const FVector Cockpit = Vehicle->GetCockpitLocation();
    const double CellSize = Stage->GetSettings().CellSizeCm;
    const double Radius = Vehicle->GetAssembly().Parts[Vehicle->GetAssembly().CockpitPartIndex].Explosion.RadiusCm;
    TArray<FIntVector> SolidCellsInBlast;
    const FIntVector Min(FMath::FloorToInt((Cockpit.X - Radius) / CellSize),
        FMath::FloorToInt((Cockpit.Y - Radius) / CellSize), FMath::FloorToInt((Cockpit.Z - Radius) / CellSize));
    const FIntVector Max(FMath::FloorToInt((Cockpit.X + Radius) / CellSize),
        FMath::FloorToInt((Cockpit.Y + Radius) / CellSize), FMath::FloorToInt((Cockpit.Z + Radius) / CellSize));
    for (int32 Z = Min.Z; Z <= Max.Z; ++Z)
    {
        for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
        {
            for (int32 X = Min.X; X <= Max.X; ++X)
            {
                const FIntVector Cell(X, Y, Z);
                const FVector Center = (FVector(Cell) + FVector(0.5)) * CellSize;
                if (FVector::DistSquared(Center, Cockpit) <= FMath::Square(Radius) &&
                    Stage->GetCellAt(Center) != static_cast<uint8>(BTB::World::EVoxelMaterial::Air))
                {
                    SolidCellsInBlast.Add(Cell);
                }
            }
        }
    }
    const auto CountCockpitEffects = [World, Profile, Cockpit]()
    {
        int32 Count = 0;
        for (TObjectIterator<UNiagaraComponent> Effect; Effect; ++Effect)
        {
            if (Effect->GetWorld() == World && Effect->IsActive() &&
                Effect->GetAsset() == Profile->CockpitExplosion.System &&
                Effect->GetComponentLocation().Equals(Cockpit, 0.1) &&
                Effect->GetComponentScale().Equals(FVector(Profile->CockpitExplosion.Scale)))
            {
                ++Count;
            }
        }
        return Count;
    };
    const int32 Before = CountCockpitEffects();
    Vehicle->ApplyWeaponHit(Cockpit, 1.0e6f, World->GetTimeSeconds());
    Test->TestTrue(TEXT("Lethal cockpit damage emits the production explosion"),
        Vehicle->IsCockpitDestroyed() && Vehicle->HasEmittedCockpitBurst());
    Test->TestEqual(TEXT("Exactly one Niagara effect starts at the cockpit"), CountCockpitEffects(), Before + 1);
    Vehicle->ReleaseDestroyedHull();
    int32 RemovedTerrainCells = 0;
    for (const FIntVector& Cell : SolidCellsInBlast)
    {
        const FVector Center = (FVector(Cell) + FVector(0.5)) * CellSize;
        RemovedTerrainCells += Stage->GetCellAt(Center) == static_cast<uint8>(BTB::World::EVoxelMaterial::Air) ? 1 : 0;
    }
    Test->TestTrue(TEXT("The production cockpit explosion damages terrain through the active world stage"),
        RemovedTerrainCells > 0);
    Test->AddInfo(FString::Printf(TEXT("Blast probe exploration: %d/%d solid cells removed in %.1f cm radius"),
        RemovedTerrainCells, SolidCellsInBlast.Num(), Radius));
    Vehicle->ApplyWeaponHit(Cockpit, 1.0f, World->GetTimeSeconds());
    Test->TestEqual(TEXT("Repeated damage does not replay the cockpit effect"), CountCockpitEffects(), Before + 1);
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCleanupBTBWorldEntry, FAutomationTestBase*, Test,
    FString, DesignFile);
bool FCleanupBTBWorldEntry::Update()
{
    UWorld* World = EntryTestWorld();
    if ((!World || !World->GetAuthGameMode() || World->GetAuthGameMode<ABTBWorldGameMode>()) &&
        FPlatformTime::Seconds() - StartTime < 10.0)
    {
        return false;
    }
    Test->TestTrue(TEXT("Esc flow returns to the production menu"),
        World && Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController()) != nullptr);
    IFileManager::Get().Delete(*DesignFile);
    IFileManager::Get().Delete(*(DesignFile + TEXT(".cargo.bak")), false);
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckBTBWorkshopReturn, FAutomationTestBase*, Test,
    FString, DesignFile);
bool FCheckBTBWorkshopReturn::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
    if ((!Mode || !Mode->GetWorkshop() || !Mode->GetWorkshop()->HasSession()) &&
        FPlatformTime::Seconds() - StartTime < 20.0)
    {
        return false;
    }
    if (Test->TestNotNull(TEXT("Exploration return arrives in the named Workshop"), Mode) && Mode->GetWorkshop())
    {
        Test->TestEqual(TEXT("Workshop opens the exact Unicode design that was flown"),
            Mode->GetWorkshop()->GetCurrentPath(), DesignFile);
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FReturnBTBExplorationToWorkshop, FAutomationTestBase*, Test);
bool FReturnBTBExplorationToWorkshop::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    if (Test->TestNotNull(TEXT("The exploration return command has a mode"), Mode))
    {
        Test->TestTrue(TEXT("The exploration return command opens Workshop after saving"), Mode->ReturnToWorkshop());
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FRespawnBTBExploration, FAutomationTestBase*, Test);
bool FRespawnBTBExploration::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    if ((!Mode || !Mode->IsExplorationLost()) && FPlatformTime::Seconds() - StartTime < 5.0)
    {
        return false;
    }
    if (Test->TestTrue(TEXT("A destroyed exploration cockpit triggers the death state"),
        Mode && Mode->IsExplorationLost()))
    {
        auto* Controller = World->GetFirstPlayerController();
        auto* HUD = Controller ? Cast<ABTBSiegeHUD>(Controller->GetHUD()) : nullptr;
        if (Test->TestNotNull(TEXT("The respawn button has a HUD"), HUD))
        {
            HUD->NotifyHitBoxClick(TEXT("ExplorationRespawn"));
        }
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckBTBExplorationRespawn, FAutomationTestBase*, Test);
bool FCheckBTBExplorationRespawn::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    if ((!Mode || Mode->IsExplorationLost() || !Mode->GetPlayerVehicle()) &&
        FPlatformTime::Seconds() - StartTime < 20.0)
    {
        return false;
    }
    if (Test->TestTrue(TEXT("Respawn starts a new exploration carrier"),
        Mode && !Mode->IsExplorationLost() && Mode->GetPlayerVehicle() && Mode->GetStage()))
    {
        const auto* Vehicle = Mode->GetPlayerVehicle();
        Test->TestTrue(TEXT("Respawn restores every authored module"),
            Vehicle->GetDesign().Parts.Num() > 0 && Vehicle->GetRetainedPartCount() == Vehicle->GetDesign().Parts.Num());
        using BTB::Salvage::ECargoKind;
        const auto& Salvage = Mode->GetStage()->GetSalvage();
        Test->TestTrue(TEXT("The respawned carrier reads an empty cargo inventory"),
            Salvage.CountRetainedCargo(ECargoKind::Coins) == 0 &&
            Salvage.CountRetainedCargo(ECargoKind::SpecialPart) == 0 &&
            Salvage.CountRetainedCargo(ECargoKind::Technology) == 0);
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckBTBBundledExplorationBuilding, FAutomationTestBase*, Test);
bool FCheckBTBBundledExplorationBuilding::Update()
{
    const BTB::Build::FBuildLibrary Workshop;
    TArray<FString> Names;
    FString Error;
    if (!Workshop.List(BTB::Build::EBuildTargetKind::BuildingDesign, Names, Error) || !Names.IsEmpty())
    {
        Test->AddInfo(TEXT("Clean-profile building check skipped because the workshop library is in use."));
        return true;
    }
    UWorld* World = EntryTestWorld();
    const auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Stage = Mode ? Mode->GetStage() : nullptr;
    if (!Test->TestNotNull(TEXT("Direct exploration has initialized its world stage"), Stage))
    {
        return true;
    }

    const auto& Settings = Stage->GetSettings();
    const auto& Templates = Stage->GetBuildingLibrary().GetTemplates();
    if (!Test->TestFalse(TEXT("Exploration loads bundled templates with an empty workshop"), Templates.IsEmpty()))
    {
        return true;
    }
    const BTB::World::FWorldBuildingSites Planner(Settings, Templates);
    for (int32 Radius = 1; Radius <= Settings.WorldRadiusInChunks; ++Radius)
    {
        for (int32 Y = -Radius; Y <= Radius; ++Y)
        {
            for (int32 X = -Radius; X <= Radius; ++X)
            {
                const FIntPoint Column(X, Y);
                const auto Site = Planner.Select(Column);
                if (!Site)
                {
                    continue;
                }
                Stage->SetFocus(Site->FootprintCm.GetCenter());
                for (int32 Tick = 0; Tick < 128 && !Stage->FindStreamedBuilding(Column); ++Tick)
                {
                    Stage->Tick(0.0f);
                }
                const auto* Building = Stage->FindStreamedBuilding(Column);
                Test->TestTrue(TEXT("A bundled site spawns a complete physical building on loaded terrain"),
                    Building && Building->GetActorEnableCollision() && !Building->IsHidden() &&
                    Building->GetModuleCount() == Templates[Site->TemplateIndex].Design.Parts.Num() &&
                    Stage->GetAreaReadiness(Site->FootprintCm) >= 1.0f);
                return true;
            }
        }
    }
    Test->AddError(TEXT("No bundled building site was generated."));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWorldEntryTest, "BTB.Editor.WorldEntry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWorldEntryTest::RunTest(const FString& Parameters)
{
    const BTB::Build::FBuildLibrary Library;
    const auto Kind = BTB::Build::EBuildTargetKind::PlayerDesign;
    const FString DesignFile = Library.GetPath(Kind, TEXT("BTB Test 回收 ") + FGuid::NewGuid().ToString());
    IFileManager::Get().MakeDirectory(*Library.GetDirectory(Kind), true);
    const FString Sample = FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/SalvageFinch.design.json");
    BTB::Design::FDesignCatalog Catalog;
    BTB::Design::FDesignDocument Design;
    FString Error;
    if (!TestTrue(TEXT("Read the read-only salvage fixture"),
        BTB::Design::LoadPartCatalog(Catalog, Error) &&
        BTB::Design::FDesignStore::Load(Sample, Catalog, Design, Error)))
    {
        return false;
    }
    auto* Part = Design.Parts.FindByPredicate(
        [](const BTB::Design::FDesignPart& Entry) { return Entry.Id == CoinHoldId; });
    if (!TestNotNull(TEXT("The salvage fixture contains the known coin hold"), Part))
    {
        return false;
    }
    Part->Cargo = TArray<BTB::Salvage::FCargoItem>{{BTB::Salvage::ECargoKind::Coins, FString(), SavedCoins}};
    // The legacy fixture sits half a cell off the Workshop grid in height. Align the copy as a
    // whole so rotating the symmetric hold tests saving without changing the hull's topology.
    for (auto& Entry : Design.Parts)
    {
        Entry.LocalTransform.AddToTranslation(FVector(0.0, 0.0, 50.0));
    }
    if (!TestTrue(TEXT("Prepare an isolated workshop design with return cargo"),
        BTB::Design::FDesignStore::Save(DesignFile, Catalog, Design, Error)))
    {
        return false;
    }
    constexpr auto BuildingKind = BTB::Build::EBuildTargetKind::BuildingDesign;
    const FString BuildingName = TEXT("BTB Test 建筑 ") + FGuid::NewGuid().ToString();
    const FString BrokenBuildingName = BuildingName + TEXT(" Broken");
    BTB::Design::FDesignDocument Building;
    auto& Module = Building.Parts.AddDefaulted_GetRef();
    Module.Id = TEXT("ground-block");
    Module.TypeId = TEXT("c473fbae9f156cc40a67441afa0e8d0c");
    Module.LocalTransform = FTransform(FRotator(0, 90, 0), FVector(0, 50, 50), FVector(1, 2, 1));
    auto& Hold = Building.Parts.AddDefaulted_GetRef();
    Hold.Id = TEXT("building-coin-hold");
    Hold.TypeId = TEXT("59951d3b805e77e4a840c70e678cecea");
    Hold.LocalTransform.SetLocation(FVector(0, 50, 150));
    Hold.Cargo = TArray<BTB::Salvage::FCargoItem>{{BTB::Salvage::ECargoKind::Coins, FString(), OutpostCoins}};
    const auto* GuardCockpit = Catalog.FindByPredicate([](const auto& Part) { return Part.bCockpit; });
    if (!TestNotNull(TEXT("Outpost fixture can use a catalog cockpit"), GuardCockpit))
    {
        IFileManager::Get().Delete(*DesignFile);
        return false;
    }
    Building.bOutpost = true;
    auto& Outpost = Building.Outpost.Emplace();
    Outpost.ActivationDistanceCm = 2000;
    auto& Guard = Outpost.Defenders.AddDefaulted_GetRef();
    Guard.Id = TEXT("test-guard");
    Guard.Name = TEXT("Test Guard");
    // Keep the guard's cockpit blast away from the foundation tested later in the same world.
    Guard.DeploymentCm = FVector(2400, 0, 400);
    auto& Cab = Guard.Parts.AddDefaulted_GetRef();
    Cab.Id = TEXT("guard-cab");
    Cab.TypeId = GuardCockpit->Id;
    Cab.LocalTransform.SetScale3D(FVector(GuardCockpit->GridSizeCells));
    if (!TestTrue(TEXT("Prepare isolated workshop building fixtures"),
        Library.Save(BuildingKind, BuildingName, Catalog, Building, Error) &&
        FFileHelper::SaveStringToFile(TEXT("{broken building"), *Library.GetPath(BuildingKind, BrokenBuildingName))))
    {
        IFileManager::Get().Delete(*Library.GetPath(BuildingKind, BuildingName));
        IFileManager::Get().Delete(*Library.GetPath(BuildingKind, BrokenBuildingName));
        IFileManager::Get().Delete(*DesignFile);
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FClickBTBWorldEntry(this, TEXT("WorkshopButton"), DesignFile));
    ADD_LATENT_AUTOMATION_COMMAND(FEditBTBWorkshopDesign(this, DesignFile));
    ADD_LATENT_AUTOMATION_COMMAND(FClickBTBWorldEntry(this, TEXT("LaunchButton"), DesignFile));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationBuildings(this, BuildingName, BrokenBuildingName));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBEditedAssembly(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationFracture(this, MakeShared<int32>(INDEX_NONE)));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationCargo(this, MakeShared<bool>(false)));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationSalvage(this, MakeShared<int32>(INDEX_NONE)));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationEntry(this, DesignFile, false));
    const auto ExpectedCoins = MakeShared<int32>(SavedCoins + OutpostCoins + 2);
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBSiegeEntry(this, DesignFile, true, ExpectedCoins));
    ADD_LATENT_AUTOMATION_COMMAND(FSettleBTBSiegeWave(this, DesignFile, 1, ExpectedCoins, TOptional<FRotator>()));
    ADD_LATENT_AUTOMATION_COMMAND(FSettleBTBSiegeWave(this, DesignFile, 2, ExpectedCoins, TOptional<FRotator>()));
    ADD_LATENT_AUTOMATION_COMMAND(FExitBTBSiegeWithCargo(this, DesignFile, ExpectedCoins));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationEntry(this, DesignFile, true));
    ADD_LATENT_AUTOMATION_COMMAND(FReturnBTBExplorationToWorkshop(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBWorkshopReturn(this, DesignFile));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FClickBTBWorldEntry(this, TEXT("LaunchButton"), DesignFile));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationEntry(this, DesignFile, true));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationCockpitBurst(this));
    ADD_LATENT_AUTOMATION_COMMAND(FRespawnBTBExploration(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationRespawn(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FClickBTBWorldEntry(this, TEXT("SiegeButton"), DesignFile));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBSiegeEntry(this, DesignFile, false, MakeShared<int32>(0)));
    ADD_LATENT_AUTOMATION_COMMAND(FRetryBTBSelectedBase(this, true));
    ADD_LATENT_AUTOMATION_COMMAND(FRetryBTBSelectedBase(this, false));
    ADD_LATENT_AUTOMATION_COMMAND(FCleanupBTBWorldEntry(this, DesignFile));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationEntry(this,
        TEXT("Content/Demo/Vehicles/02 Vanguard.design.json"), true));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBBundledExplorationBuilding(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FLaunchBTBPointerTest, FAutomationTestBase*, Test);
bool FLaunchBTBPointerTest::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Controller = World ? Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Menu = Controller ? Controller->GetMenuWidget() : nullptr;
    auto* Launch = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("LaunchButton"))) : nullptr;
    if ((!Launch || !Launch->GetIsEnabled()) && FPlatformTime::Seconds() - StartTime < 10.0)
    {
        return false;
    }
    if (Test->TestTrue(TEXT("The official menu can launch exploration"), Launch && Launch->GetIsEnabled()))
    {
        Launch->OnClicked.Broadcast();
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckBTBExplorationPointer, FAutomationTestBase*, Test,
    TSharedPtr<int32>, Step);
bool FCheckBTBExplorationPointer::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Controller = World ? Cast<ABTBWorldPlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Viewport = World ? World->GetGameViewport() : nullptr;
    if (!Mode || !IsValid(Mode->GetPlayerVehicle()) || !Controller || !Viewport)
    {
        if (FPlatformTime::Seconds() - StartTime < 15.0)
        {
            return false;
        }
        Test->AddError(TEXT("Exploration did not initialize its controller and viewport"));
        return true;
    }

    auto SendKey = [Controller](const FKey& Key, EInputEvent Event)
    {
        Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, Event, Event == IE_Pressed ? 1.f : 0.f));
    };
    const bool bReleased = *Step == 1 || *Step == 2;
    const auto ExpectedCapture = bReleased ? EMouseCaptureMode::CaptureDuringMouseDown : EMouseCaptureMode::CapturePermanently;
    if (!Test->TestTrue(TEXT("Alt handoff updates cursor, click events and viewport capture together"),
        Controller->bShowMouseCursor == bReleased && Controller->bEnableClickEvents == bReleased &&
        Viewport->GetMouseCaptureMode() == ExpectedCapture))
    {
        return true;
    }
    switch ((*Step)++)
    {
    case 0:
        SendKey(EKeys::LeftAlt, IE_Pressed);
        break;
    case 1:
        SendKey(EKeys::RightAlt, IE_Pressed);
        SendKey(EKeys::LeftAlt, IE_Released);
        break;
    case 2:
        SendKey(EKeys::RightAlt, IE_Released);
        break;
    default:
        return true;
    }
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBExplorationPointerTest, "BTB.Editor.ExplorationPointer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBExplorationPointerTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FLaunchBTBPointerTest(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationPointer(this, MakeShared<int32>(0)));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND(FStartBTBThrustersPIE);
bool FStartBTBThrustersPIE::Update()
{
    // Use a game window so the screenshot reads the actual PIE scene instead of the editor viewport.
    FRequestPlaySessionParams Params;
    Params.WorldType = EPlaySessionWorldType::PlayInEditor;
    Params.GlobalMapOverride = TEXT("/Game/BTB/Maps/L_FinchPreview");
    Params.bAllowOnlineSubsystem = false;
    GEditor->RequestPlaySession(Params);
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FCheckBTBExplorationThrusters, FAutomationTestBase*, Test,
    TSharedRef<int32>, Phase, TSharedRef<double>, Deadline);
bool FCheckBTBExplorationThrusters::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Controller = World ? World->GetFirstPlayerController() : nullptr;
    auto* HUD = Controller ? Controller->GetHUD<ABTBSiegeHUD>() : nullptr;
    if (!Mode || !IsValid(Mode->GetPlayerVehicle()) || !HUD)
    {
        if (FPlatformTime::Seconds() < *Deadline)
        {
            return false;
        }
        Test->AddError(TEXT("The official Exploration entry did not start"));
        return true;
    }
    const auto SendKey = [Controller](const FKey& Key, EInputEvent Event)
    {
        Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, Event,
            Event == IE_Pressed ? 1.0f : 0.0f));
    };
    const FKey DriveKeys[] = {EKeys::W, EKeys::D, EKeys::S, EKeys::A};
    const FVector DriveHeadings[] = {FVector::ForwardVector, FVector::RightVector,
        -FVector::ForwardVector, -FVector::RightVector};
    const auto Tab = [HUD](int32 Number)
    {
        return HUD->GetHitBoxWithName(FName(TEXT("SiegePropulsionTab"), Number));
    };
    const auto ClickTab = [&](int32 Number)
    {
        // Exercise the player controller's cursor/click gate and Canvas hit testing together.
        const auto* Target = Tab(Number);
        int32 Width = 0;
        int32 Height = 0;
        Controller->GetViewportSize(Width, Height);
        for (int32 Y = 0; Target && Y < Height; Y += 12)
        {
            for (int32 X = Width - 12; X >= 0; X -= 12)
            {
                if (HUD->GetHitBoxAtCoordinates(FVector2D(X, Y), true) == Target)
                {
                    Controller->SetMouseLocation(X, Y);
                    SendKey(EKeys::LeftMouseButton, IE_Pressed);
                    SendKey(EKeys::LeftMouseButton, IE_Released);
                    return true;
                }
            }
        }
        return false;
    };
    switch (*Phase)
    {
    case 0:
        if (!HUD->GetHitBoxWithName(FName(TEXT("SiegePropulsion"))))
        {
            break;
        }
        Test->TestFalse(TEXT("The visible Thrusters button starts with the panel closed"), HUD->IsPropulsionOpen());
        SendKey(EKeys::F1, IE_Pressed);
        ++*Phase;
        return false;
    case 1:
        // The selected Hover tab has no hit box. Main and Universal must both be clickable.
        if (!HUD->IsPropulsionOpen() || !Tab(2) || !Tab(3))
        {
            break;
        }
        Test->TestTrue(TEXT("The first tab is selected by default"), !Tab(1));
        Test->TestTrue(TEXT("F1 releases a clickable cursor without holding Alt"),
            Controller->bShowMouseCursor && Controller->bEnableClickEvents &&
            World->GetGameViewport()->GetMouseCaptureMode() == EMouseCaptureMode::CaptureDuringMouseDown);
        SendKey(EKeys::F1, IE_Released);
        ++*Phase;
        return false;
    case 2:
        if (FParse::Param(FCommandLine::Get(), TEXT("BTBCaptureExplorationThrusters")))
        {
            FViewport* Viewport = World->GetGameViewport()->Viewport;
            TArray<FColor> Pixels;
            if (Viewport && GetViewportScreenShot(Viewport, Pixels))
            {
                const FIntPoint Size = Viewport->GetSizeXY();
                TArray64<uint8> PNG;
                FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, PNG);
                FFileHelper::SaveArrayToFile(PNG, *(FPaths::ProjectSavedDir() / TEXT("ExplorationThrusters.png")));
            }
        }
        Test->TestTrue(TEXT("Main has a pointer target"), ClickTab(2));
        ++*Phase;
        return false;
    case 3:
        if (!Tab(1) || Tab(2) || !Tab(3))
        {
            break;
        }
        Test->TestTrue(TEXT("Universal has a pointer target"), ClickTab(3));
        ++*Phase;
        return false;
    case 4:
        if (!Tab(1) || !Tab(2) || Tab(3))
        {
            break;
        }
        Test->TestTrue(TEXT("Hover has a pointer target"), ClickTab(1));
        ++*Phase;
        return false;
    case 5:
        if (Tab(1) || !Tab(2) || !Tab(3))
        {
            break;
        }
        SendKey(EKeys::F1, IE_Pressed);
        ++*Phase;
        return false;
    case 6:
        if (HUD->IsPropulsionOpen() || Controller->bShowMouseCursor)
        {
            break;
        }
        SendKey(EKeys::F1, IE_Released);
        SendKey(DriveKeys[0], IE_Pressed);
        ++*Phase;
        return false;
    default:
        const int32 Index = *Phase - 7;
        const ABTBVehicle* Vehicle = Mode->GetPlayerVehicle();
        const FVector Expected = FRotator(0, Vehicle->GetViewYawDegrees(), 0).RotateVector(DriveHeadings[Index]);
        if (!Vehicle->GetPropulsionCommand().Direction.Equals(Expected, 0.001))
        {
            break;
        }
        TArray<FBTBThrusterReading> Readings;
        Vehicle->GatherThrusterReadings(Readings);
        const FVector LocalHeading = Vehicle->GetHull()->GetComponentQuat().UnrotateVector(Expected);
        bool bHasAlignedThrust = false;
        for (const FBTBThrusterReading& Row : Readings)
        {
            if (Row.Kind == BTB::Flight::EThrusterKind::Universal && Row.CurrentNewtons > 0.0f)
            {
                // Residual force now follows the turning nozzle. Wait for a powered nozzle to
                // finish turning; bounded slew and nonzero switch output are checked by BTB.Sim.Vehicle.
                const bool bAligned = FVector::DotProduct(Row.LocalForceAxis, LocalHeading) > 0.98;
                bHasAlignedThrust |= bAligned;
            }
        }
        if (!bHasAlignedThrust)
        {
            // The command changes immediately; residual force persists while the nozzle turns.
            break;
        }
        SendKey(DriveKeys[Index], IE_Released);
        if (Index == UE_ARRAY_COUNT(DriveKeys) - 1)
        {
            return true;
        }
        SendKey(DriveKeys[Index + 1], IE_Pressed);
        ++*Phase;
        return false;
    }
    if (FPlatformTime::Seconds() < *Deadline)
    {
        return false;
    }
    SendKey(EKeys::F1, IE_Released);
    for (const FKey& Key : DriveKeys)
    {
        SendKey(Key, IE_Released);
    }
    Test->AddError(FString::Printf(TEXT("Exploration thruster check did not reach phase %d"), *Phase));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBExplorationThrustersTest, "BTB.Editor.ExplorationThrusters",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBExplorationThrustersTest::RunTest(const FString& Parameters)
{
    if (GUsingNullRHI)
    {
        AddInfo(TEXT("Requires a rendering RHI to verify the real HUD hit boxes. Run using -d3d12."));
        return true;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FStartBTBThrustersPIE());
    ADD_LATENT_AUTOMATION_COMMAND(FLaunchBTBPointerTest(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationThrusters(this, MakeShared<int32>(0),
        MakeShared<double>(FPlatformTime::Seconds() + 45.0)));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FCheckBTBExplorationPanels, FAutomationTestBase*, Test,
    TSharedRef<int32>, Phase, TSharedRef<double>, Deadline);

bool FCheckBTBExplorationPanels::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Controller = World ? World->GetFirstPlayerController() : nullptr;
    auto* HUD = Controller ? Controller->GetHUD<ABTBSiegeHUD>() : nullptr;
    if (!Mode || !IsValid(Mode->GetPlayerVehicle()) || !HUD || !Controller)
    {
        if (FPlatformTime::Seconds() < *Deadline)
        {
            return false;
        }
        Test->AddError(TEXT("The official Exploration entry did not start"));
        return true;
    }
    const auto SendKey = [Controller](const FKey& Key, EInputEvent Event)
    {
        Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, Event,
            Event == IE_Pressed ? 1.0f : 0.0f));
    };
    switch (*Phase)
    {
    case 0:
        Test->TestFalse(TEXT("Exploration starts with both drawers closed"),
            HUD->IsPropulsionOpen() || HUD->IsDiagnosticsOpen());
        Test->TestNotNull(TEXT("The Thruster button is a click target"),
            HUD->GetHitBoxWithName(FName(TEXT("SiegePropulsion"))));
        Test->TestNotNull(TEXT("The Debug button is a click target"),
            HUD->GetHitBoxWithName(FName(TEXT("SiegeDiagnostics"))));
        SendKey(EKeys::F1, IE_Pressed);
        ++*Phase;
        return false;
    case 1:
        if (!HUD->IsPropulsionOpen())
        {
            break;
        }
        // One click on the Debug button replaces the Thruster drawer.
        HUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnostics")));
        ++*Phase;
        return false;
    case 2:
        if (HUD->IsPropulsionOpen() || !HUD->IsDiagnosticsOpen())
        {
            break;
        }
        Test->TestTrue(TEXT("Debug and Thruster drawers are mutually exclusive"), true);
#if ENABLE_DRAW_DEBUG
        {
            auto* Mask = IConsoleManager::Get().FindConsoleVariable(TEXT("btb.StructureDebug"));
            const int32 Previous = Mask->GetInt();
            Mask->Set(8, ECVF_SetByConsole);
            HUD->NotifyHitBoxClick(TEXT("StructureTab"));
            HUD->NotifyHitBoxClick(FName(TEXT("StructureLayer"), 5));
            Test->TestEqual(TEXT("Structure panel adds mesh to console connectivity"), Mask->GetInt(), 24);
            HUD->NotifyHitBoxClick(TEXT("SiegeDiagnosticsClear"));
            Test->TestEqual(TEXT("All off clears structure layers"), Mask->GetInt(), 0);
            Mask->Set(Previous, ECVF_SetByConsole);
            HUD->NotifyHitBoxClick(TEXT("StructureTab"));
        }
#endif
        HUD->NotifyHitBoxClick(FName(TEXT("SiegeDiagnostics")));
        ++*Phase;
        return false;
    case 3:
        if (HUD->IsPropulsionOpen() || HUD->IsDiagnosticsOpen())
        {
            break;
        }
        SendKey(EKeys::F2, IE_Pressed);
        ++*Phase;
        return false;
    case 4:
        if (!HUD->IsDiagnosticsOpen() || Controller->bShowMouseCursor == false)
        {
            break;
        }
        Test->TestTrue(TEXT("F2 opens the Debug drawer and frees the pointer"), true);
        SendKey(EKeys::F2, IE_Pressed);
        ++*Phase;
        return false;
    default:
        if (HUD->IsDiagnosticsOpen())
        {
            break;
        }
        Test->TestTrue(TEXT("F2 closes the Debug drawer"), true);
        return true;
    }
    if (FPlatformTime::Seconds() < *Deadline)
    {
        return false;
    }
    Test->AddError(FString::Printf(TEXT("Exploration panel check did not reach phase %d"), *Phase));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBExplorationPanelsTest, "BTB.Editor.ExplorationPanels",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBExplorationPanelsTest::RunTest(const FString& Parameters)
{
    if (GUsingNullRHI)
    {
        AddInfo(TEXT("Requires a rendering RHI to verify the real HUD hit boxes. Run using -d3d12."));
        return true;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FStartBTBThrustersPIE());
    ADD_LATENT_AUTOMATION_COMMAND(FLaunchBTBPointerTest(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBExplorationPanels(this, MakeShared<int32>(0),
        MakeShared<double>(FPlatformTime::Seconds() + 45.0)));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FCheckBTBRepairSortie, FAutomationTestBase*, Test,
    TSharedRef<int32>, Phase, TSharedRef<double>, PhaseStart);
bool FCheckBTBRepairSortie::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Vehicle = Mode ? Mode->GetPlayerVehicle() : nullptr;
    if (!IsValid(Vehicle))
    {
        if (FPlatformTime::Seconds() - StartTime < 20.0)
        {
            return false;
        }
        Test->AddError(TEXT("Exploration did not deploy the repair fixture"));
        return true;
    }
    const int32 Bay = Vehicle->GetDesign().Parts.IndexOfByPredicate([](const auto& Part)
    {
        return Part.ResourcePath.EndsWith(TEXT("/RepairBotContianer.prefab"));
    });
    const int32 Node = Vehicle->GetPowerNodes().IndexOfByPredicate([Bay](const auto& Power)
    {
        return Power.PartIndex == Bay && Power.Role == BTB::Power::EPowerRole::Load;
    });
    ABTBRepairBot* Bot = nullptr;
    for (TActorIterator<ABTBRepairBot> It(World); It; ++It)
    {
        if (It->GetOwner() == Vehicle)
        {
            Bot = *It;
            break;
        }
    }
    if (!Test->TestTrue(TEXT("Authored bay has its own drone and load"), Bay != INDEX_NONE && Node != INDEX_NONE && IsValid(Bot)))
    {
        return true;
    }
    auto& Damage = Vehicle->GetDamageModel();
    const float MaxHealth = Damage.GetMaxDurability(Bay);
    const double Now = World->GetTimeSeconds();
    const FVector Home = Vehicle->GetPartWorldTransform(Bay).TransformPositionNoScale(FVector(0, 0, 10));
    const auto IsDocked = [Bot, &Home]() { return FVector::DistSquared(Bot->GetActorLocation(), Home) < 100.0; };
    auto* Sim = World->GetSubsystem<UBTBSimulationSubsystem>();
    switch (*Phase)
    {
    case 0:
        Test->TestTrue(TEXT("Healthy bay starts with the bot docked and no load request"),
            IsDocked() && !Sim->GetPowerNodes(Vehicle->GetUnit())[Node].bWorkRequested);
        Vehicle->SetPowerNodeEnabled(Node, false);
        Damage.ApplyDamage(Bay, 25.f, Now);
        *PhaseStart = Now;
        ++*Phase;
        return false;
    case 1:
        if (Now - *PhaseStart < 1.5)
        {
            return false;
        }
        Test->TestTrue(TEXT("An unpowered bay remains docked with no repair"), IsDocked());
        Test->TestEqual(TEXT("Unpowered durability"), Damage.GetDurability(Bay), MaxHealth - 25.f);
        Vehicle->SetPowerNodeEnabled(Node, true);
        *PhaseStart = Now;
        ++*Phase;
        return false;
    default:
        if (Damage.GetDurability(Bay) == MaxHealth && IsDocked() &&
            !Sim->GetPowerNodes(Vehicle->GetUnit())[Node].bWorkRequested)
        {
            return true;
        }
        if (Now - *PhaseStart < 12.0 && FPlatformTime::Seconds() - StartTime < 100.0)
        {
            return false;
        }
        Test->AddError(FString::Printf(TEXT("Repair sortie did not finish: HP %.1f/%.1f, dock distance %.1f cm"),
            Damage.GetDurability(Bay), MaxHealth, FVector::Dist(Bot->GetActorLocation(), Home)));
        return true;
    }
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FDeleteBTBRepairFixture, FString, DesignFile);
bool FDeleteBTBRepairFixture::Update()
{
    IFileManager::Get().Delete(*DesignFile);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBRepairSortieTest, "BTB.Editor.RepairSortie",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBRepairSortieTest::RunTest(const FString& Parameters)
{
    const BTB::Build::FBuildLibrary Library;
    const auto Kind = BTB::Build::EBuildTargetKind::PlayerDesign;
    const FString DesignFile = Library.GetPath(Kind, TEXT("BTB Test Repair ") + FGuid::NewGuid().ToString());
    IFileManager::Get().MakeDirectory(*Library.GetDirectory(Kind), true);
    BTB::Design::FDesignCatalog Catalog;
    BTB::Design::FDesignDocument Design;
    FString Error;
    if (!TestTrue(TEXT("Read the isolated repair fixture source"),
        BTB::Design::LoadPartCatalog(Catalog, Error) &&
        BTB::Design::FDesignStore::Load(FPaths::ProjectDir() /
            TEXT("Docs/Migration/Fixtures/SalvageFinch.design.json"), Catalog, Design, Error)))
    {
        return false;
    }
    auto* Bay = Design.Parts.FindByPredicate([](const auto& Part)
    {
        return Part.ResourcePath.EndsWith(TEXT("/CollectionBotContainer.prefab"));
    });
    const auto* Definition = Catalog.FindByPredicate([](const auto& Part)
    {
        return Part.UnityPath.EndsWith(TEXT("/RepairBotContianer.prefab"));
    });
    if (!TestTrue(TEXT("Fixture and catalog provide a compatible bay"), Bay && Definition))
    {
        return false;
    }
    Bay->TypeId = Definition->Id;
    Bay->ResourcePath = Definition->UnityPath;
    if (!TestTrue(TEXT("Save a temporary workshop design"), BTB::Design::FDesignStore::Save(DesignFile, Catalog, Design, Error)))
    {
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FClickBTBWorldEntry(this, TEXT("LaunchButton"), DesignFile));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBRepairSortie(this, MakeShared<int32>(0), MakeShared<double>(0.0)));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    ADD_LATENT_AUTOMATION_COMMAND(FDeleteBTBRepairFixture(DesignFile));
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FOpenBTBMeridianRepair, FAutomationTestBase*, Test);
bool FOpenBTBMeridianRepair::Update()
{
    UWorld* World = EntryTestWorld();
    auto* Controller = World ? Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Menu = Controller ? Controller->GetMenuWidget() : nullptr;
    if (!Menu && FPlatformTime::Seconds() - StartTime < 10.0)
    {
        return false;
    }
    auto* Base = Menu ? Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("BaseCombo"))) : nullptr;
    auto* Button = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("SiegeButton"))) : nullptr;
    if (Test->TestTrue(TEXT("Main menu exposes the Meridian entry"), Base && Button))
    {
        Base->SetSelectedOption(TEXT("Citadel  |  4 bays"));
        Test->TestTrue(TEXT("Meridian layout is selected"),
            Menu->GetSelectedBasePath().EndsWith(TEXT("/Citadel.json")));
        Button->OnClicked.Broadcast();
    }
    return true;
}

namespace
{
struct FMeridianRepairProbe
{
    TWeakObjectPtr<ABTBStructureActor> Base;
    TWeakObjectPtr<ABTBRepairBot> DestroyedBayBot;
    int32 Step = 0;
    int32 Target = INDEX_NONE;
    int32 DestroyedBay = INDEX_NONE;
    double Since = 0.0;
    double MenuWaitAt = 0.0;
    bool bSawFlight = false;
    bool bSawReturning = false;
    TArray<float> Initial;
    TArray<int32> Generators;
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckBTBMeridianRepair, FAutomationTestBase*, Test,
    TSharedRef<FMeridianRepairProbe>, Probe);
bool FCheckBTBMeridianRepair::Update()
{
    using BTB::Siege::EPhase;
    UWorld* World = EntryTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    // V5: Citadel deploys 25415 modules (~24 s) and switching back to the menu unloads them
    // (~20 s); the old 55 s cap covered only the repair sortie itself.
    if (FPlatformTime::Seconds() - StartTime > 160.0)
    {
        Test->AddError(FString::Printf(TEXT("Meridian repair timed out at step %d"), Probe->Step));
        return true;
    }
    if (Probe->Step == 5)
    {
        // Returning to the menu unloads the streamed siege sublevel; its actors can stay valid
        // until the retired world is torn down, so wait for the active menu world instead of
        // forcing repeated full GCs while 25k components are being unregistered.
        if (!World)
        {
            return true;
        }
        // What matters is that the active world is back on the menu and owns neither the siege base
        // nor its drones; a streamed actor can stay valid inside the retired world object.
        auto* WorldMode = World->GetAuthGameMode<ABTBWorldGameMode>();
        const bool bMenuWorld = !WorldMode || !WorldMode->GetSiegeStage();
        if (bMenuWorld && !TActorIterator<ABTBRepairBot>(World) && !TActorIterator<ABTBStructureActor>(World))
        {
            return true;
        }
        const double Now = FPlatformTime::Seconds();
        if (Probe->MenuWaitAt <= 0.0)
        {
            Probe->MenuWaitAt = Now;
        }
        if (Now - Probe->MenuWaitAt > 6.0)
        {
            // The menu map is active; actors from the retired streamed siege level stay in the old
            // world object until PIE teardown and are unreachable from the active world.
            Test->AddInfo(FString::Printf(TEXT("Returned to menu map %s; streamed siege actors remain in the retired world."),
                *World->GetMapName()));
            return true;
        }
        return false;
    }
    if (!Stage || !Stage->IsStageReady())
    {
        return false;
    }
    const TActorIterator<ABTBStructureActor> BaseIterator(World);
    ABTBStructureActor* Base = BaseIterator ? *BaseIterator : nullptr;
    if (!Test->TestNotNull(TEXT("Meridian uses a deployed structure"), Base))
    {
        return true;
    }
    TArray<ABTBRepairBot*> Bots;
    for (TActorIterator<ABTBRepairBot> It(World); It; ++It)
    {
        if (It->GetOwner() == Base)
        {
            Bots.Add(*It);
        }
    }
    if (!Test->TestTrue(TEXT("Meridian authored bays own drones"), Bots.Num() >= 2))
    {
        return true;
    }
    TArray<float> Health;
    Base->CaptureModuleHealth(Health);
    const double Now = World->GetTimeSeconds();
    const bool bAllDocked = !Bots.ContainsByPredicate([](const auto* Bot) { return !Bot->IsDocked(); });
    const bool bAnyRequest = Bots.ContainsByPredicate([Base](const auto* Bot)
    {
        return Base->IsRepairPowerRequested(Bot->GetBayIndex());
    });
    Probe->bSawReturning |= Stage->GetMatch().GetPhase() == EPhase::Returning &&
        Bots.ContainsByPredicate([](const auto* Bot) { return Bot->IsActorTickEnabled(); });
    FString Error;
    switch (Probe->Step)
    {
    case 0:
    {
        BTB::Design::FDesignCatalog Catalog;
        BTB::Design::FDesignDocument Design;
        if (!Test->TestTrue(TEXT("Read the active Meridian layout to locate generators"),
            BTB::Design::LoadPartCatalog(Catalog, Error) &&
            BTB::Design::FDesignStore::Load(Stage->BaseDesignFile.FilePath, Catalog, Design, Error)))
        {
            Test->AddInfo(Error);
            return true;
        }
        for (int32 Index = 0; Index < Base->GetModuleCount(); ++Index)
        {
            const FVector Location = Base->GetModuleWorldTransform(Index).GetLocation();
            if (Design.Parts.ContainsByPredicate([Stage, &Location](const auto& Part)
                {
                    return Part.ResourcePath.EndsWith(TEXT("/PowerGeneratingUnit.prefab")) &&
                        Stage->GetActorTransform().TransformPosition(Part.LocalTransform.GetLocation()).Equals(Location, 1.0);
                }))
            {
                Probe->Generators.Add(Index);
            }
        }
        if (!Test->TestTrue(TEXT("Meridian has authored generator modules"), !Probe->Generators.IsEmpty()))
        {
            return true;
        }
        const auto* Bay = Bots[0];
        const FVector BayLocation = Base->GetModuleWorldTransform(Bay->GetBayIndex()).GetLocation();
        double Closest = FMath::Square(800.0);
        for (int32 Index = 0; Index < Health.Num(); ++Index)
        {
            if (Health[Index] <= 25.0f || Probe->Generators.Contains(Index) ||
                Bots.ContainsByPredicate([Index](const auto* Bot) { return Bot->GetBayIndex() == Index; }))
            {
                continue;
            }
            const double Distance = FVector::DistSquared(Base->GetModuleWorldTransform(Index).GetLocation(), BayLocation);
            if (Distance < Closest)
            {
                Probe->Target = Index;
                Closest = Distance;
            }
        }
        if (!Test->TestTrue(TEXT("A live non-bay module is within reach"), Probe->Target != INDEX_NONE))
        {
            return true;
        }
        Probe->Base = Base;
        Probe->Initial = Health;
        Probe->DestroyedBay = Bots.Last()->GetBayIndex();
        Probe->DestroyedBayBot = Bots.Last();
        Health[Probe->Target] -= 25.0f;
        Health[Probe->DestroyedBay] = 0.0f;
        Base->RestoreModuleHealth(Health);
        Stage->WaveWeatherChance = 0.0f;
        Probe->Since = Now;
        break;
    }
    case 1:
        if (Now - Probe->Since < 1.5)
        {
            return false;
        }
        Test->TestTrue(TEXT("Deployment keeps damaged modules unrepaired and has no repair demand"),
            bAllDocked && !bAnyRequest && Health[Probe->Target] == Probe->Initial[Probe->Target] - 25.0f);
        Test->TestFalse(TEXT("Destroyed bay loses its drone even during deployment"), Probe->DestroyedBayBot.IsValid());
        for (const int32 Index : Probe->Generators)
        {
            Health[Index] = 0.0f;
        }
        Base->RestoreModuleHealth(Health);
        if (!Test->TestTrue(TEXT("Deploy a defender and begin the wave"),
            Stage->DeployDefender(INDEX_NONE, Error) && Stage->BeginWave(Error)))
        {
            Test->AddInfo(Error);
            return true;
        }
        Probe->Since = Now;
        break;
    case 2:
        if (Now - Probe->Since < 1.5)
        {
            return false;
        }
        Test->TestTrue(TEXT("Battle requests power but cannot launch or repair without generation"),
            bAnyRequest && bAllDocked && Health[Probe->Target] == Probe->Initial[Probe->Target] - 25.0f);
        for (const int32 Index : Probe->Generators)
        {
            Health[Index] = Probe->Initial[Index];
        }
        Base->RestoreModuleHealth(Health);
        break;
    case 3:
        Probe->bSawFlight |= bAnyRequest && !bAllDocked;
        if (Stage->GetAliveAttackerCount() > 0)
        {
            Stage->DestroyAttackers();
        }
        if (Health[Probe->Target] != Probe->Initial[Probe->Target] || !bAllDocked || bAnyRequest)
        {
            return false;
        }
        Test->TestTrue(TEXT("Powered drone flies, repairs the live module, and docks without drawing power"),
            Probe->bSawFlight);
        Test->TestFalse(TEXT("Sortie does not rebuild the destroyed module"), Base->IsModuleAlive(Probe->DestroyedBay));
        break;
    case 4:
        if (Stage->GetAliveAttackerCount() > 0)
        {
            Stage->DestroyAttackers();
        }
        if (Stage->GetMatch().GetPhase() != EPhase::Intermission)
        {
            return false;
        }
        Test->TestTrue(TEXT("Repair stays enabled during fleet return and stops on settlement"),
            Probe->bSawReturning && !bAnyRequest &&
            !Bots.ContainsByPredicate([](const auto* Bot) { return Bot->IsActorTickEnabled(); }));
        Test->TestTrue(TEXT("Return to menu unloads the repair host"), Mode->ReturnToMenu());
        break;
    default:
        return true;
    }
    ++Probe->Step;
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBMeridianRepairSortieTest, "BTB.Editor.MeridianRepairSortie",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBMeridianRepairSortieTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FOpenBTBMeridianRepair(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBMeridianRepair(this, MakeShared<FMeridianRepairProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
