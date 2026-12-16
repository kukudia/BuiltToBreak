// Exercise the shipped Workshop widget/controller/library flow in the actual map.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetTree.h"
#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildPlayerController.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Slate/SceneViewport.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBBuildEntryButton.h"
#include "UI/BTBBuildWidget.h"
#include "UI/BTBLanguage.h"
#include "Widgets/SWindow.h"

namespace
{
using namespace BTB::Build;
struct FStartGenerationWindow : IAutomationLatentCommand
{
    bool Update() override
    {
        FRequestPlaySessionParams Params;
        Params.bAllowOnlineSubsystem = false;
        auto* Play = GetMutableDefault<ULevelEditorPlaySettings>();
        Play->NewWindowWidth = 1280;
        Play->NewWindowHeight = 720;
        Play->CenterNewWindow = true;
        Params.EditorPlaySettings = Play;
        GEditor->RequestPlaySession(Params);
        return true;
    }
};
struct FGenerationPanelProbe
{
    int32 Step = 0;
    FString Root, PreviousLanguage;
    double WaitUntil = 0;
    FQuat BeforeTyping = FQuat::Identity;
    ~FGenerationPanelProbe()
    {
        if (!PreviousLanguage.IsEmpty()) { BTB::UI::ApplyLanguage(PreviousLanguage); }
    }
};

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckWorkshopGeneration, FAutomationTestBase*, Test,
    TSharedRef<FGenerationPanelProbe>, Probe);

bool FCheckWorkshopGeneration::Update()
{
    const double Now = FPlatformTime::Seconds();
    if (Now - StartTime > 85.0)
    {
        Test->AddError(FString::Printf(TEXT("Workshop generation timed out at step %d"), Probe->Step));
        return true;
    }
    const auto* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    auto* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
    auto* PC = World ? Cast<ABTBBuildPlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Widget = PC ? PC->GetBuildWidget() : nullptr;
    if (!Mode || !Mode->IsReady() || !Widget || !Widget->WidgetTree || !Widget->WidgetTree->RootWidget ||
        Now < Probe->WaitUntil) { return false; }

    auto* W = Mode->GetWorkshop();
    const auto Find = [&](const TCHAR* Name) -> UWidget*
    {
        if (auto* Exact = Widget->GetWidgetFromName(FName(Name))) { return Exact; }
        UWidget* Found = nullptr;
        const FString Prefix(Name);
        Widget->WidgetTree->ForEachWidget([&](UWidget* Child)
        {
            if (!Found && Child->GetName().StartsWith(Prefix)) { Found = Child; }
        });
        return Found;
    };
    auto* Toggle = Cast<UBTBBuildEntryButton>(Find(TEXT("VehicleGenerationToggle")));
    auto* Submit = Cast<UBTBBuildEntryButton>(Find(TEXT("GenerateVehicle")));
    auto* Name = Cast<UEditableTextBox>(Find(TEXT("VehicleName")));
    auto* Seed = Cast<UEditableTextBox>(Find(TEXT("VehicleSeed")));
    auto* Count = Cast<UEditableTextBox>(Find(TEXT("VehicleTurrets")));
    auto* Class = Cast<UComboBoxString>(Find(TEXT("VehicleClass")));
    auto* Panel = Find(TEXT("VehicleGenerationPanel"));
    if (!Test->TestTrue(TEXT("Generation controls present in the real Workshop"), Toggle && Submit && Name &&
        Seed && Count && Class && Panel)) { return true; }

    const auto Click = [](UBTBBuildEntryButton* Button) { Button->OnClicked.Broadcast(); };
    const auto Tab = [&](int32 I)
    {
        if (auto* Button = Cast<UBTBBuildEntryButton>(Find(*FString::Printf(TEXT("KindButton%d"), I)))) { Click(Button); }
        else { Test->AddError(TEXT("Missing Workshop target tab")); }
    };
    const auto Fill = [&](const TCHAR* InName, const TCHAR* InSeed, const TCHAR* InCount, int32 Index)
    {
        Name->SetText(FText::FromString(InName));
        Seed->SetText(FText::FromString(InSeed));
        Count->SetText(FText::FromString(InCount));
        Class->SetSelectedIndex(Index);
    };

    const auto PlayerKind = EBuildTargetKind::PlayerDesign;
    const auto EnemyKind = EBuildTargetKind::EnemyDesign;
    const FString FirstName = TEXT("Generated test Light");
    FString Error;
    switch (Probe->Step)
    {
    case 0:
    {
        Probe->PreviousLanguage = BTB::UI::Language();
        BTB::UI::ApplyLanguage(TEXT("en"));
        if (!W->Initialize(Probe->Root, Error) || !Mode->SwitchTargetKind(PlayerKind, Error))
        { Test->AddError(Error); return true; }
        Widget->Refresh();
        Test->TestTrue(TEXT("Generation is offered on Design"), Toggle->IsVisible());
        Click(Toggle);
        Test->TestTrue(TEXT("Click opens the generation panel"), Panel->IsVisible());
        Test->TestEqual(TEXT("English Medium class"), Class->GetOptionAtIndex(1), FString(TEXT("Medium")));
        Fill(*FirstName, TEXT("42"), TEXT("2"), 0);
        if (!GUsingNullRHI)
        {
            auto* Client = World->GetGameViewport();
            auto* Scene = Client ? Client->GetGameViewport() : nullptr;
            if (!Test->TestNotNull(TEXT("PIE game viewport exists"), Scene)) { return true; }
            if (auto Window = Scene->FindWindow()) { Window->Restore(); Window->Resize(FVector2D(1280, 720)); }
            Scene->SetViewportSize(1280, 720);
        }
        Probe->Step = 1;
        Probe->WaitUntil = Now + 0.5;
        return false;
    }
    case 1:
    {
        if (!GUsingNullRHI)
        {
            int32 X = 0, Y = 0;
            PC->GetViewportSize(X,Y);
            Test->AddInfo(FString::Printf(TEXT("Vehicle generation view: %dx%d"), X, Y));
            Test->TestTrue(TEXT("Actual 1280x720 or Retina equivalent viewport"),
                (X == 1280 && Y == 720) || (X == 2560 && Y == 1440));
            const auto* Library = Find(TEXT("BuildLibraryPanel"));
            const auto& P = Panel->GetCachedGeometry();
            const auto& L = Library->GetCachedGeometry();
            const FVector2D Low = L.AbsoluteToLocal(P.LocalToAbsolute(FVector2D::ZeroVector));
            const FVector2D High = L.AbsoluteToLocal(P.LocalToAbsolute(P.GetLocalSize()));
            Test->TestTrue(TEXT("Generator remains inside the left panel, out of the workshop canvas"),
                P.GetLocalSize().X > 30 && P.GetLocalSize().Y > 30 && Low.X >= 0 && Low.Y >= 0 &&
                High.X <= L.GetLocalSize().X + 1 && High.Y <= L.GetLocalSize().Y + 1);
        }
        Seed->SetUserFocus(PC);
        Probe->BeforeTyping = W->GetPendingRotation();
        Probe->WaitUntil = Now + 0.5;
        Probe->Step = 2;
        return false;
    }
    case 2:
        Test->TestTrue(TEXT("Seed editor has actual focus and blocks world shortcuts"),
            Widget->IsTextInputFocused() && Widget->BlocksWorldInput());
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::R, IE_Pressed, 1.0));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::One, IE_Pressed, 1.0));
        Probe->WaitUntil = Now + 0.2;
        Probe->Step = 3;
        return false;
    case 3:
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::R, IE_Released, 0.0));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::One, IE_Released, 0.0));
        Test->TestTrue(TEXT("Typing does not rotate a pending part"), W->GetPendingRotation().Equals(Probe->BeforeTyping));
        Click(Submit);
        if (!Test->TestEqual(TEXT("New Design opened on success"), W->GetCurrentName(), FirstName)) { return true; }
        Test->TestTrue(TEXT("Success feedback appears"), Widget->GetToastLabel().Contains(FirstName));
        const FString File = W->GetLibrary().GetPath(PlayerKind, FirstName);
        TArray<uint8> Original, After;
        if (!Test->TestTrue(TEXT("Saved Design exists in the proper library"), FFileHelper::LoadFileToArray(Original, *File)))
        { return true; }
        W->SelectBlock(0);
        const int32 Selection = W->GetSelectedBlockId();
        const FVector Camera = W->GetCameraLocation();
        Click(Submit);
        Test->TestTrue(TEXT("Same name leaves bytes, selection, target and camera untouched"),
            FFileHelper::LoadFileToArray(After, *File) && After == Original && Selection == W->GetSelectedBlockId() &&
            W->GetCurrentName() == FirstName && W->GetCameraLocation().Equals(Camera));
        Fill(TEXT("Invalid request"), TEXT("no"), TEXT("2"), 0);
        Click(Submit);
        Test->TestTrue(TEXT("Malformed request does not save or replace the current design"), W->GetCurrentName() == FirstName &&
            W->GetSelectedBlockId() == Selection && W->GetCameraLocation().Equals(Camera) &&
            !W->GetLibrary().Exists(PlayerKind, TEXT("Invalid request")));
        const FString Blocked = W->GetLibrary().GetPath(PlayerKind, TEXT("Blocked destination"));
        Test->TestTrue(TEXT("Install directory at the write target for failure fixture"), IFileManager::Get().MakeDirectory(*Blocked, true));
        Fill(TEXT("Blocked destination"), TEXT("42"), TEXT("2"), 0);
        Click(Submit);
        TArray<FString> Temps;
        IFileManager::Get().FindFiles(Temps, *(Blocked + TEXT(".*.tmp")), true, false);
        Test->TestTrue(TEXT("Failed publication does not change active design, old bytes or leave a partial file"),
            W->GetCurrentName() == FirstName && W->GetSelectedBlockId() == Selection &&
            W->GetCameraLocation().Equals(Camera) && FFileHelper::LoadFileToArray(After, *File) && After == Original &&
            IFileManager::Get().DirectoryExists(*Blocked) && Temps.IsEmpty());
        IFileManager::Get().DeleteDirectory(*Blocked);

        int32 Highest = 1;
        const auto& Blocks = W->GetSession().GetBlocks();
        for (int32 I = 2; I < Blocks.Num(); ++I)
        {
            if (Blocks[I].CenterCm.Z > Blocks[Highest].CenterCm.Z) { Highest = I; }
        }
        const FString PartId = Blocks[Highest].DesignPartId;
        W->SelectBlock(Blocks[Highest].Id);
        // Position the test camera at ordinary editing distance; the immediately preceding
        // generation/failure checks intentionally ran in one latent step without a camera tick.
        W->SetCameraLocation(Blocks[Highest].CenterCm - FVector(400, 0, 0));
        if (!W->MoveSelected(FVector::UpVector, 1, false, Error) || !W->SaveCurrent(Error))
        { Test->AddError(TEXT("Generated Design cannot be edited and saved: ") + Error); return true; }
        const FVector Position = W->GetSelectedBlock()->CenterCm;
        W->SwitchTarget(PlayerKind, TEXT("Scratch Draft"), Error);
        Widget->OnIntent.Broadcast(TEXT("LoadDesign"), FirstName, 0);
        const auto* Reopened = W->GetSession().GetBlocks().FindByPredicate(
            [&](const FPlacedBlock& Block) { return Block.DesignPartId == PartId; });
        Test->TestTrue(TEXT("Reopening preserves the actual edit"), Reopened && Reopened->CenterCm.Equals(Position));

        Tab(1);
        if (!Test->TestEqual(TEXT("Activated Enemy tab"), static_cast<int32>(W->GetTargetKind()), 1)) { return true; }
        if (!Panel->IsVisible()) { Click(Toggle); }
        BTB::UI::ApplyLanguage(TEXT("zh-Hans"));
        Widget->Refresh();
        Fill(TEXT("Generated test Heavy"), TEXT("42"), TEXT("2"), 2);
        Test->TestEqual(TEXT("Chinese Heavy class translated"), Class->GetOptionAtIndex(2),
            FString(BTB_LABEL("Build.Generation.Heavy")));
        Test->TestFalse(TEXT("Chinese label is not the English fallback"), Class->GetOptionAtIndex(2) == TEXT("Heavy"));
        Probe->Step = 4;
        Probe->WaitUntil = Now + 0.55;
        return false;
    }
    case 4:
        if (!GUsingNullRHI)
        {
            const auto* Library = Find(TEXT("BuildLibraryPanel"));
            const auto& P = Panel->GetCachedGeometry();
            const auto& L = Library->GetCachedGeometry();
            const FVector2D Low = L.AbsoluteToLocal(P.LocalToAbsolute(FVector2D::ZeroVector));
            const FVector2D High = L.AbsoluteToLocal(P.LocalToAbsolute(P.GetLocalSize()));
            Test->TestTrue(TEXT("Chinese controls also stay inside the left library at the real viewport size"),
                P.GetLocalSize().Y > 30 && Low.X >= 0 && Low.Y >= 0 &&
                High.X <= L.GetLocalSize().X + 1 && High.Y <= L.GetLocalSize().Y + 1);
        }
        Click(Submit);
        Test->TestTrue(TEXT("Enemy generation saves and opens its own Design"),
            W->GetCurrentName() == TEXT("Generated test Heavy") && W->GetLibrary().Exists(EnemyKind, W->GetCurrentName()));
        for (const int32 I : {2, 3})
        {
            Tab(I);
            Test->TestTrue(TEXT("Building and Base hide generation controls"), !Toggle->IsVisible() && !Panel->IsVisible());
            const auto Current = W->GetTarget();
            const int32 FileCount = W->ListTargets(Current.Kind).Num();
            Widget->OnIntent.Broadcast(TEXT("GenerateVehicle"), FString(), 0);
            Test->TestTrue(TEXT("Controller rejects generation in an invalid tab"),
                W->GetTargetKind() == Current.Kind && W->GetCurrentName() == Current.Name &&
                W->ListTargets(Current.Kind).Num() == FileCount);
        }
        return true;
    default:
        return true;
    }
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWorkshopGeneration, "BTB.Editor.WorkshopGeneration",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWorkshopGeneration::RunTest(const FString&)
{
    auto Probe = MakeShared<FGenerationPanelProbe>();
    Probe->Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) /
        TEXT("Automation/VehicleGenerationWorkshop") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_BuildWorkshop")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartGenerationWindow());
    ADD_LATENT_AUTOMATION_COMMAND(FCheckWorkshopGeneration(this, Probe));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
