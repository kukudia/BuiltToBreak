// PIE regression for the saved Workshop map and the production main menu button.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildPlayerController.h"
#include "Build/BTBBuildStage.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBFlightInput.h"
#include "Gameplay/Input/BTBInputProfile.h"
#include "Build/BTBWorkshopPawn.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Slate/SceneViewport.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/AutomationCommon.h"
#include "UI/BTBBuildWidget.h"
#include "UI/BTBBuildEntryButton.h"
#include "UI/BTBMainMenuWidget.h"
#include "UI/Settings/BTBSettingsWidget.h"

namespace
{
UWorld* WorkshopTestWorld()
{
    FWorldContext* Context = GEditor->GetPIEWorldContext();
    return Context ? Context->World() : nullptr;
}

UBTBBuildEntryButton* FindEntry(UBTBBuildWidget& Widget, const FString& Prefix)
{
    TArray<UWidget*> Widgets;
    Widget.WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Candidate : Widgets)
    {
        if (auto* Entry = Cast<UBTBBuildEntryButton>(Candidate); Entry && Entry->GetName().StartsWith(Prefix))
        {
            return Entry;
        }
    }
    return nullptr;
}
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FClickWorkshopMenu, FAutomationTestBase*, Test);
bool FClickWorkshopMenu::Update()
{
    UWorld* World = WorkshopTestWorld();
    ABTBPlayablePlayerController* Controller = World ?
        Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController()) : nullptr;
    UBTBMainMenuWidget* Menu = Controller ? Controller->GetMenuWidget() : nullptr;
    UButton* Button = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("WorkshopButton"))) : nullptr;
    if (!Button && FPlatformTime::Seconds() - StartTime < 8.0)
    {
        return false;
    }
    if (Test->TestNotNull(TEXT("Main menu built the Workshop button"), Button))
    {
        Button->OnClicked.Broadcast();
    }
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckWorkshopWorld, FAutomationTestBase*, Test);
bool FCheckWorkshopWorld::Update()
{
    UWorld* World = WorkshopTestWorld();
    ABTBBuildGameMode* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
    ABTBBuildPlayerController* Controller = World ?
        Cast<ABTBBuildPlayerController>(World->GetFirstPlayerController()) : nullptr;
    UBTBBuildWidget* Widget = Controller ? Controller->GetBuildWidget() : nullptr;
    UGameViewportClient* ViewportClient = World ? World->GetGameViewport() : nullptr;
    auto* Viewport = ViewportClient ? ViewportClient->GetGameViewport() : nullptr;
    // Offscreen CI has no desktop mouse routing. An interactive PIE run still exercises Slate.
    const bool bHeadlessInput = FParse::Param(FCommandLine::Get(), TEXT("nullrhi")) ||
        FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen"));
    const bool bViewportReady = Viewport && (bHeadlessInput ||
        (Viewport->GetSizeXY() != FIntPoint::ZeroValue && !ViewportClient->IgnoreInput()));
    if ((!Mode || !Widget || !bViewportReady) && FPlatformTime::Seconds() - StartTime < 8.0)
    {
        return false;
    }
    if (Test->TestNotNull(TEXT("PIE resolved the Workshop GameMode"), Mode))
    {
        Test->TestTrue(TEXT("Workshop loaded the catalog and stage"), Mode->IsReady());
        if (Mode->IsReady())
        {
            Test->TestTrue(TEXT("Workshop starts in Select mode"),
                Mode->GetWorkshop()->GetTool() == BTB::Build::EBuildTool::Select);
        }
    }
    if (Test->TestTrue(TEXT("Workshop PIE has a ready viewport for input"), bViewportReady) && Controller && Widget)
    {
        const FGeometry Geometry = Viewport->GetCachedGeometry();
        const FVector2D Point = Geometry.LocalToAbsolute(Geometry.GetLocalSize() * 0.5);
        // The HUD tests the current Slate cursor, not the coordinates in the injected event.
        FSlateApplication& Slate = FSlateApplication::Get();
        const FVector2D PreviousCursor = Slate.GetCursorPos();
        Slate.SetCursorPos(Point);
        ON_SCOPE_EXIT
        {
            Slate.SetCursorPos(PreviousCursor);
        };
        Test->TestFalse(TEXT("Viewport center accepts world input"), Widget->BlocksWorldInput());
        const FPointerEvent Press(0, Point, Point, { EKeys::RightMouseButton }, EKeys::RightMouseButton, 0,
            FModifierKeysState());
        if (bHeadlessInput)
        {
            Controller->InputKey(FInputKeyEventArgs(Viewport, INPUTDEVICEID_NONE, EKeys::RightMouseButton,
                IE_Pressed, 1.0f, false, 0));
        }
        else
        {
            Viewport->OnMouseButtonDown(Geometry, Press);
        }
        Test->TestTrue(TEXT("Right mouse starts the workshop free-look camera"), Controller->IsNavigating());
        Test->TestFalse(TEXT("Right mouse hides the workshop cursor"), Controller->bShowMouseCursor);
        const FPointerEvent Release(0, Point, Point, {}, EKeys::RightMouseButton, 0, FModifierKeysState());
        if (bHeadlessInput)
        {
            Controller->InputKey(FInputKeyEventArgs(Viewport, INPUTDEVICEID_NONE, EKeys::RightMouseButton,
                IE_Released, 0.0f, false, 0));
        }
        else
        {
            Viewport->OnMouseButtonUp(Geometry, Release);
        }
        Test->TestFalse(TEXT("Releasing right mouse stops free look"), Controller->IsNavigating());
        Test->TestTrue(TEXT("Releasing right mouse restores the workshop cursor"), Controller->bShowMouseCursor);
    }
    if (Test->TestNotNull(TEXT("Workshop uses the building HUD"), Widget))
    {
        Test->TestTrue(TEXT("Workshop HUD is shown"), Widget->IsInViewport());
        const UWidget* Library = Widget->GetWidgetFromName(TEXT("BuildLibraryPanel"));
        Test->TestTrue(TEXT("Library stays visible during editing"), Library && Library->IsVisible());
        Widget->Back();
        auto* SettingsAction = FindEntry(*Widget, TEXT("PauseActionSettings"));
        if (Test->TestNotNull(TEXT("Workshop pause offers settings"), SettingsAction))
        {
            SettingsAction->OnClicked.Broadcast();
            TArray<UUserWidget*> Pages;
            UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Pages, UBTBSettingsWidget::StaticClass(), true);
            if (Test->TestEqual(TEXT("Workshop opened one settings page"), Pages.Num(), 1))
            {
                CastChecked<UBTBSettingsWidget>(Pages[0])->CancelChanges();
                const auto* Pause = Widget->GetWidgetFromName(TEXT("WorkshopPause"));
                Test->TestTrue(TEXT("Back returns to the workshop pause panel"), Widget->IsVisible() &&
                    Pause && Pause->IsVisible() && Widget->BlocksWorldInput() && !Pages[0]->IsInViewport());
                Widget->Back();
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWorkshopEntryTest, "BTB.Editor.WorkshopEntry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckWorkshopOutpost, FAutomationTestBase*, Test);
bool FCheckWorkshopOutpost::Update()
{
    using namespace BTB::Build;
    using namespace BTB::Design;
    UWorld* World = WorkshopTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
    auto* Controller = World ? Cast<ABTBBuildPlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Widget = Controller ? Controller->GetBuildWidget() : nullptr;
    if (!Mode || !Mode->IsReady() || !Widget)
    {
        Test->AddError(TEXT("Expected a ready Workshop entered from the production menu."));
        return true;
    }
    auto& Workshop = *Mode->GetWorkshop();
    auto& Library = Workshop.GetLibrary();
    const FString PreviousRoot = Library.GetRootDirectory();
    const FString Root = FPaths::ProjectSavedDir() / TEXT("BTB/Tests/WorkshopOutpost") /
        FGuid::NewGuid().ToString(EGuidFormats::Digits);
    Library.SetRootDirectory(Root);
    ON_SCOPE_EXIT
    {
        Library.SetRootDirectory(PreviousRoot);
        IFileManager::Get().DeleteDirectory(*Root, false, true);
    };
    const auto& Catalog = Workshop.GetCatalog();
    const auto* Cockpit = Catalog.FindByPredicate([](const auto& Part) { return Part.bCockpit; });
    const auto* Armor = Catalog.FindByPredicate([](const auto& Part)
    {
        return !Part.bCockpit && !Part.bTurret && !Part.bHangar;
    });
    FString Error;
    if (!Test->TestTrue(TEXT("Catalog contains cockpit and building parts"), Cockpit && Armor))
    {
        return true;
    }
    FDesignDocument Building;
    Building.Parts.AddDefaulted();
    Building.Parts[0].Id = TEXT("Wall");
    Building.Parts[0].TypeId = Armor->Id;
    Building.Parts[0].LocalTransform.SetScale3D(FVector(Armor->GridSizeCells));
    FDesignDocument Enemy;
    Enemy.Parts.AddDefaulted();
    Enemy.Parts[0].Id = TEXT("Cab");
    Enemy.Parts[0].TypeId = Cockpit->Id;
    Enemy.Parts[0].LocalTransform.SetScale3D(FVector(Cockpit->GridSizeCells));
    if (!Test->TestTrue(TEXT("Write isolated building and enemy library entries"),
        Library.Save(EBuildTargetKind::BuildingDesign, TEXT("Site"), Catalog, Building, Error) &&
        Library.Save(EBuildTargetKind::EnemyDesign, TEXT("Guard"), Catalog, Enemy, Error)))
    {
        Test->AddError(Error);
        return true;
    }
    Widget->OnIntent.Broadcast(TEXT("TargetKind"), FString(), static_cast<int32>(EBuildTargetKind::BuildingDesign));
    auto* Open = FindEntry(*Widget, TEXT("OpenOutpost"));
    auto* Apply = FindEntry(*Widget, TEXT("OutpostApply"));
    auto* Toggle = FindEntry(*Widget, TEXT("OutpostToggle"));
    auto* Panel = Widget->GetWidgetFromName(TEXT("OutpostPanel"));
    auto* EnemySelection = Cast<UComboBoxString>(Widget->GetWidgetFromName(TEXT("OutpostEnemy")));
    auto* Defender = Cast<UComboBoxString>(Widget->GetWidgetFromName(TEXT("OutpostDefender")));
    if (!Test->TestTrue(TEXT("Building Workshop exposes the complete outpost panel"),
        Open && Open->IsVisible() && Apply && Toggle && Panel && EnemySelection && Defender))
    {
        return true;
    }
    Open->OnEntryClicked.Broadcast(TEXT("OpenOutpost"));
    Test->TestTrue(TEXT("Outpost panel opens and blocks build input"), Panel->IsVisible() && Widget->BlocksWorldInput());
    EnemySelection->SetSelectedOption(TEXT("Guard"));
    const auto SetField = [Widget](int32 Index, const TCHAR* Text)
    {
        auto* Field = CastChecked<UEditableTextBox>(Widget->GetWidgetFromName(
            FName(*FString::Printf(TEXT("OutpostField%d"), Index))));
        Field->SetText(FText::FromString(Text));
    };
    SetField(0, TEXT("2.5"));
    SetField(1, TEXT("-4"));
    SetField(2, TEXT("3"));
    SetField(3, TEXT("65"));
    SetField(4, TEXT("155"));
    Apply->OnEntryClicked.Broadcast(TEXT("OutpostApply"));
    const FString Path = Workshop.GetCurrentPath();
    FDesignDocument Saved;
    if (!Test->TestTrue(TEXT("Panel saves one enabled defender"),
        FDesignStore::Load(Path, Catalog, Saved, Error) && Saved.bOutpost && Saved.Outpost.IsSet() &&
        Saved.Outpost->Defenders.Num() == 1))
    {
        Test->AddError(Error + TEXT(" | ") + Widget->GetToastLabel());
        return true;
    }
    const auto& Guard = Saved.Outpost->Defenders[0];
    Test->TestTrue(TEXT("Deployment and range round trip from the actual fields"),
        Guard.DeploymentCm.Equals(FVector(250, -400, 300)) && Guard.YawDegrees == 65 &&
        Saved.Outpost->ActivationDistanceCm == 15500);
    Test->TestEqual(TEXT("Embedded snapshot has the original cockpit"), Guard.Parts[0].TypeId, Cockpit->Id);
    FString Before;
    FFileHelper::LoadFileToString(Before, *Path);
    Defender->SetSelectedIndex(1);
    SetField(2, TEXT("0.5"));
    Apply->OnEntryClicked.Broadcast(TEXT("OutpostApply"));
    FString After;
    FFileHelper::LoadFileToString(After, *Path);
    Test->TestEqual(TEXT("Invalid deployment does not replace the file"), After, Before);
    Test->TestTrue(TEXT("Invalid deployment is explained"), Widget->GetToastLabel().Contains(TEXT("deployment")));

    Toggle->OnEntryClicked.Broadcast(TEXT("OutpostToggle"));
    Widget->Back();
    Test->TestTrue(TEXT("Disabled garrison is still editable after reload"), Workshop.ReloadTarget(Error) &&
        !Workshop.GetSession().IsOutpostEnabled() && Workshop.GetSession().GetOutpost().IsSet());
    return true;
}

struct FWorkshopInputProbe
{
    int32 Step = 0;
    double NextAt = 0;
    FVector Position = FVector::ZeroVector;
    FVector2D Cursor = FVector2D::ZeroVector;
};

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckWorkshopInput, FAutomationTestBase*, Test,
    TSharedRef<FWorkshopInputProbe>, Probe);
bool FCheckWorkshopInput::Update()
{
    UWorld* World = WorkshopTestWorld();
    auto* Controller = World ? Cast<ABTBBuildPlayerController>(World->GetFirstPlayerController()) : nullptr;
    APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
    if (!Controller || !Pawn)
    {
        Test->AddError(TEXT("Workshop input probe lost its player"));
        return true;
    }
    const double Now = FPlatformTime::Seconds();
    if (Now < Probe->NextAt)
    {
        return false;
    }
    const auto Key = [Controller](FKey Key, bool bDown)
    {
        Controller->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Key,
            bDown ? IE_Pressed : IE_Released, bDown ? 1.0f : 0.0f, false, 0));
    };
    switch (Probe->Step++)
    {
    case 0:
    {
        auto* Mode = World->GetAuthGameMode<ABTBBuildGameMode>();
        Mode->GetStage()->FinishDesignReveal();
        Test->TestNotNull(TEXT("Workshop uses its own camera pawn"), Cast<ABTBWorkshopPawn>(Pawn));
        auto* Viewport = World->GetGameViewport()->GetGameViewport();
        const FGeometry Geometry = Viewport->GetCachedGeometry();
        Probe->Cursor = FSlateApplication::Get().GetCursorPos();
        FSlateApplication::Get().SetCursorPos(Geometry.LocalToAbsolute(Geometry.GetLocalSize() * 0.5));
        auto* Widget = Controller->GetBuildWidget();
        auto* Toggle = FindEntry(*Widget, TEXT("ToggleDebugPanel"));
        Test->TestNotNull(TEXT("Workshop exposes Debug options"), Toggle);
        if (Toggle)
        {
            Toggle->OnEntryClicked.Broadcast(TEXT("ToggleDebugPanel"));
        }
        for (int32 Index = 0; Index < static_cast<int32>(EBTBWorkshopDiagnostic::Count); ++Index)
        {
            const FString Payload = FString::Printf(TEXT("Diagnostic%d"), Index);
            auto* Button = FindEntry(*Widget, Payload);
            if (Test->TestNotNull(TEXT("Each non-flight diagnostic has a real button"), Button))
            {
                Button->OnEntryClicked.Broadcast(Payload);
                Test->TestTrue(TEXT("Diagnostic UI enables the stage overlay"), Mode->GetStage()->IsDiagnosticEnabled(Index));
            }
        }
        Mode->GetStage()->Tick(0.01f);
        Test->TestTrue(TEXT("Production graph and power rules resolve the workshop preview"),
            Mode->GetStage()->GetDiagnosticError().IsEmpty());
        Probe->Position = Pawn->GetActorLocation();
        Key(EKeys::W, true);
        break;
    }
    case 1:
        Test->TestTrue(TEXT("W without RMB never moves the camera"), Pawn->GetActorLocation().Equals(Probe->Position, 0.1));
        Key(EKeys::W, false);
        Key(EKeys::RightMouseButton, true);
        Test->TestTrue(TEXT("RMB enters navigation"), Controller->IsNavigating());
        Key(EKeys::Q, true);
        Probe->Position = Pawn->GetActorLocation();
        break;
    case 2:
        Test->TestTrue(TEXT("Q raises the camera in world space"), Pawn->GetActorLocation().Z > Probe->Position.Z + 1);
        Test->TestTrue(TEXT("The same action raises a gameplay ship"), ReadBTBFlightInput(*Controller).HasButton(BTB::Input::EInputButton::LiftUp));
        Key(EKeys::E, true);
        break;
    case 3:
        Test->TestTrue(TEXT("Opposite lift keys cancel"), FMath::IsNearlyZero(UBTBInputProfile::ReadMovement(*Controller).Z));
        Key(EKeys::Q, false);
        Probe->Position = Pawn->GetActorLocation();
        break;
    case 4:
        Test->TestTrue(TEXT("E lowers the camera in world space"), Pawn->GetActorLocation().Z < Probe->Position.Z - 1);
        Key(EKeys::RightMouseButton, false);
        Probe->Position = Pawn->GetActorLocation();
        break;
    case 5:
        Test->TestTrue(TEXT("Releasing RMB stops translation while E remains held"), Pawn->GetActorLocation().Equals(Probe->Position, 0.1));
        Key(EKeys::E, false);
        Key(EKeys::Up, true);
        break;
    case 6:
        Test->TestTrue(TEXT("Arrow keys without RMB cannot move the camera"), Pawn->GetActorLocation().Equals(Probe->Position, 0.1));
        Key(EKeys::RightMouseButton, true);
        break;
    default:
        Test->TestTrue(TEXT("Arrow keys navigate with RMB held"), !Pawn->GetActorLocation().Equals(Probe->Position, 1));
        Key(EKeys::Up, false);
        Key(EKeys::RightMouseButton, false);
        Controller->FlushPressedKeys();
        FSlateApplication::Get().SetCursorPos(Probe->Cursor);
        return true;
    }
    Probe->NextAt = Now + 0.2;
    return false;
}

bool FBTBWorkshopEntryTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_BuildWorkshop")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckWorkshopWorld(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckWorkshopInput(this, MakeShared<FWorkshopInputProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FClickWorkshopMenu(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckWorkshopWorld(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckWorkshopOutpost(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckWorkshopLoadOrbit, FAutomationTestBase*, Test);
bool FCheckWorkshopLoadOrbit::Update()
{
    using namespace BTB::Build;
    using namespace BTB::Design;
    UWorld* World = WorkshopTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
    auto* Controller = World ? Cast<ABTBBuildPlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Widget = Controller ? Controller->GetBuildWidget() : nullptr;
    ABTBBuildStage* Stage = Mode ? Mode->GetStage() : nullptr;
    if (!Test->TestTrue(TEXT("The official Workshop owns the pawn, widget and stage"),
        Mode && Mode->IsReady() && Widget && Controller->GetPawn() && Stage))
    {
        return true;
    }
    auto& Workshop = *Mode->GetWorkshop();
    auto& Library = Workshop.GetLibrary();
    const FString PreviousRoot = Library.GetRootDirectory();
    const FString Root = FPaths::ProjectSavedDir() / TEXT("BTB/Tests/WorkshopOrbit") / FGuid::NewGuid().ToString();
    Library.SetRootDirectory(Root);
    ON_SCOPE_EXIT
    {
        Library.SetRootDirectory(PreviousRoot);
        IFileManager::Get().DeleteDirectory(*Root, false, true);
    };
    const auto Kind = Workshop.GetTargetKind();
    const FString Name = TEXT("Orbit Finch");
    FDesignDocument Design;
    FString Error;
    if (!Test->TestTrue(TEXT("Write a private copy of the 95-part fixture"),
        FDesignStore::Load(FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json"),
            Workshop.GetCatalog(), Design, Error) &&
        Library.Save(Kind, Name, Workshop.GetCatalog(), Design, Error)))
    {
        Test->AddError(Error);
        return true;
    }

    auto* PartList = Cast<UScrollBox>(Widget->GetWidgetFromName(TEXT("BuildPartList")));
    auto* Category = FindEntry(*Widget, TEXT("PartCategory"));
    if (Test->TestTrue(TEXT("The Workshop offers categories and a part list"), PartList && Category))
    {
        const int32 AllCount = PartList->GetChildrenCount();
        Category->OnEntryClicked.Broadcast(TEXT("4"));
        Test->TestEqual(TEXT("Combat shows the three turret parts"), PartList->GetChildrenCount(), 3);
        Category->OnEntryClicked.Broadcast(TEXT("0"));
        Test->TestEqual(TEXT("All restores the full palette"), PartList->GetChildrenCount(), AllCount);
    }

    Test->TestNull(TEXT("No Library toggle"), FindEntry(*Widget, TEXT("TopSave")));
    Widget->RefreshLibrary(); // Fixture was written directly, outside the workshop session.
    auto* Row = FindEntry(*Widget, TEXT("DesignEntry"));

    if (!Test->TestTrue(TEXT("The actual library offers a directly openable row"), Row != nullptr))
    {
        return true;
    }
    Row->OnEntryHovered.Broadcast(Name);
    Test->TestFalse(TEXT("Hover only previews without opening"), Stage->IsRevealingDesign());
    Row->OnEntryClicked.Broadcast(Name);
    const UWidget* Panel = Widget->GetWidgetFromName(TEXT("BuildLibraryPanel"));
    Test->TestTrue(TEXT("Library remains visible after opening"), Panel && Panel->IsVisible());
    Test->TestTrue(TEXT("Opening the validated construct starts with one rendered part"),
        Stage->IsRevealingDesign() && Stage->GetRenderedBlockCount() == 1 &&
        Workshop.GetSession().GetBlockCount() == 95);
    Test->TestTrue(TEXT("The HUD reports the rendered count during load"),
        Widget->GetStatsLabel().StartsWith(TEXT("LOADING   BLOCKS 1 / 95")) &&
        Widget->GetStatsLabel().Contains(TEXT("POWER")) &&
        Stage->GetRenderedGeneratorOutput() < Workshop.GetStats().GeneratorOutput);
    const double InitialMass = Stage->GetRenderedMassKg();
    APawn* Pawn = Controller->GetPawn();
    const FVector Start = Pawn->GetActorLocation();
    Controller->PlayerTick(0.5f);
    Test->TestTrue(TEXT("The orbit moves while only part of the validated construct is visible"),
        !Pawn->GetActorLocation().Equals(Start, 1.0) && Stage->GetRenderedBlockCount() > 1 &&
        Stage->GetRenderedBlockCount() < 95);
    Test->TestTrue(TEXT("The loading count and accumulated mass grow as parts appear"),
        Widget->GetStatsLabel().StartsWith(FString::Printf(TEXT("LOADING   BLOCKS %d / 95"),
            Stage->GetRenderedBlockCount())) && Stage->GetRenderedMassKg() > InitialMass &&
            Stage->GetRenderedMassKg() < Workshop.GetStats().MassKg);
    Controller->PlayerTick(12.0f);
    Test->TestTrue(TEXT("The completed reveal keeps all 95 parts and releases the camera"),
        !Stage->IsRevealingDesign() && Stage->GetRenderedBlockCount() == 95);
    Test->TestTrue(TEXT("Completion restores the full construct statistics"),
        Widget->GetStatsLabel().StartsWith(TEXT("BLOCKS 95   TYPES")) &&
        FMath::IsNearlyEqual(Stage->GetRenderedMassKg(), double(Workshop.GetStats().MassKg), 0.1) &&
        FMath::IsNearlyEqual(Stage->GetRenderedRequiredPower(), Workshop.GetStats().RequiredPower) &&
        FMath::IsNearlyEqual(Stage->GetRenderedGeneratorOutput(), Workshop.GetStats().GeneratorOutput));
    const FVector End = Pawn->GetActorLocation();
    Controller->PlayerTick(0.5f);
    Test->TestTrue(TEXT("A finished reveal leaves the pawn camera alone"), Pawn->GetActorLocation().Equals(End, 1.0));
    auto* All = FindEntry(*Widget, TEXT("SelectAllButton"));
    if (Test->TestNotNull(TEXT("Workshop exposes Select All"), All))
    {
        All->OnClicked.Broadcast();
        Test->TestTrue(TEXT("Select All activates group handles"), Workshop.IsAllSelected() &&
            Workshop.GetTool() == BTB::Build::EBuildTool::Move);
        Widget->OnIntent.Broadcast(TEXT("Delete"), FString(), 0);
        Test->TestTrue(TEXT("One delete preserves the cockpit"), Workshop.GetSession().GetBlockCount() == 1 &&
            Workshop.GetSession().GetCockpitCount() == 1);
        Widget->OnIntent.Broadcast(TEXT("Undo"), FString(), 0);
        Test->TestEqual(TEXT("One undo renders the complete construct"), Stage->GetRenderedBlockCount(), 95);
    }
    return true;
}

// The previous command leaves a single deletion in the redo stack.
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckWorkshopChord, FAutomationTestBase*, Test, int32, Step);
bool FCheckWorkshopChord::Update()
{
    auto* World = WorkshopTestWorld();
    auto* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
    auto* PC = World ? World->GetFirstPlayerController() : nullptr;
    if (!PC || !Mode || !Mode->GetWorkshop())
    {
        Test->AddError(TEXT("Workshop lost during shortcut test"));
        return true;
    }
    const auto Send = [PC](FKey Key, bool bDown)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
    };
    const int32 Count = Mode->GetWorkshop()->GetSession().GetBlockCount();
    switch (Step)
    {
    case 0:
        Send(EKeys::LeftControl, true);
        break;
    case 1:
        Send(EKeys::Y, true);
        break;
    case 2:
        Test->TestEqual(TEXT("Ctrl+Y reapplies deletion"), Count, 1);
        Send(EKeys::Y, false);
        Send(EKeys::LeftControl, false);
        break;
    case 3:
        Send(EKeys::Z, true);
        break;
    case 4:
        Test->TestEqual(TEXT("Z alone leaves deletion intact"), Count, 1);
        Send(EKeys::Z, false);
        Send(EKeys::RightControl, true);
        break;
    case 5:
        Send(EKeys::Z, true);
        break;
    case 6:
        Test->TestEqual(TEXT("Right Ctrl+Z restores all parts"), Count, 95);
        Send(EKeys::Z, false);
        Send(EKeys::RightControl, false);
        break;
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWorkshopLoadOrbitTest, "BTB.Editor.WorkshopLoadOrbit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWorkshopLoadOrbitTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FClickWorkshopMenu(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckWorkshopWorld(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckWorkshopLoadOrbit(this));
    for (int32 Step = 0; Step <= 6; ++Step)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.15f));
        ADD_LATENT_AUTOMATION_COMMAND(FCheckWorkshopChord(this, Step));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
