// Builds the main menu and maps each visible Design choice to its validated file.
#include "UI/BTBMainMenuWidget.h"
#include "Build/BuildLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "BTBAudioSubsystem.h"
#include "Components/Border.h"
#include "Design/DesignStore.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/TextBlock.h"
#include "Components/SizeBox.h"
#include "UI/BTBMenuDesignPreview.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Siege/BaseDesign.h"
#include "Styling/CoreStyle.h"
#include "UI/BTBUIStyle.h"

namespace
{
UTextBlock* MakeMenuText(UWidgetTree* Tree, const TCHAR* Name, int32 Size, const FLinearColor& Color,
    ETextJustify::Type Justify = ETextJustify::Left)
{
    UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
    Text->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", Size));
    Text->SetColorAndOpacity(FSlateColor(Color));
    Text->SetJustification(Justify);
    return Text;
}

UVerticalBoxSlot* AddMenuRow(UVerticalBox* Box, UWidget* Child, float BottomPadding = 10.0f)
{
    UVerticalBoxSlot* Slot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(Child));
    Slot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, BottomPadding));
    return Slot;
}

UButton* MakeMenuButton(UWidgetTree* Tree, const TCHAR* Name, const TCHAR* Label, const FLinearColor& Color,
    int32 FontSize)
{
    UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), FName(Name));
    UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
        FName(*(FString(Name) + TEXT("Label"))));
    Text->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", FontSize));
    Text->SetColorAndOpacity(FSlateColor(FLinearColor(0.03f, 0.05f, 0.08f, 1.0f)));
    Text->SetText(FText::FromString(Label));
    Text->SetJustification(ETextJustify::Center);
    Button->SetContent(Text);
    Button->SetBackgroundColor(Color);
    return Button;
}

void ScanDesigns(const FString& Directory, TArray<FString>& OutPaths)
{
    TArray<FString> Found;
    IFileManager::Get().FindFiles(Found, *(Directory / TEXT("*.design.json")), true, false);
    for (const FString& File : Found)
    {
        OutPaths.AddUnique(FPaths::ConvertRelativePathToFull(Directory / File));
    }
}

void PlayUiClick(const UUserWidget* Widget)
{
    if (Widget && Widget->GetWorld())
    {
        if (UGameInstance* GameInstance = Widget->GetWorld()->GetGameInstance())
        {
            if (UBTBAudioSubsystem* Audio = GameInstance->GetSubsystem<UBTBAudioSubsystem>())
            {
                Audio->PlaySfx(BTB::Audio::EBTBSfx::UI, FVector::ZeroVector, true, 0.6f);
            }
        }
    }
}
}

void UBTBMainMenuWidget::SetDesignLibrary(const TArray<FString>& InDesignPaths)
{
    TArray<FString> Candidates = InDesignPaths;
    const BTB::Build::FBuildLibrary WorkshopLibrary;
    const FString WorkshopDir = WorkshopLibrary.GetDirectory(BTB::Build::EBuildTargetKind::PlayerDesign);
    const FString SamplesDir = FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures");
    if (Candidates.IsEmpty())
    {
        FString MigrationError;
        BTB::Build::ArchiveLegacySortieDesigns(WorkshopLibrary.GetRootDirectory(), MigrationError);
        if (!MigrationError.IsEmpty())
        {
            UE_LOG(LogTemp, Warning, TEXT("Sortie design cleanup: %s"), *MigrationError);
        }
        ScanDesigns(SamplesDir, Candidates);
        ScanDesigns(WorkshopDir, Candidates);
    }

    Candidates.Sort();
    DesignPaths.Reset();
    DesignLabels.Reset();

    BTB::Design::FDesignCatalog Catalog;
    FString CatalogError;
    if (BTB::Design::FDesignStore::LoadCatalog(FPaths::ProjectDir() / TEXT("Config/DesignParts.json"),
        Catalog, CatalogError))
    {
        for (const FString& Path : Candidates)
        {
            BTB::Design::FDesignDocument Document;
            FString LoadError;
            if (DesignPaths.Contains(Path) || !BTB::Design::FDesignStore::Load(Path, Catalog, Document, LoadError))
            {
                continue;
            }
            FString Name = FPaths::GetCleanFilename(Path);
            Name.RemoveFromEnd(TEXT(".design.json"));
            const TCHAR* Origin = FPaths::IsUnderDirectory(Path, WorkshopDir) ? TEXT("Workshop")
                : FPaths::IsUnderDirectory(Path, SamplesDir) ? TEXT("Sample") : TEXT("Imported");
            const FString BaseLabel = FString::Printf(TEXT("%s  [%s]"), *Name, Origin);
            FString Label = BaseLabel;
            for (int32 Suffix = 2; DesignLabels.Contains(Label); ++Suffix)
            {
                Label = FString::Printf(TEXT("%s  (%d)"), *BaseLabel, Suffix);
            }
            DesignPaths.Add(Path);
            DesignLabels.Add(MoveTemp(Label));
        }
    }

    if (!DesignPaths.Contains(SelectedDesignPath))
    {
        const FString DefaultPath = FPaths::ConvertRelativePathToFull(SamplesDir / TEXT("Finch.design.json"));
        SelectedDesignPath = DesignPaths.Contains(DefaultPath) ? DefaultPath
            : DesignPaths.IsEmpty() ? FString() : DesignPaths[0];
    }
    RefreshBaseOptions(Catalog);
    RefreshDesignOptions();
}

void UBTBMainMenuWidget::RefreshBaseOptions(const BTB::Design::FDesignCatalog& Catalog)
{
    if (!BaseCombo)
    {
        return;
    }
    const FString PreviousSelection = SelectedBasePath;
    BasePaths.Reset();
    BaseCombo->ClearOptions();
    auto AddBase = [this, &Catalog](const FString& Path, const FString& Label)
    {
        BTB::Design::FDesignDocument Design;
        TArray<BTB::Siege::FHangarPlacement> Hangars;
        FString Error;
        if (!BTB::Design::FDesignStore::Load(Path, Catalog, Design, Error) ||
            !BTB::Siege::ValidateBaseDesign(Design, Catalog, Hangars, Error))
        {
            UE_LOG(LogTemp, Warning, TEXT("Skipping siege base %s: %s"), *Path, *Error);
            return;
        }
        BasePaths.Add(FPaths::ConvertRelativePathToFull(Path));
        BaseCombo->AddOption(Label);
    };
    const FString Fixtures = FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures");
    AddBase(Fixtures / TEXT("MeridianAirworks.layout.json"), TEXT("Meridian Airworks  [Example]"));
    AddBase(Fixtures / TEXT("SiegeBases/StarterBastion.layout.json"), TEXT("Starter Bastion  [Example]"));
    AddBase(Fixtures / TEXT("SiegeBases/SkylineLogistics.layout.json"), TEXT("Skyline Logistics  [Example]"));
    AddBase(Fixtures / TEXT("SiegeBases/TwinFoundry.layout.json"), TEXT("Twin Foundry  [Example]"));

    const BTB::Build::FBuildLibrary Library;
    TArray<FString> WorkshopNames;
    FString Error;
    if (Library.List(BTB::Build::EBuildTargetKind::BaseDesign, WorkshopNames, Error))
    {
        for (const FString& Name : WorkshopNames)
        {
            AddBase(Library.GetPath(BTB::Build::EBuildTargetKind::BaseDesign, Name), Name + TEXT("  [Workshop]"));
        }
    }
    BaseCombo->SetIsEnabled(!BasePaths.IsEmpty());
    SelectedBasePath.Reset();
    if (!BasePaths.IsEmpty())
    {
        const int32 Index = FMath::Max(0, BasePaths.IndexOfByKey(PreviousSelection));
        SelectedBasePath = BasePaths[Index];
        BaseCombo->SetSelectedIndex(Index);
    }
}

FString UBTBMainMenuWidget::GetSelectedDesignPath() const
{
    return SelectedDesignPath;
}

void UBTBMainMenuWidget::SetPaused(bool bInPaused)
{
    bPaused = bInPaused;
    if (ResumeButton)
    {
        ResumeButton->SetVisibility(bPaused ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    }
    if (ModeText)
    {
        ModeText->SetText(FText::FromString(bPaused
            ? TEXT("MISSION PAUSED  //  RESUME OR LAUNCH A NEW FLIGHT")
            : TEXT("SELECT A DESIGN AND GRAPHICS PRESET, THEN LAUNCH")));
    }
}

void UBTBMainMenuWidget::RefreshDesignOptions()
{
    if (!DesignCombo)
    {
        return;
    }
    DesignCombo->ClearOptions();
    for (const FString& Label : DesignLabels)
    {
        DesignCombo->AddOption(Label);
    }
    const bool bHasDesign = !DesignPaths.IsEmpty();
    DesignCombo->SetIsEnabled(bHasDesign);
    if (!bHasDesign)
    {
        DesignPreview->Clear();
        LaunchButton->SetIsEnabled(false);
        SiegeButton->SetIsEnabled(false);
        TrialButton->SetIsEnabled(false);
        StatusText->SetText(FText::FromString(TEXT("No readable Design. Open the Workshop to create or import one.")));
        return;
    }
    const int32 Index = FMath::Max(0, DesignPaths.IndexOfByKey(SelectedDesignPath));
    DesignCombo->SetSelectedIndex(Index);
    HandleDesignChanged(DesignLabels[Index], ESelectInfo::Direct);
}

void UBTBMainMenuWidget::ApplyQuality(int32 Level)
{
    if (UGameUserSettings* Settings = GEngine->GetGameUserSettings())
    {
        Settings->SetOverallScalabilityLevel(FMath::Clamp(Level, 0, 3));
        Settings->ApplySettings(false);
        Settings->SaveSettings();
    }
    if (StatusText)
    {
        StatusText->SetText(FText::FromString(FString::Printf(TEXT("Graphics preset %d applied and saved"), Level)));
    }
}

void UBTBMainMenuWidget::HandleDesignChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    if (SelectionType != ESelectInfo::Direct)
    {
        PlayUiClick(this);
    }
    const int32 Index = DesignCombo ? DesignCombo->FindOptionIndex(SelectedItem) : INDEX_NONE;
    if (DesignPaths.IsValidIndex(Index))
    {
        SelectedDesignPath = DesignPaths[Index];
        const bool bReadable = DesignPreview->LoadDesign(SelectedDesignPath);
        LaunchButton->SetIsEnabled(bReadable);
        SiegeButton->SetIsEnabled(bReadable && !SelectedBasePath.IsEmpty());
        TrialButton->SetIsEnabled(bReadable);
        StatusText->SetText(FText::FromString(bReadable
            ? FString::Printf(TEXT("%d parts in selected Design"), DesignPreview->GetPartCount())
            : FString(TEXT("Could not preview this Design. Check the file and reopen the menu."))));
    }
}

void UBTBMainMenuWidget::HandleBaseChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    const int32 Index = BaseCombo->FindOptionIndex(SelectedItem);
    SelectedBasePath = BasePaths.IsValidIndex(Index) ? BasePaths[Index] : FString();
    if (SiegeButton && LaunchButton)
    {
        SiegeButton->SetIsEnabled(LaunchButton->GetIsEnabled() && !SelectedBasePath.IsEmpty());
    }
    if (SelectionType != ESelectInfo::Direct)
    {
        PlayUiClick(this);
    }
}

void UBTBMainMenuWidget::HandleQualityChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    PlayUiClick(this);
    if (SelectedItem == TEXT("Low"))
    {
        ApplyQuality(0);
    }
    else if (SelectedItem == TEXT("Medium"))
    {
        ApplyQuality(1);
    }
    else if (SelectedItem == TEXT("High"))
    {
        ApplyQuality(2);
    }
    else
    {
        ApplyQuality(3);
    }
}

void UBTBMainMenuWidget::HandleLaunchClicked()
{
    PlayUiClick(this);
    OnLaunchRequested.Broadcast(GetSelectedDesignPath());
}

void UBTBMainMenuWidget::HandleSiegeClicked()
{
    if (SiegeButton->GetIsEnabled())
    {
        PlayUiClick(this);
        OnSiegeRequested.Broadcast(GetSelectedDesignPath(), SelectedBasePath);
    }
}

void UBTBMainMenuWidget::HandleTrialClicked()
{
    PlayUiClick(this);
    OnTrialRequested.Broadcast(GetSelectedDesignPath());
}

void UBTBMainMenuWidget::HandleResumeClicked()
{
    PlayUiClick(this);
    OnResumeRequested.Broadcast();
}

void UBTBMainMenuWidget::HandleWorkshopClicked()
{
    PlayUiClick(this);
    OnWorkshopRequested.Broadcast();
}

TSharedRef<SWidget> UBTBMainMenuWidget::RebuildWidget()
{
    if (!WidgetTree->RootWidget)
    {
        const UBTBUISettings& Style = UBTBUISettings::Get();
        RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MenuRoot"));
        WidgetTree->RootWidget = RootCanvas;

        UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
        Backdrop->SetBrushColor(FLinearColor(0.008f, 0.015f, 0.025f, 0.94f));
        UCanvasPanelSlot* BackdropSlot = Cast<UCanvasPanelSlot>(RootCanvas->AddChildToCanvas(Backdrop));
        BackdropSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
        BackdropSlot->SetOffsets(FMargin(0.0f));

        UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MenuPanel"));
        Panel->SetBrushColor(Style.PanelColor);
        Panel->SetPadding(FMargin(34.0f, 28.0f));
        UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MenuColumn"));
        Panel->SetContent(Column);

        UTextBlock* Title = MakeMenuText(WidgetTree, TEXT("MenuTitle"), Style.TitleFontSize + 10, Style.TextColor,
            ETextJustify::Center);
        Title->SetText(FText::FromString(TEXT("BUILT TO BREAK")));
        AddMenuRow(Column, Title, 2.0f);
        UTextBlock* Subtitle = MakeMenuText(WidgetTree, TEXT("MenuSubtitle"), Style.BodyFontSize, Style.AccentColor,
            ETextJustify::Center);
        Subtitle->SetText(FText::FromString(TEXT("《生而为碎》  //  UE MIGRATION VERTICAL SLICE")));
        AddMenuRow(Column, Subtitle, 16.0f);

        ModeText = MakeMenuText(WidgetTree, TEXT("ModeText"), Style.HintFontSize, Style.MutedColor,
            ETextJustify::Center);
        ModeText->SetText(FText::FromString(TEXT("SELECT A DESIGN AND GRAPHICS PRESET, THEN LAUNCH")));
        AddMenuRow(Column, ModeText, 18.0f);

        UTextBlock* DesignLabel = MakeMenuText(WidgetTree, TEXT("DesignLabel"), Style.BodyFontSize, Style.TextColor);
        DesignLabel->SetText(FText::FromString(TEXT("DESIGN LIBRARY")));
        AddMenuRow(Column, DesignLabel, 6.0f);
        DesignCombo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("DesignCombo"));
        DesignCombo->SetMaxListHeight(320.0f);
        DesignCombo->OnSelectionChanged.AddDynamic(this, &UBTBMainMenuWidget::HandleDesignChanged);
        AddMenuRow(Column, DesignCombo, 6.0f);
        USizeBox* PreviewBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DesignPreviewBox"));
        PreviewBox->SetHeightOverride(104.0f);
        DesignPreview = WidgetTree->ConstructWidget<UBTBMenuDesignPreview>(
            UBTBMenuDesignPreview::StaticClass(), TEXT("SelectedDesignPreview"));
        DesignPreview->SetVisibility(ESlateVisibility::HitTestInvisible);
        PreviewBox->SetContent(DesignPreview);
        AddMenuRow(Column, PreviewBox, 10.0f);

        UTextBlock* QualityLabel = MakeMenuText(WidgetTree, TEXT("QualityLabel"), Style.BodyFontSize, Style.TextColor);
        QualityLabel->SetText(FText::FromString(TEXT("GRAPHICS PRESET")));
        AddMenuRow(Column, QualityLabel, 6.0f);
        QualityCombo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("QualityCombo"));
        QualityCombo->AddOption(TEXT("Low"));
        QualityCombo->AddOption(TEXT("Medium"));
        QualityCombo->AddOption(TEXT("High"));
        QualityCombo->AddOption(TEXT("Epic"));
        if (const UGameUserSettings* Settings = GEngine->GetGameUserSettings())
        {
            QualityCombo->SetSelectedIndex(FMath::Clamp(Settings->GetOverallScalabilityLevel(), 0, 3));
        }
        else
        {
            QualityCombo->SetSelectedIndex(2);
        }
        QualityCombo->OnSelectionChanged.AddDynamic(this, &UBTBMainMenuWidget::HandleQualityChanged);
        AddMenuRow(Column, QualityCombo, 18.0f);

        LaunchButton = MakeMenuButton(WidgetTree, TEXT("LaunchButton"), TEXT("ENTER EXPLORATION"), Style.AccentColor,
            Style.BodyFontSize);
        LaunchButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleLaunchClicked);
        AddMenuRow(Column, LaunchButton, 10.0f);

        UTextBlock* BaseLabel = MakeMenuText(WidgetTree, TEXT("BaseLabel"), Style.BodyFontSize, Style.TextColor);
        BaseLabel->SetText(FText::FromString(TEXT("SIEGE BASE")));
        AddMenuRow(Column, BaseLabel, 6.0f);
        BaseCombo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("BaseCombo"));
        BaseCombo->SetMaxListHeight(280.0f);
        BaseCombo->OnSelectionChanged.AddDynamic(this, &UBTBMainMenuWidget::HandleBaseChanged);
        AddMenuRow(Column, BaseCombo, 6.0f);
        SiegeButton = MakeMenuButton(WidgetTree, TEXT("SiegeButton"), TEXT("ENTER SIEGE"),
            Style.AccentColor, Style.BodyFontSize);
        SiegeButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleSiegeClicked);
        AddMenuRow(Column, SiegeButton, 10.0f);

        TrialButton = MakeMenuButton(WidgetTree, TEXT("TrialButton"), TEXT("FLIGHT TRIAL"),
            Style.MutedColor, Style.BodyFontSize);
        TrialButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleTrialClicked);
        AddMenuRow(Column, TrialButton, 10.0f);

        ResumeButton = MakeMenuButton(WidgetTree, TEXT("ResumeButton"), TEXT("RESUME MISSION"), Style.MutedColor,
            Style.BodyFontSize);
        ResumeButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleResumeClicked);
        ResumeButton->SetVisibility(ESlateVisibility::Collapsed);
        AddMenuRow(Column, ResumeButton, 10.0f);

        UButton* WorkshopButton = MakeMenuButton(WidgetTree, TEXT("WorkshopButton"), TEXT("BUILD WORKSHOP"),
            FLinearColor(0.08f, 0.38f, 0.48f, 1.0f), Style.BodyFontSize);
        WorkshopButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleWorkshopClicked);
        AddMenuRow(Column, WorkshopButton, 10.0f);

        StatusText = MakeMenuText(WidgetTree, TEXT("MenuStatus"), Style.HintFontSize, Style.MutedColor,
            ETextJustify::Center);
        StatusText->SetText(FText::FromString(TEXT("Your selected design is used for exploration and siege defenders.")));
        AddMenuRow(Column, StatusText, 0.0f);

        UCanvasPanelSlot* PanelSlot = Cast<UCanvasPanelSlot>(RootCanvas->AddChildToCanvas(Panel));
        PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
        PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
        PanelSlot->SetAutoSize(true);

        SetDesignLibrary(DesignPaths);
        SetPaused(bPaused);
    }
    return Super::RebuildWidget();
}
