// Presents workshop tools, hotbar and the design library; the controller owns edits.
#include "UI/BTBBuildWidget.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBTypography.h"
#include "Build/PartArt.h"
#include "Design/StructuralMaterials.h"

#include "Blueprint/WidgetTree.h"
#include "Build/BTBBuildStage.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/SlateWrapperTypes.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateColor.h"
#include "UI/BTBBuildEntryButton.h"
#include "UI/BTBMenuDesignPreview.h"
#include "UI/BTBUIStyle.h"

namespace
{
FString SurfaceName(const FString& Name)
{
    const TCHAR* Label = BTB::UI::FindLabel(TEXT("Surface.") + Name.ToLower());
    return Label ? FString(Label) : Name;
}

const TCHAR* DiagnosticLabel(int32 Index)
{
    const TCHAR* const DiagnosticLabels[] = {BTB_LABEL("Build.PowerCoverage"), BTB_LABEL("Build.PowerConnections"),
        BTB_LABEL("Build.ConnectionStatus"), BTB_LABEL("Build.Durability"), BTB_LABEL("Build.PowerStatus")};
    static_assert(UE_ARRAY_COUNT(DiagnosticLabels) == static_cast<int32>(EBTBWorkshopDiagnostic::Count));
    return DiagnosticLabels[Index];
}

const TCHAR* CategoryLabel(int32 Index)
{
    const TCHAR* const PartCategories[] = {
    BTB_LABEL("Build.All"), BTB_LABEL("Build.Structure"), BTB_LABEL("Build.Flight"), BTB_LABEL("Build.Power"), BTB_LABEL("Build.Combat"), BTB_LABEL("Build.Salvage")
};
    return PartCategories[Index];
}

int32 GetPartCategory(const BTB::Design::FDesignPartDefinition& Part)
{
    // Unity's palette groups these by prefab name. Keep the same groups for legacy catalog entries.
    const FString Name = FPaths::GetBaseFilename(Part.UnityPath);
    if (Name.Contains(TEXT("Hold")) || Name.Contains(TEXT("BotCont")))
    {
        return 5;
    }
    if (Part.bCockpit || Part.Thrust.IsSet() || Part.Hover.IsSet() || Name.Contains(TEXT("Flight")))
    {
        return 2;
    }
    if (Name.Contains(TEXT("Power")))
    {
        return 3;
    }
    if (Part.bTurret)
    {
        return 4;
    }
    return 1;
}

UTextBlock* MakeBuildText(UWidgetTree* Tree, const TCHAR* Name, int32 Size, const FLinearColor& Color,
    ETextJustify::Type Justify = ETextJustify::Left)
{
    UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
    Text->SetFont(BTB::UI::Font("Regular", Size));
    Text->SetColorAndOpacity(FSlateColor(Color));
    Text->SetJustification(Justify);
    Text->SetAutoWrapText(true);
    return Text;
}

UBorder* MakeBuildPanel(UWidgetTree* Tree, const TCHAR* Name, const FLinearColor& Color, float Padding)
{
    UBorder* Panel = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(Name));
    UBTBUISettings::StylePanel(Panel);
    Panel->SetBrushColor(Color);
    Panel->SetPadding(FMargin(Padding));
    return Panel;
}

UHorizontalBoxSlot* AddBuildRow(UHorizontalBox* Row, UWidget* Child, float RightPadding = 4.0f, bool bFill = false)
{
    UHorizontalBoxSlot* Slot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(Child));
    Slot->SetPadding(FMargin(0.0f, 0.0f, RightPadding, 0.0f));
    if (bFill)
    {
        Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    }
    return Slot;
}

UVerticalBoxSlot* AddBuildColumnRow(UVerticalBox* Column, UWidget* Child, float BottomPadding = 6.0f)
{
    UVerticalBoxSlot* Slot = Cast<UVerticalBoxSlot>(Column->AddChildToVerticalBox(Child));
    Slot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, BottomPadding));
    return Slot;
}

void PlacePanel(UCanvasPanel* Canvas, UWidget* Panel, const FAnchors& Anchors, const FMargin& Offsets,
    const FVector2D& Alignment = FVector2D::ZeroVector)
{
    UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(Canvas->AddChildToCanvas(Panel));
    Slot->SetAnchors(Anchors);
    Slot->SetOffsets(Offsets);
    Slot->SetAlignment(Alignment);
}
}

void UBTBBuildWidget::SetWorkshop(BTB::Build::FBuildWorkshop* InWorkshop)
{
    if (Workshop)
    {
        Workshop->OnChanged.RemoveAll(this);
        Workshop->OnAction.RemoveAll(this);
    }
    Workshop = InWorkshop;
    PreviewedKind.Reset();
    if (Workshop)
    {
        Workshop->OnAction.AddUObject(this, &UBTBBuildWidget::HandleWorkshopAction);
        Workshop->OnChanged.AddUObject(this, &UBTBBuildWidget::HandleWorkshopChanged);
    }
    if (RootCanvas)
    {
        RebuildPartPalette();
        RefreshLibrary();
        Refresh();
    }
}

void UBTBBuildWidget::HandleWorkshopChanged()
{
    Refresh();
}

void UBTBBuildWidget::SetStage(ABTBBuildStage* InStage)
{
    Stage = InStage;
}

TSharedRef<SWidget> UBTBBuildWidget::RebuildWidget()
{
    if (!WidgetTree->RootWidget)
    {
        BuildLayout();
    }
    return Super::RebuildWidget();
}

void UBTBBuildWidget::BuildLayout()
{
    const UBTBUISettings& Style = UBTBUISettings::Get();
    RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("BuildRoot"));
    WidgetTree->RootWidget = RootCanvas;

    // Top command bar: title, four target kinds and the current target.
    UBorder* TopBar = MakeBuildPanel(WidgetTree, TEXT("BuildTopBar"), Style.PanelColor,
        10.0f);
    UHorizontalBox* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
        TEXT("BuildTopRow"));
    TopBar->SetContent(TopRow);
    TitleText = MakeBuildText(WidgetTree, TEXT("BuildTitle"), 20, Style.AccentColor);
    TitleText->SetText(FText::FromString(BTB_LABEL("Build.BuildWorkshop")));
    AddBuildRow(TopRow, TitleText, 18.0f);

    const TCHAR* KindLabels[4] = {BTB_LABEL("Build.Design"), BTB_LABEL("Build.Enemy"), BTB_LABEL("Build.Building"), BTB_LABEL("Build.Base")};
    const FLinearColor KindTints[4] = {FLinearColor(0.08f, 0.3f, 0.16f, 0.95f), FLinearColor(0.34f, 0.08f, 0.07f, 0.95f),
        FLinearColor(0.32f, 0.2f, 0.05f, 0.95f), FLinearColor(0.06f, 0.2f, 0.32f, 0.95f)};
    for (int32 Index = 0; Index < 4; ++Index)
    {
        UBTBBuildEntryButton* Button = MakeEntry(FString::Printf(TEXT("KindButton%d"), Index),
            FString::FromInt(Index), KindLabels[Index], KindTints[Index < 4 ? Index : 0], 13);
        Button->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleKindEntryClicked);
        AddBuildRow(TopRow, Button, 4.0f);
    }

    USpacer* Spacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("TopSpacer"));
    Spacer->SetSize(FVector2D(1.0f, 1.0f));
    AddBuildRow(TopRow, Spacer, 4.0f, true);

    TargetText = MakeBuildText(WidgetTree, TEXT("BuildTarget"), 16, Style.TextColor);
    TargetText->SetAutoWrapText(false);
    USizeBox* TargetSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BuildTargetSize"));
    TargetSize->SetWidthOverride(280.0f);
    TargetSize->SetContent(TargetText);
    AddBuildRow(TopRow, TargetSize, 12.0f);

    UBTBBuildEntryButton* ExitButton = MakeEntry(TEXT("TopExit"), TEXT("Menu"), BTB_LABEL("Build.Menu"),
        FLinearColor(0.28f, 0.1f, 0.1f, 0.95f), 13);
    ExitButton->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildRow(TopRow, ExitButton, 0.0f);
    PlacePanel(RootCanvas, TopBar, FAnchors(0.0f, 0.0f, 1.0f, 0.0f), FMargin(16.0f, 16.0f, 16.0f, 64.0f));

    // Left library panel.
    UBorder* LeftPanel = MakeBuildPanel(WidgetTree, TEXT("BuildLibraryPanel"), Style.PanelColor, 12.0f);
    LibraryPanel = LeftPanel;
    UVerticalBox* LeftColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(),
        TEXT("BuildLibraryColumn"));
    LeftPanel->SetContent(LeftColumn);
    LibraryHeaderText = MakeBuildText(WidgetTree, TEXT("LibraryHeader"), 16, Style.AccentColor);
    AddBuildColumnRow(LeftColumn, LibraryHeaderText, 8.0f);

    NameInput = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(),
        TEXT("BuildNameInput"));
    NameInput->SetHintText(FText::FromString(BTB_LABEL("Build.DesignName")));
    NameInput->SetForegroundColor(Style.TextColor);
    auto NameStyle = NameInput->GetWidgetStyle();
    const FButtonStyle& Field = UBTBUISettings::ButtonStyle();
    NameStyle.SetBackgroundImageNormal(Field.Normal);
    NameStyle.SetBackgroundImageHovered(Field.Hovered);
    NameStyle.SetBackgroundImageFocused(Field.Pressed);
    NameStyle.SetForegroundColor(Style.TextColor);
    NameStyle.SetFocusedForegroundColor(Style.TextColor);
    NameStyle.SetTextStyle(FTextBlockStyle(NameStyle.TextStyle)
        .SetFont(BTB::UI::Font("Regular", 15)));
    NameStyle.SetPadding(FMargin(10, 8));
    NameInput->SetWidgetStyle(NameStyle);
    AddBuildColumnRow(LeftColumn, NameInput, 8.0f);

    UHorizontalBox* FileRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
        TEXT("BuildFileRow"));
    const TCHAR* FileCommands[4] = {TEXT("New"), TEXT("Rename"), TEXT("Duplicate"), TEXT("DeleteDesign")};
    const TCHAR* FileLabels[4] = {BTB_LABEL("Build.New"), BTB_LABEL("Build.Rename"), BTB_LABEL("Build.Copy"), BTB_LABEL("Build.Delete")};
    for (int32 Index = 0; Index < 4; ++Index)
    {
        UBTBBuildEntryButton* Button = MakeEntry(FString::Printf(TEXT("FileButton%d"), Index), FileCommands[Index],
            FileLabels[Index], FLinearColor(0.08f, 0.14f, 0.2f, 0.95f), 11);
        Button->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
        FButtonStyle Compact = UBTBUISettings::ButtonStyle();
        Compact.SetNormalPadding(FMargin(3, 6)).SetPressedPadding(FMargin(3, 7, 3, 5));
        Button->SetStyle(Compact);
        AddBuildRow(FileRow, Button, 3.0f, true);
    }
    AddBuildColumnRow(LeftColumn, FileRow, 10.0f);
    BuildVehicleGeneration(LeftColumn);
    USizeBox* PreviewBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),
        TEXT("BuildLibraryPreviewBox"));
    PreviewBox->SetHeightOverride(104.0f);
    LibraryPreview = WidgetTree->ConstructWidget<UBTBMenuDesignPreview>(
        UBTBMenuDesignPreview::StaticClass(), TEXT("BuildLibraryPreview"));
    LibraryPreview->SetVisibility(ESlateVisibility::HitTestInvisible);
    PreviewBox->SetContent(LibraryPreview);
    AddBuildColumnRow(LeftColumn, PreviewBox, 4.0f);
    LibraryPreviewStatus = MakeBuildText(WidgetTree, TEXT("BuildLibraryPreviewStatus"), 12, Style.MutedColor);
    LibraryPreviewStatus->SetAutoWrapText(true);
    AddBuildColumnRow(LeftColumn, LibraryPreviewStatus, 4.0f);
    UTextBlock* ListLabel = MakeBuildText(WidgetTree, TEXT("LibraryListLabel"), 13, Style.MutedColor);
    ListLabel->SetText(FText::FromString(BTB_LABEL("Build.SavedDesignsClickToOpen")));
    AddBuildColumnRow(LeftColumn, ListLabel, 4.0f);

    DesignList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("BuildDesignList"));
    UVerticalBoxSlot* DesignListSlot = AddBuildColumnRow(LeftColumn, DesignList, 0.0f);
    DesignListSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    PlacePanel(RootCanvas, LeftPanel, FAnchors(0.0f, 0.0f, 0.0f, 1.0f), FMargin(16.0f, 92.0f, 340.0f, 136.0f));

    // Right palette / tools / statistics panel.
    UBorder* RightPanel = MakeBuildPanel(WidgetTree, TEXT("BuildPalettePanel"), Style.PanelColor, 12.0f);
    PalettePanel = RightPanel;
    UVerticalBox* RightColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(),
        TEXT("BuildPaletteColumn"));
    auto* PaletteScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("BuildPaletteScroll"));
    PaletteScroll->AddChild(RightColumn);
    RightPanel->SetContent(PaletteScroll);
    UTextBlock* PartHeader = MakeBuildText(WidgetTree, TEXT("PaletteHeader"), 16, Style.AccentColor);
    PartHeader->SetText(FText::FromString(BTB_LABEL("Build.PartPalette")));
    AddBuildColumnRow(RightColumn, PartHeader, 6.0f);

    for (int32 Start = 0; Start < 6; Start += 3)
    {
        auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        for (int32 Index = Start; Index < Start + 3; ++Index)
        {
            auto* Button = MakeEntry(TEXT("PartCategory"), FString::FromInt(Index), CategoryLabel(Index),
                Style.PanelColor, 10);
            Button->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandlePartCategoryClicked);
            CategoryButtons.Add(Button);
            AddBuildRow(Row, Button, 3.0f, true);
        }
        AddBuildColumnRow(RightColumn, Row, 4.0f);
    }



    PartList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("BuildPartList"));
    USizeBox* PartSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BuildPartSize"));
    PartSize->SetHeightOverride(250.0f);
    PartSize->SetContent(PartList);
    AddBuildColumnRow(RightColumn, PartSize, 10.0f);

    UTextBlock* ToolHeader = MakeBuildText(WidgetTree, TEXT("ToolHeader"), 14, Style.AccentColor);
    ToolHeader->SetText(FText::FromString(BTB_LABEL("Build.Tool")));
    AddBuildColumnRow(RightColumn, ToolHeader, 4.0f);
    UHorizontalBox* ToolRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
        TEXT("BuildToolRow"));
    const TCHAR* ToolLabels[] = {BTB_LABEL("Build.Select"), BTB_LABEL("Build.Move"), BTB_LABEL("Build.Rotate")};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ToolLabels); ++Index)
    {
        UBTBBuildEntryButton* Button = MakeEntry(FString::Printf(TEXT("ToolButton%d"), Index),
            FString::FromInt(Index), ToolLabels[Index], FLinearColor(0.08f, 0.14f, 0.2f, 0.95f), 11);
        Button->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleToolEntryClicked);
        ToolButtons.Add(Button);
        AddBuildRow(ToolRow, Button, 3.0f, true);
    }
    AddBuildColumnRow(RightColumn, ToolRow, 8.0f);

    UHorizontalBox* ActionRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
        TEXT("BuildActionRow"));
    const TCHAR* ActionCommands[] = {TEXT("Undo"), TEXT("Redo"), TEXT("Delete")};
    const TCHAR* ActionLabels[] = {BTB_LABEL("Build.Undo"), BTB_LABEL("Build.Redo"), BTB_LABEL("Build.Delete")};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ActionCommands); ++Index)
    {
        UBTBBuildEntryButton* Button = MakeEntry(FString::Printf(TEXT("ActionButton%d"), Index),
            ActionCommands[Index], ActionLabels[Index], FLinearColor(0.08f, 0.14f, 0.2f, 0.95f), 11);
        Button->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
        AddBuildRow(ActionRow, Button, 3.0f, true);
        if (Index == 2)
        {
            DeleteBlockButton = Button;
        }
    }
    AddBuildColumnRow(RightColumn, ActionRow, 4.0f);
    auto* SelectAll = MakeEntry(TEXT("SelectAllButton"), TEXT("SelectAll"), BTB_LABEL("Build.SelectAllCtrlA"),
        Style.AccentColor, 12);
    SelectAll->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildColumnRow(RightColumn, SelectAll, 8.0f);

    HangarResizePanel = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("HangarResizePanel"));
    HangarSizeText = MakeBuildText(WidgetTree, TEXT("HangarSizeText"), 11, FLinearColor::White);
    AddBuildColumnRow(HangarResizePanel, HangarSizeText, 3.0f);
    // Design axes are forward, right and up. Display the matching player-facing dimension.
    const TCHAR* Dimensions[] = {BTB_LABEL("Build.Depth"), BTB_LABEL("Build.Width"), BTB_LABEL("Build.Height")};
    for (int32 Axis = 0; Axis < UE_ARRAY_COUNT(Dimensions); ++Axis)
    {
        auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        for (int32 Direction = 0; Direction < 2; ++Direction)
        {
            const FString Payload = FString::Printf(TEXT("HangarResize%d"), Axis * 2 + Direction);
            const FString Label = FString::Printf(TEXT("%s %s2 m"), Dimensions[Axis], Direction == 0 ? TEXT("-") : TEXT("+"));
            auto* Button = MakeEntry(Payload, Payload, Label, FLinearColor(0.08f, 0.14f, 0.2f, 0.95f), 11);
            Button->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
            AddBuildRow(Row, Button, 3.0f, true);
        }
        AddBuildColumnRow(HangarResizePanel, Row, 3.0f);
    }
    HangarDoorButton = MakeEntry(TEXT("HangarDoor"), TEXT("HangarDoor"), BTB_LABEL("Build.DoorFront"),
        FLinearColor(0.08f, 0.14f, 0.2f, 0.95f), 11);
    HangarDoorButton->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildColumnRow(HangarResizePanel, HangarDoorButton, 3.0f);
    AddBuildColumnRow(RightColumn, HangarResizePanel, 8.0f);
    OutpostButton = MakeEntry(TEXT("OpenOutpost"), TEXT("OpenOutpost"), BTB_LABEL("Build.OutpostGarrison"),
        FLinearColor(0.08f, 0.14f, 0.2f, 0.95f), 11);
    OutpostButton->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildColumnRow(RightColumn, OutpostButton, 8.0f);

    UHorizontalBox* DebugRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
        TEXT("BuildDebugRow"));
    DebugCheck = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("BuildDebugCheck"));
    DebugCheck->SetIsChecked(true);
    DebugCheck->OnCheckStateChanged.AddDynamic(this, &UBTBBuildWidget::HandleDebugChanged);
    AddBuildRow(DebugRow, DebugCheck, 6.0f);
    UTextBlock* DebugLabel = MakeBuildText(WidgetTree, TEXT("BuildDebugLabel"), 13, Style.MutedColor);
    DebugLabel->SetText(FText::FromString(BTB_LABEL("Build.DebugGrid")));
    DebugLabel->SetAutoWrapText(false);
    AddBuildRow(DebugRow, DebugLabel, 0.0f);


    auto* DebugToggle = MakeEntry(TEXT("ToggleDebugPanel"), TEXT("ToggleDebugPanel"), BTB_LABEL("Build.DebugOptionsF2"),
        FLinearColor(0.08f, 0.14f, 0.2f, 0.95f), 12);
    DebugToggle->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildColumnRow(RightColumn, DebugToggle, 4.0f);
    DebugPanel = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("BuildDiagnostics"));
    AddBuildColumnRow(DebugPanel, DebugRow, 6.0f);
    auto* DiagnosticHint = MakeBuildText(WidgetTree, TEXT("BuildDiagnosticHint"), 11, Style.MutedColor);
    DiagnosticHint->SetText(FText::FromString(BTB_LABEL("Build.DesignPreviewAllLoadsRequested")));
    AddBuildColumnRow(DebugPanel, DiagnosticHint, 3.0f);
    DiagnosticButtons.Reset();
    for (int32 Index = 0; Index < static_cast<int32>(EBTBWorkshopDiagnostic::Count); ++Index)
    {
        const FString Payload = FString::Printf(TEXT("Diagnostic%d"), Index);
        auto* Button = MakeEntry(Payload, Payload, FString(TEXT("[ ]  ")) + DiagnosticLabel(Index),
            FLinearColor(0.08f, 0.14f, 0.2f, 0.95f), 11);
        Button->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
        DiagnosticButtons.Add(Button);
        AddBuildColumnRow(DebugPanel, Button, 2.0f);
    }
    DebugPanel->SetVisibility(ESlateVisibility::Collapsed);
    AddBuildColumnRow(RightColumn, DebugPanel, 2.0f);

    StatsText = MakeBuildText(WidgetTree, TEXT("BuildStats"), 13, Style.TextColor);
    AddBuildColumnRow(RightColumn, StatsText, 4.0f);
    CountsText = MakeBuildText(WidgetTree, TEXT("BuildCounts"), 12, Style.MutedColor);
    AddBuildColumnRow(DebugPanel, CountsText, 4.0f);
    HintText = MakeBuildText(WidgetTree, TEXT("BuildHint"), 12, Style.AccentColor);
    PlacePanel(RootCanvas, RightPanel, FAnchors(1.0f, 0.0f, 1.0f, 1.0f), FMargin(-356.0f, 92.0f, 340.0f, 136.0f));

    // Bottom status strip.
    UBorder* BottomBar = MakeBuildPanel(WidgetTree, TEXT("BuildBottomBar"),
        Style.PanelColor, 8.0f);
    UHorizontalBox* BottomRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
        TEXT("BuildBottomRow"));
    BottomBar->SetContent(BottomRow);
    StatusText = MakeBuildText(WidgetTree, TEXT("BuildStatus"), 13, Style.MutedColor);
    AddBuildRow(BottomRow, StatusText, 16.0f, true);
    AddBuildRow(BottomRow, HintText, 0.0f, true);
    PlacePanel(RootCanvas, BottomBar, FAnchors(0.0f, 1.0f, 1.0f, 1.0f), FMargin(16.0f, -76.0f, 16.0f, 60.0f));

    UHorizontalBox* Hotbar = WidgetTree->ConstructWidget<UHorizontalBox>(
        UHorizontalBox::StaticClass(), TEXT("WorkshopHotbar"));
    HotbarParts.SetNum(8);
    HotbarMaterials.SetNum(8);
    for (int32 Index = 0; Index < HotbarParts.Num(); ++Index)
    {
        FString Stored;
        GConfig->GetString(TEXT("BTB.WorkshopHotbar"), *FString::FromInt(Index), Stored, GGameUserSettingsIni);
        // Legacy entries stored the part id alone; slots only gained a finish with structural materials.
        FString Part;
        FString Material;
        if (!Stored.Split(TEXT("|"), &Part, &Material))
        {
            Part = Stored;
            Material.Reset();
        }
        HotbarParts[Index] = Part;
        HotbarMaterials[Index] = Material;
        UBTBBuildEntryButton* HotbarButton = MakeEntry(TEXT("Hotbar"), FString::FromInt(Index), FString(), Style.PanelColor, 12);
        HotbarButton->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleHotbarClicked);
        HotbarButtons.Add(HotbarButton);
        AddBuildRow(Hotbar, HotbarButton, 4.0f, true);
    }
    auto* HotbarSurface = MakeBuildPanel(WidgetTree, TEXT("HotbarSurface"), Style.PanelColor, 0);
    HotbarSurface->SetContent(Hotbar);
    PlacePanel(RootCanvas, HotbarSurface, FAnchors(0.25f, 1.0f, 0.75f, 1.0f), FMargin(0, -122, 0, 40));

    PausePanel = MakeBuildPanel(WidgetTree, TEXT("WorkshopPause"), Style.PanelColor, 12.0f);
    UVerticalBox* PauseActions = WidgetTree->ConstructWidget<UVerticalBox>();
    PausePanel->SetContent(PauseActions);
    auto AddPauseAction = [this, PauseActions, &Style](const TCHAR* Action, const TCHAR* Label)
    {
        UBTBBuildEntryButton* Button = MakeEntry(FString(TEXT("PauseAction")) + Action, Action, Label, Style.PanelColor, 16);
        Button->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
        AddBuildColumnRow(PauseActions, Button);
    };
    AddPauseAction(TEXT("Resume"), BTB_LABEL("Build.Resume"));
    AddPauseAction(TEXT("Settings"), BTB_LABEL("MainMenu.Settings"));
    AddPauseAction(TEXT("Back to Menu"), BTB_LABEL("Build.BackToMenu"));
    PlacePanel(RootCanvas, PausePanel, FAnchors(0.5f, 0.5f), FMargin(0, 0, 280, 184), FVector2D(0.5f, 0.5f));
    PausePanel->SetVisibility(ESlateVisibility::Collapsed);
    BuildOutpostPanel();

    // Toast floats above the world and is hidden until something fails.
    ToastBorder = MakeBuildPanel(WidgetTree, TEXT("BuildToast"), FLinearColor(0.35f, 0.04f, 0.03f, 0.96f), 10.0f);
    ToastText = MakeBuildText(WidgetTree, TEXT("BuildToastText"), 15, FLinearColor(1.0f, 0.86f, 0.8f, 1.0f),
        ETextJustify::Center);
    ToastBorder->SetContent(ToastText);
    ToastBorder->SetVisibility(ESlateVisibility::Collapsed);
    UCanvasPanelSlot* ToastSlot = Cast<UCanvasPanelSlot>(RootCanvas->AddChildToCanvas(ToastBorder));
    ToastSlot->SetAnchors(FAnchors(0.5f, 0.0f, 0.5f, 0.0f));
    ToastSlot->SetAlignment(FVector2D(0.5f, 0.0f));
    ToastSlot->SetPosition(FVector2D(0.0f, 92.0f));
    ToastSlot->SetAutoSize(true);

    if (Workshop)
    {
        RebuildPartPalette();
        RefreshLibrary();
        Refresh();
    }
}

void UBTBBuildWidget::BuildVehicleGeneration(UVerticalBox* Column)
{
    const auto& Style = UBTBUISettings::Get();
    GenerationToggle = MakeEntry(TEXT("VehicleGenerationToggle"), TEXT("ToggleVehicleGeneration"),
        BTB_LABEL("Build.Generation.Open"), Style.PanelColor, 13);
    GenerationToggle->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    GenerationToggle->SetVisibility(ESlateVisibility::Collapsed);
    AddBuildColumnRow(Column, GenerationToggle, 5.0f);

    GenerationPanel = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VehicleGenerationPanel"));
    AddBuildColumnRow(Column, GenerationPanel, 6.0f);
    GenerationPanel->SetVisibility(ESlateVisibility::Collapsed);

    const auto AddField = [&](UHorizontalBox* Row, const TCHAR* Name, const TCHAR* DefaultText)
    {
        auto* Field = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), FName(Name));
        auto FieldStyle = NameInput->GetWidgetStyle();
        FieldStyle.SetPadding(FMargin(5, 3));
        Field->SetWidgetStyle(FieldStyle);
        Field->SetText(FText::FromString(DefaultText));
        if (Row) { AddBuildRow(Row, Field, 3.0f, true); }
        else { AddBuildColumnRow(GenerationPanel, Field, 3.0f); }
        return Field;
    };

    GenerationName = AddField(nullptr, TEXT("VehicleName"), TEXT(""));
    auto* Labels = WidgetTree->ConstructWidget<UHorizontalBox>();
    GenerationSeedLabel = MakeBuildText(WidgetTree, TEXT("VehicleSeedLabel"), 11, Style.MutedColor);
    GenerationTurretsLabel = MakeBuildText(WidgetTree, TEXT("VehicleTurretsLabel"), 11, Style.MutedColor);
    AddBuildRow(Labels, GenerationSeedLabel, 3.0f, true);
    AddBuildRow(Labels, GenerationTurretsLabel, 3.0f, true);
    AddBuildColumnRow(GenerationPanel, Labels, 0.0f);
    auto* NumberRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    GenerationSeed = AddField(NumberRow, TEXT("VehicleSeed"), TEXT("42"));
    GenerationTurrets = AddField(NumberRow, TEXT("VehicleTurrets"), TEXT("2"));
    AddBuildColumnRow(GenerationPanel, NumberRow, 4.0f);

    auto* ActionRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    GenerationClass = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("VehicleClass"));
    GenerationClass->SetMaxListHeight(120.0f);
    AddBuildRow(ActionRow, GenerationClass, 5.0f, true);
    GenerationSubmit = MakeEntry(TEXT("GenerateVehicle"), TEXT("GenerateVehicle"),
        BTB_LABEL("Build.Generation.Submit"), FLinearColor(0.12f, 0.30f, 0.24f, 0.95f), 12);
    GenerationSubmit->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildRow(ActionRow, GenerationSubmit, 0.0f, true);
    AddBuildColumnRow(GenerationPanel, ActionRow, 0.0f);
    RefreshVehicleGeneration();
}

void UBTBBuildWidget::RefreshVehicleGeneration()
{
    if (!GenerationPanel) { return; }
    const bool bAllowed = Workshop &&
        (Workshop->GetTargetKind() == BTB::Build::EBuildTargetKind::PlayerDesign ||
         Workshop->GetTargetKind() == BTB::Build::EBuildTargetKind::EnemyDesign);
    GenerationToggle->SetVisibility(bAllowed ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (!bAllowed) { GenerationPanel->SetVisibility(ESlateVisibility::Collapsed); }
    const FString Lang = BTB::UI::Language();
    if (GenerationLanguage == Lang) { return; }
    GenerationLanguage = Lang;
    GenerationToggle->SetLabel(BTB_LABEL("Build.Generation.Open"));
    GenerationSubmit->SetLabel(BTB_LABEL("Build.Generation.Submit"));
    GenerationName->SetHintText(FText::FromString(BTB_LABEL("Build.Generation.Name")));
    GenerationSeedLabel->SetText(FText::FromString(BTB_LABEL("Build.Generation.Seed")));
    GenerationTurretsLabel->SetText(FText::FromString(BTB_LABEL("Build.Generation.Turrets")));
    const int32 PreferredIndex = GenerationClass->GetSelectedIndex();
    GenerationClass->ClearOptions();
    GenerationClass->AddOption(BTB_LABEL("Build.Generation.Light"));
    GenerationClass->AddOption(BTB_LABEL("Build.Generation.Medium"));
    GenerationClass->AddOption(BTB_LABEL("Build.Generation.Heavy"));
    GenerationClass->SetSelectedIndex(PreferredIndex == INDEX_NONE ? 1 : PreferredIndex);
}

bool UBTBBuildWidget::ReadVehicleGenerationForm(FString& Name, FString& Seed, FString& Turrets, int32& ClassIndex) const
{
    if (!GenerationPanel || !GenerationPanel->IsVisible()) { return false; }
    Name = GenerationName->GetText().ToString().TrimStartAndEnd();
    Seed = GenerationSeed->GetText().ToString().TrimStartAndEnd();
    Turrets = GenerationTurrets->GetText().ToString().TrimStartAndEnd();
    ClassIndex = GenerationClass->GetSelectedIndex();
    return true;
}

void UBTBBuildWidget::BuildOutpostPanel()
{
    const auto& Style = UBTBUISettings::Get();
    OutpostPanel = MakeBuildPanel(WidgetTree, TEXT("OutpostPanel"), Style.PanelColor, 16);
    auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
    OutpostPanel->SetContent(Column);
    OutpostStatus = MakeBuildText(WidgetTree, TEXT("OutpostStatus"), 16, Style.TextColor);
    AddBuildColumnRow(Column, OutpostStatus);
    auto* Examples = WidgetTree->ConstructWidget<UHorizontalBox>();
    OutpostBuildingExample = WidgetTree->ConstructWidget<UComboBoxString>(UBTBChoiceBox::StaticClass(),
        TEXT("OutpostBuildingExample"));
    AddBuildRow(Examples, OutpostBuildingExample, 8, true);
    auto* CopyExample = MakeEntry(TEXT("CopyOutpostExample"), TEXT("CopyOutpostExample"), BTB_LABEL("Build.CopyExample"),
        Style.PanelColor, 12);
    CopyExample->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildRow(Examples, CopyExample);
    AddBuildColumnRow(Column, Examples);
    OutpostDefender = WidgetTree->ConstructWidget<UComboBoxString>(UBTBChoiceBox::StaticClass(), TEXT("OutpostDefender"));
    OutpostDefender->OnSelectionChanged.AddDynamic(this, &UBTBBuildWidget::HandleOutpostSelection);
    AddBuildColumnRow(Column, OutpostDefender);
    OutpostEnemy = WidgetTree->ConstructWidget<UComboBoxString>(UBTBChoiceBox::StaticClass(), TEXT("OutpostEnemy"));
    auto* EnemyActions = WidgetTree->ConstructWidget<UHorizontalBox>();
    AddBuildRow(EnemyActions, OutpostEnemy, 8, true);
    OutpostGenerate = MakeEntry(TEXT("GenerateOutpost"), TEXT("GenerateOutpost"), BTB_LABEL("Build.BuildMatchingBase"),
        Style.PanelColor, 12);
    OutpostGenerate->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildRow(EnemyActions, OutpostGenerate);
    AddBuildColumnRow(Column, EnemyActions);
    OutpostFields.Reset();
    for (const TCHAR* Label : {BTB_LABEL("Build.LocalXM"), BTB_LABEL("Build.LocalYM"), BTB_LABEL("Build.HeightZM"),
        BTB_LABEL("Build.YawDegrees"), BTB_LABEL("Build.ActivationM")})
    {
        auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        const auto FieldName = FName(*FString::Printf(TEXT("OutpostField%d"), OutpostFields.Num()));
        auto* Field = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), FieldName);
        Field->OnTextChanged.AddDynamic(this, &UBTBBuildWidget::HandleOutpostFieldChanged);
        auto* Caption = MakeBuildText(WidgetTree, nullptr, 13, Style.TextColor);
        Caption->SetText(FText::FromString(Label));
        AddBuildRow(Row, Caption, 8, true);
        AddBuildRow(Row, Field, 0, true);
        AddBuildColumnRow(Column, Row);
        OutpostFields.Add(Field);
    }
    auto* Actions = WidgetTree->ConstructWidget<UHorizontalBox>();
    const TCHAR* Commands[] = { TEXT("OutpostApply"), TEXT("OutpostRemove"), TEXT("OutpostToggle"), TEXT("CloseOutpost") };
    const TCHAR* Labels[] = { BTB_LABEL("Build.Save"), BTB_LABEL("Build.Remove"), BTB_LABEL("Build.Disable"), BTB_LABEL("Build.Close") };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Commands); ++Index)
    {
        auto* Button = MakeEntry(Commands[Index], Commands[Index], Labels[Index], Style.PanelColor, 12);
        Button->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
        AddBuildRow(Actions, Button, 4, true);
        if (Index == 2)
        {
            OutpostToggle = Button;
        }
    }
    AddBuildColumnRow(Column, Actions, 0);
    OutpostPreviewHint = MakeBuildText(WidgetTree, TEXT("OutpostPreviewHint"), 12, Style.TextColor);
    AddBuildColumnRow(Column, OutpostPreviewHint);
    PlacePanel(RootCanvas, OutpostPanel, FAnchors(0.5f, 0.5f), FMargin(0, 0, 460, 396), FVector2D(0.5f, 0.5f));
    OutpostPanel->SetVisibility(ESlateVisibility::Collapsed);
}

void UBTBBuildWidget::SetOutpostOpen(bool bOpen)
{
    if (!Workshop || !OutpostPanel)
    {
        return;
    }
    OutpostPanel->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (bOpen)
    {
        OutpostTarget = Workshop->GetCurrentName();
        OutpostBuildingExample->ClearOptions();
        for (const FString& Name : Workshop->ListOutpostBuildingExamples())
        {
            OutpostBuildingExample->AddOption(Name);
        }
        if (OutpostBuildingExample->GetOptionCount() > 0)
        {
            OutpostBuildingExample->SetSelectedIndex(0);
        }
        RefreshOutpostPanel();
    }
    else
    {
        OutpostTarget.Reset();
        if (auto* BuildStage = Stage.Get())
        {
            BuildStage->ClearOutpostPreview();
        }
    }
}

void UBTBBuildWidget::RefreshOutpostPanel()
{
    const auto& Session = Workshop->GetSession();
    const auto& Outpost = Session.GetOutpost();
    const int32 Count = Outpost.IsSet() ? Outpost->Defenders.Num() : 0;
    const int32 Previous = OutpostDefender->GetSelectedIndex();
    const FString PreviousEnemy = OutpostEnemy->GetSelectedOption();
    {
        TGuardValue<bool> Refreshing(bRefreshingOutpost, true);
        OutpostDefender->ClearOptions();
        OutpostDefender->AddOption(BTB_LABEL("Build.AddDefender"));
        for (int32 Index = 0; Index < Count; ++Index)
        {
            OutpostDefender->AddOption(FString::Printf(TEXT("%d. %s"), Index + 1, *Outpost->Defenders[Index].Name));
        }
        OutpostDefender->SetSelectedIndex(FMath::Clamp(Previous, 0, Count));
        OutpostEnemy->ClearOptions();
        for (const FString& Name : Workshop->ListOutpostEnemies())
        {
            OutpostEnemy->AddOption(Name);
        }
        if (OutpostEnemy->GetOptionCount() > 0)
        {
            OutpostEnemy->SetSelectedIndex(FMath::Max(0, OutpostEnemy->FindOptionIndex(PreviousEnemy)));
        }
    }
    OutpostStatus->SetText(FText::FromString(FString::Format(BTB_LABEL("Build.OutpostOf8Defenders"), {FString::Printf(TEXT("%d"), Count),
            FString::Printf(TEXT("%s"), Session.IsOutpostEnabled() ? BTB_LABEL("Build.Active") : BTB_LABEL("Build.Disabled"))})));
    OutpostToggle->SetLabel(Session.IsOutpostEnabled() ? BTB_LABEL("Build.Disable") : BTB_LABEL("Build.Enable"));
    OutpostToggle->SetIsEnabled(Count > 0);
    HandleOutpostSelection(FString(), ESelectInfo::Direct);
}

void UBTBBuildWidget::HandleOutpostSelection(FString Value, ESelectInfo::Type Method)
{
    if (bRefreshingOutpost || !Workshop)
    {
        return;
    }
    const auto& Outpost = Workshop->GetSession().GetOutpost();
    const int32 Index = OutpostDefender->GetSelectedIndex() - 1;
    const auto* Guard = Outpost.IsSet() && Outpost->Defenders.IsValidIndex(Index) ? &Outpost->Defenders[Index] : nullptr;
    OutpostEnemy->SetVisibility(Guard ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    OutpostGenerate->SetVisibility(Guard ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    const TGuardValue<bool> Updating(bRefreshingOutpost, true);
    const FVector Meters = Guard ? Guard->DeploymentCm / 100.0 : FVector(0, 0, 1);
    const double Values[] = { Meters.X, Meters.Y, Meters.Z, Guard ? Guard->YawDegrees : 0.0,
        Outpost.IsSet() ? Outpost->ActivationDistanceCm / 100.0 : 120.0 };
    for (int32 Field = 0; Field < OutpostFields.Num(); ++Field)
    {
        OutpostFields[Field]->SetText(FText::FromString(FString::SanitizeFloat(Values[Field])));
    }
    RefreshOutpostPreview();
}

void UBTBBuildWidget::HandleOutpostFieldChanged(const FText& Text)
{
    if (!bRefreshingOutpost && OutpostPanel && OutpostPanel->IsVisible())
    {
        RefreshOutpostPreview();
    }
}

void UBTBBuildWidget::RefreshOutpostPreview()
{
    auto* BuildStage = Stage.Get();
    if (!BuildStage || !Workshop)
    {
        return;
    }
    const auto& Outpost = Workshop->GetSession().GetOutpost();
    const int32 Index = OutpostDefender->GetSelectedIndex() - 1;
    FVector Deployment;
    double Yaw, Range;
    FString Hint;
    if (Outpost.IsSet() && Outpost->Defenders.IsValidIndex(Index) &&
        ReadOutpostFields(Deployment, Yaw, Range, Hint))
    {
        Hint = BuildStage->ShowOutpostPreview(*Outpost, Index, Deployment, Yaw);
    }
    else
    {
        BuildStage->ClearOutpostPreview();
    }
    OutpostPreviewHint->SetText(FText::FromString(Hint));
}

bool UBTBBuildWidget::ReadOutpostFields(FVector& DeploymentCm, double& Yaw, double& RangeCm, FString& Error) const
{
    double Values[5];
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Values); ++Index)
    {
        const FString Text = OutpostFields[Index]->GetText().ToString().TrimStartAndEnd();
        if (Text.IsEmpty() || !LexTryParseString(Values[Index], *Text) || !FMath::IsFinite(Values[Index]))
        {
            Error = BTB_LABEL("Build.EnterANumberInEachDeploymentAnd");
            return false;
        }
    }
    DeploymentCm = FVector(Values[0], Values[1], Values[2]) * 100.0;
    Yaw = Values[3];
    RangeCm = Values[4] * 100.0;
    return true;
}

UBTBBuildEntryButton* UBTBBuildWidget::MakeEntry(const FString& Name, const FString& Payload, const FString& Label,
    const FLinearColor& Tint, int32 FontSize)
{
    const FName WidgetName(*FString::Printf(TEXT("%s%d"), *Name, EntrySerial++));
    UBTBBuildEntryButton* Button = WidgetTree->ConstructWidget<UBTBBuildEntryButton>(
        UBTBBuildEntryButton::StaticClass(), WidgetName);
    Button->Configure(Payload, Label, Tint, FontSize);
    return Button;
}

void UBTBBuildWidget::RebuildPartPalette()
{
    if (!PartList || !Workshop)
    {
        return;
    }
    PartList->ClearChildren();
    const auto& Style = UBTBUISettings::Get();
    for (int32 Index = 0; Index < CategoryButtons.Num(); ++Index)
    {
        CategoryButtons[Index]->SetSelected(Index == PartCategory);
    }
    for (const FString& PartId : Workshop->GetPartIds())
    {
        const BTB::Design::FDesignPartDefinition* Definition = Workshop->FindPart(PartId);
        if (!Definition || (PartCategory != 0 && GetPartCategory(*Definition) != PartCategory))
        {
            continue;
        }
        FString Label = BTB::Build::FBuildWorkshop::PartDisplayName(*Definition);
        if (Definition->bCockpit)
        {
            Label += BTB_LABEL("Build.Cockpit");
        }
        else if (Definition->bTurret)
        {
            Label += BTB_LABEL("Build.Turret");
        }
        const FLinearColor Tint = Definition->bCockpit
            ? FLinearColor(0.3f, 0.24f, 0.06f, 0.95f)
            : Definition->bTurret ? FLinearColor(0.26f, 0.08f, 0.12f, 0.95f)
                                  : FLinearColor(0.06f, 0.11f, 0.16f, 0.95f);
        UBTBBuildEntryButton* Entry = MakeEntry(TEXT("PartEntry"), PartId, Label, Tint, 12);
        Entry->SetIcon(BTB::PartArt::LoadPartIcon(*Definition));
        Entry->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandlePartEntryClicked);
        PartList->AddChild(Entry);
    }
}

void UBTBBuildWidget::HandlePartCategoryClicked(FString Payload)
{
    int32 Category = INDEX_NONE;
    if (LexTryParseString(Category, *Payload) && CategoryButtons.IsValidIndex(Category) && Category != PartCategory)
    {
        PartCategory = Category;
        RebuildPartPalette();
        PartList->ScrollToStart();
    }
}

void UBTBBuildWidget::HandleWorkshopAction(BTB::Build::EBuildAction Action, int32)
{
    using BTB::Build::EBuildAction;
    if (Action == EBuildAction::TargetChanged || Action == EBuildAction::Saved)
    {
        PendingDeleteName.Reset();
        PreviewedKind.Reset();
        bLibraryHoverPreview = false;
        bLibraryHoverLeft = false;
        RefreshLibrary();
        return;
    }
    // Coalesce autosaves during continuous placement; selection and camera changes never scan disk.
    LibraryRefreshDelay = 0.35f;
}

void UBTBBuildWidget::RefreshLibrary()
{
    LibraryRefreshDelay = -1.0f;
    if (!DesignList || !Workshop)
    {
        return;
    }
    DesignList->ClearChildren();
    DesignEntries.Reset();
    DesignEntryNames.Reset();
    const auto Kind = Workshop->GetTargetKind();
    const TArray<FString> Names = Workshop->ListTargets(Kind);
    if (!PreviewedKind.IsSet() || PreviewedKind.GetValue() != Kind || !Names.Contains(PreviewedDesign))
    {
        const FString& Current = Workshop->GetCurrentName();
        SelectLibraryDesign(Names.Contains(Current) ? Current : FString());
    }
    for (const FString& Name : Names)
    {
        const FString Label = FString::Printf(TEXT("%s\n%s"), *Name,
            *BTB::Build::FBuildLibrary::FormatSize(Workshop->GetLibrary().GetSizeBytes(Workshop->GetTargetKind(),
                Name)));
        // State brushes (preview highlight, loaded marker) are driven by SetState so hover can move the
        // highlight without rebuilding the list; the base tint stays neutral.
        const FLinearColor Tint(0.05f, 0.1f, 0.14f, 0.95f);
        UBTBBuildEntryButton* Entry = MakeEntry(TEXT("DesignEntry"), Name, Label, Tint, 13);
        Entry->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleDesignEntryClicked);
        Entry->OnEntryHovered.AddDynamic(this, &UBTBBuildWidget::HandleDesignEntryHovered);
        Entry->OnEntryUnhovered.AddDynamic(this, &UBTBBuildWidget::HandleDesignEntryUnhovered);
        DesignEntries.Add(Entry);
        DesignEntryNames.Add(Name);
        DesignList->AddChild(Entry);
    }
    ApplyLibraryHighlight();
}

void UBTBBuildWidget::RefreshToolButtons()
{
    if (!Workshop)
    {
        return;
    }
    for (int32 Index = 0; Index < ToolButtons.Num(); ++Index)
    {
        if (ToolButtons[Index])
        {
            const bool bActive = static_cast<int32>(Workshop->GetTool()) == Index;
            ToolButtons[Index]->SetSelected(bActive);
        }
    }

}

void UBTBBuildWidget::RefreshStats()
{
    if (!Workshop || !StatsText)
    {
        return;
    }
    if (const ABTBBuildStage* BuildStage = Stage.Get(); BuildStage && BuildStage->IsRevealingDesign())
    {
        StatsText->SetText(FText::FromString(FString::Format(BTB_LABEL("Build.LoadingBlocksMassTPower"), {FString::Printf(TEXT("%d"), BuildStage->GetRenderedBlockCount()),
            FString::Printf(TEXT("%d"), Workshop->GetSession().GetBlockCount()),
            FString::Printf(TEXT("%.2f"), BuildStage->GetRenderedMassKg() / 1000.0),
            FString::Printf(TEXT("%.0f"), BuildStage->GetRenderedRequiredPower()),
            FString::Printf(TEXT("%.0f"), BuildStage->GetRenderedGeneratorOutput())})));
        return;
    }
    const BTB::Build::FBuildWorkshopStats& Stats = Workshop->GetStats();
    FString Text = FString::Format(BTB_LABEL("Build.BlocksTypesCockpitsMassTDurabilityPower"), {FString::Printf(TEXT("%d"), Stats.BlockCount),
            FString::Printf(TEXT("%d"), Stats.UniquePartTypes),
            FString::Printf(TEXT("%d"), Stats.CockpitCount),
            FString::Printf(TEXT("%.2f"), Stats.MassKg / 1000.0),
            FString::Printf(TEXT("%.0f"), Stats.MaxDurability),
            FString::Printf(TEXT("%.0f"), Stats.RequiredPower),
            FString::Printf(TEXT("%.0f"), Stats.GeneratorOutput)});
    // The source quick build bar details the pending part and the numbers its finish will produce.
    if (Workshop->GetTool() == BTB::Build::EBuildTool::Build)
    {
        if (const auto* Part = Workshop->FindPart(Workshop->GetPendingPartId()))
        {
            const FString Name = BTB::Build::FBuildWorkshop::PartDisplayName(*Part);
            const FVector Cells(Part->GridSizeCells);
            if (BTB::Design::SupportsStructuralMaterial(*Part))
            {
                const auto Properties = BTB::Design::ResolveStructuralProperties(*Part,
                    Workshop->GetPendingMaterialId(), Cells);
                const auto* Material = BTB::Design::FindStructuralMaterial(Workshop->GetPendingMaterialId());
                const FString MaterialLabel = Material ? SurfaceName(Material->Label).ToUpper() : FString(BTB_LABEL("Build.Fixed"));
                Text += FString::Format(BTB_LABEL("Build.HpMassCoins"), {FString::Printf(TEXT("%s"), *Name),
            FString::Printf(TEXT("%s"), *MaterialLabel),
            FString::Printf(TEXT("%.0f"), Properties.Durability),
            FString::Printf(TEXT("%.1f"), Properties.MassKg),
            FString::Printf(TEXT("%lld"), Properties.Coins)});
            }
            else
            {
                Text += FString::Format(BTB_LABEL("Build.ModuleMaterialFixed"), {FString::Printf(TEXT("%s"), *Name)});
            }
        }
    }
    StatsText->SetText(FText::FromString(Text));
}

void UBTBBuildWidget::Refresh()
{
    RefreshVehicleGeneration();
    if (!Workshop || !RootCanvas)
    {
        return;
    }
    RefreshStats();
    const BTB::Build::FBuildActionCounts& Counts = Workshop->GetActionCounts();
    TargetText->SetText(FText::FromString(FString::Printf(TEXT("%s  /  %s"), Workshop->GetTarget().GetDisplayName(),
        *Workshop->GetCurrentName())));
    LibraryHeaderText->SetText(FText::FromString(FString::Format(BTB_LABEL("Build.Library"), {FString::Printf(TEXT("%s"), Workshop->GetTarget().GetDisplayName())})));
    CountsText->SetText(FText::FromString(FString::Format(BTB_LABEL("Build.ActionsCDMRUndoRedo"), {FString::Printf(TEXT("%d"), Counts.Total),
            FString::Printf(TEXT("%d"), Counts.Created),
            FString::Printf(TEXT("%d"), Counts.Deleted),
            FString::Printf(TEXT("%d"), Counts.Moved),
            FString::Printf(TEXT("%d"), Counts.Rotated),
            FString::Printf(TEXT("%d"), Workshop->GetSession().GetUndoCount()),
            FString::Printf(TEXT("%d"), Workshop->GetSession().GetRedoCount())})));

    FString Status = Workshop->IsAllSelected()
        ? FString::Format(BTB_LABEL("Build.SelectedDeleteKeepsCockpitAndCore"), {FString::Printf(TEXT("%d"), Workshop->GetSession().GetBlockCount())})
        : Workshop->GetStatus();
    if (!Workshop->GetLastError().IsEmpty())
    {
        Status += TEXT("  |  ") + Workshop->GetLastError();
    }
    StatusText->SetText(FText::FromString(Status));

    if (NameInput && DisplayedTargetName != Workshop->GetCurrentName())
    {
        DisplayedTargetName = Workshop->GetCurrentName();
        NameInput->SetText(FText::GetEmpty());
    }
    if (DebugCheck && Stage.IsValid())
    {
        bUpdatingDebugCheck = true;
        DebugCheck->SetIsChecked(Stage->IsDebugDrawEnabled());
        bUpdatingDebugCheck = false;
        for (int32 Index = 0; Index < DiagnosticButtons.Num(); ++Index)
        {
            DiagnosticButtons[Index]->SetLabel(FString::Printf(TEXT("[%s]  %s"),
                Stage->IsDiagnosticEnabled(Index) ? TEXT("x") : TEXT(" "), DiagnosticLabel(Index)));
        }
    }
    const auto* SelectedBlock = Workshop->GetSelectedBlock();
    const auto* SelectedPart = SelectedBlock ? Workshop->FindPart(SelectedBlock->PartTypeId) : nullptr;
    const bool bBaseDesign = Workshop->GetTargetKind() == BTB::Build::EBuildTargetKind::BaseDesign;
    const bool bHangar = bBaseDesign && SelectedPart && SelectedPart->bHangar;
    DeleteBlockButton->SetVisibility(SelectedBlock ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
    HangarResizePanel->SetVisibility(bHangar ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (bHangar)
    {
        const auto& Size = SelectedBlock->Dimensions;
        HangarSizeText->SetText(FText::FromString(FString::Format(BTB_LABEL("Build.HangarInteriorWDHM"), {FString::Printf(TEXT("%d"), FMath::Max(1, Size.Y - 2)),
            FString::Printf(TEXT("%d"), FMath::Max(1, Size.X - 2)),
            FString::Printf(TEXT("%d"), FMath::Max(1, Size.Z - 2))})));
        if (HangarDoorButton)
        {
            HangarDoorButton->SetLabel(SelectedBlock->HangarEntrance.Get(BTB::Siege::EHangarEntrance::Front) == BTB::Siege::EHangarEntrance::Roof
                ? BTB_LABEL("Build.DoorRoof") : BTB_LABEL("Build.DoorFront"));
        }
    }
    const bool bBuilding = Workshop->GetTargetKind() == BTB::Build::EBuildTargetKind::BuildingDesign;
    OutpostButton->SetVisibility(bBuilding ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (OutpostPanel->IsVisible() && (!bBuilding || OutpostTarget != Workshop->GetCurrentName()))
    {
        SetOutpostOpen(false);
    }
    RefreshHotbar();
    RefreshToolButtons();
}

void UBTBBuildWidget::SetHint(const FString& InHint)
{
    if (HintText)
    {
        HintText->SetText(FText::FromString(InHint));
    }
}

void UBTBBuildWidget::SetToast(const FString& InToast, bool bError)
{
    if (!ToastBorder || !ToastText)
    {
        return;
    }
    ToastText->SetText(FText::FromString(InToast));
    ToastBorder->SetBrushColor(bError ? FLinearColor(0.35f, 0.04f, 0.03f, 0.96f)
                                      : FLinearColor(0.03f, 0.18f, 0.12f, 0.96f));
    ToastBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UBTBBuildWidget::ClearToast()
{
    if (ToastBorder)
    {
        ToastBorder->SetVisibility(ESlateVisibility::Collapsed);
    }
}

void UBTBBuildWidget::EmitIntent(FName Intent, const FString& Value, int32 Index)
{
    OnIntent.Broadcast(Intent, Value, Index);
}

void UBTBBuildWidget::HandleDesignEntryClicked(FString Payload)
{
    PendingDeleteName.Reset();
    bLibraryHoverPreview = false;
    bLibraryHoverLeft = false;
    // The controller validates before replacing the current session, so broken files remain recoverable.
    EmitIntent(TEXT("LoadDesign"), Payload);
}

void UBTBBuildWidget::HandleDesignEntryHovered(FString Name)
{
    bLibraryHoverPreview = true;
    bLibraryHoverLeft = false;
    SelectLibraryDesign(Name);
}

void UBTBBuildWidget::HandleDesignEntryUnhovered(FString Name)
{
    bLibraryHoverLeft = true;
}

void UBTBBuildWidget::ApplyLibraryHighlight()
{
    if (!Workshop)
    {
        return;
    }
    const FString Current = Workshop->GetCurrentName();
    for (int32 Index = 0; Index < DesignEntries.Num() && Index < DesignEntryNames.Num(); ++Index)
    {
        UBTBBuildEntryButton* Entry = DesignEntries[Index];
        if (!Entry)
        {
            continue;
        }
        const FString& Name = DesignEntryNames[Index];
        Entry->SetState(Name.Equals(PreviewedDesign, ESearchCase::CaseSensitive),
            Name.Equals(Current, ESearchCase::CaseSensitive));
    }
}

void UBTBBuildWidget::SelectLibraryDesign(FString Name)
{
    PreviewedDesign = Name;
    PreviewedKind = Workshop->GetTargetKind();
    ApplyLibraryHighlight();
    BTB::Design::FDesignDocument Design;
    FString Error;
    const bool bReadable = !Name.IsEmpty() && Workshop->GetLibrary().Load(PreviewedKind.GetValue(),
        Name, Workshop->GetCatalog(), Design, Error);

    if (bReadable)
    {
        LibraryPreview->SetDesign(Design);
        LibraryPreviewStatus->SetText(FText::FromString(FString::Format(BTB_LABEL("Build.Parts"), {FString::Printf(TEXT("%s"), *Name),
            FString::Printf(TEXT("%d"), Design.Parts.Num())})));
    }
    else
    {
        LibraryPreview->Clear();
        LibraryPreviewStatus->SetText(FText::FromString(Name.IsEmpty() ? BTB_LABEL("Build.SelectASavedTarget")
            : FString::Printf(TEXT("%s  |  %s"), *Name, *Error)));
    }
}

void UBTBBuildWidget::HandleStructuralMaterial(FString Label, ESelectInfo::Type)
{
    for (const auto& Material : BTB::Design::StructuralMaterials())
    {
        if (Label.StartsWith(SurfaceName(Material.Label), ESearchCase::CaseSensitive))
        {
            EmitIntent(TEXT("StructuralMaterial"), Material.Id);
            return;
        }
    }
}

void UBTBBuildWidget::HandlePartEntryClicked(FString Payload)
{
    EmitIntent(TEXT("Part"), Payload);
}

void UBTBBuildWidget::HandleKindEntryClicked(FString Payload)
{
    PendingDeleteName.Reset();
    EmitIntent(TEXT("TargetKind"), FString(), FCString::Atoi(*Payload));
}

void UBTBBuildWidget::HandleToolEntryClicked(FString Payload)
{
    EmitIntent(TEXT("Tool"), FString(), FCString::Atoi(*Payload));
}

void UBTBBuildWidget::ToggleDiagnosticPanel()
{
    if (DebugPanel)
    {
        DebugPanel->SetVisibility(DebugPanel->GetVisibility() == ESlateVisibility::Collapsed
            ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        Refresh();
    }
}

void UBTBBuildWidget::HandleCommandEntryClicked(FString Payload)
{
    if (Payload == TEXT("ToggleDebugPanel"))
    {
        ToggleDiagnosticPanel();
        return;
    }
    if (Payload.RemoveFromStart(TEXT("Diagnostic")) && Stage.IsValid())
    {
        const int32 Index = FCString::Atoi(*Payload);
        Stage->SetDiagnosticEnabled(Index, !Stage->IsDiagnosticEnabled(Index));
        Refresh();
        return;
    }
    if (Payload.RemoveFromStart(TEXT("HangarResize")))
    {
        EmitIntent(TEXT("HangarResize"), FString(), FCString::Atoi(*Payload));
        return;
    }
    if (Payload == TEXT("HangarDoor"))
    {
        EmitIntent(TEXT("HangarDoor"));
        return;
    }
    if (Payload == TEXT("ToggleVehicleGeneration"))
    {
        if (GenerationToggle->IsVisible())
        {
            GenerationPanel->SetVisibility(GenerationPanel->IsVisible() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
        }
        return;
    }
    if (Payload == TEXT("OpenOutpost") || Payload == TEXT("CloseOutpost"))
    {
        SetOutpostOpen(Payload == TEXT("OpenOutpost"));
        return;
    }
    if (Payload == TEXT("CopyOutpostExample"))
    {
        EmitIntent(FName(*Payload), OutpostBuildingExample->GetSelectedOption());
        return;
    }
    if (Payload == TEXT("GenerateOutpost"))
    {
        EmitIntent(FName(*Payload), OutpostEnemy->GetSelectedOption());
        return;
    }
    if (Payload == TEXT("OutpostApply") || Payload == TEXT("OutpostRemove") || Payload == TEXT("OutpostToggle"))
    {
        const int32 DefenderIndex = OutpostDefender->GetSelectedIndex() - 1;
        const int32 PreviousGuardCount = OutpostDefender->GetOptionCount() - 1;
        EmitIntent(FName(*Payload), DefenderIndex < 0 ? OutpostEnemy->GetSelectedOption() : FString(), DefenderIndex);
        const auto& Outpost = Workshop->GetSession().GetOutpost();
        if (!ToastBorder->IsVisible())
        {
            RefreshOutpostPanel();
            if (Payload == TEXT("OutpostApply") && Outpost.IsSet() && Outpost->Defenders.Num() > PreviousGuardCount)
            {
                OutpostDefender->SetSelectedIndex(Outpost->Defenders.Num());
            }
        }
        return;
    }
    if (Payload == TEXT("Menu") || Payload == TEXT("Resume"))
    {
        Back();
        return;
    }
    if (Payload == TEXT("Back to Menu"))
    {
        EmitIntent(TEXT("Exit"));
        return;
    }
    if (Payload == TEXT("DeleteDesign") && Workshop)
    {
        if (PendingDeleteName != Workshop->GetCurrentName() || PendingDeleteName.IsEmpty())
        {
            PendingDeleteName = Workshop->GetCurrentName();
            SetToast(FString::Format(BTB_LABEL("Build.DeletePressDeleteAgainToConfirmOr"), {FString::Printf(TEXT("%s"), *PendingDeleteName)}), true);
            return;
        }
        const FString ConfirmedName = MoveTemp(PendingDeleteName);
        PendingDeleteName.Reset();
        EmitIntent(TEXT("DeleteDesign"), ConfirmedName);
        return;
    }
    PendingDeleteName.Reset();
    if (Payload == TEXT("New") || Payload == TEXT("Rename"))
    {
        EmitIntent(*Payload, GetNameInput());
        return;
    }
    EmitIntent(*Payload);
}

void UBTBBuildWidget::HandleDebugChanged(bool bChecked)
{
    if (bUpdatingDebugCheck)
    {
        return;
    }
    EmitIntent(TEXT("ToggleDebug"), FString(), bChecked ? 1 : 0);
}

FString UBTBBuildWidget::GetNameInput() const
{
    return NameInput ? NameInput->GetText().ToString() : FString();
}

bool UBTBBuildWidget::IsTextInputFocused() const
{
    if (GenerationPanel && GenerationPanel->IsVisible())
    {
        for (const UEditableTextBox* Field : {GenerationName.Get(), GenerationSeed.Get(), GenerationTurrets.Get()})
        {
            if (Field->HasKeyboardFocus() || Field->HasFocusedDescendants()) { return true; }
        }
        if (GenerationClass->HasKeyboardFocus() || GenerationClass->HasFocusedDescendants() || GenerationClass->IsOpen())
        { return true; }
    }
    for (const UEditableTextBox* Field : OutpostFields)
    {
        if (Field->HasKeyboardFocus() || Field->HasFocusedDescendants())
        {
            return true;
        }
    }
    return NameInput && (NameInput->HasKeyboardFocus() || NameInput->HasFocusedDescendants());
}

void UBTBBuildWidget::Back()
{
    if (GenerationPanel && GenerationPanel->IsVisible())
    {
        GenerationPanel->SetVisibility(ESlateVisibility::Collapsed);
        return;
    }
    if (OutpostPanel && OutpostPanel->IsVisible())
    {
        SetOutpostOpen(false);
        return;
    }
    PendingDeleteName.Reset();
    ClearToast();
    if (!PausePanel->IsVisible() && Workshop && Workshop->IsAllSelected())
    {
        Workshop->ClearSelection();
        return;
    }
    PausePanel->SetVisibility(PausePanel->IsVisible() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
}

void UBTBBuildWidget::RestorePause(const FString& DraftName)
{
    NameInput->SetText(FText::FromString(DraftName));
    PausePanel->SetVisibility(ESlateVisibility::Visible);
}

bool UBTBBuildWidget::BlocksWorldInput() const
{
    if (IsTextInputFocused() || (PausePanel && PausePanel->IsVisible()) || (OutpostPanel && OutpostPanel->IsVisible()))
    {
        return true;
    }
    if (!FSlateApplication::IsInitialized())
    {
        return false;
    }
    const FVector2D CursorPosition = FSlateApplication::Get().GetCursorPos();
    const UWidget* Panels[] = { PalettePanel, LibraryPanel,
        WidgetTree->FindWidget(TEXT("BuildTopBar")), WidgetTree->FindWidget(TEXT("WorkshopHotbar")) };
    for (const UWidget* Panel : Panels)
    {
        if (Panel && Panel->IsVisible() && Panel->GetCachedGeometry().IsUnderLocation(CursorPosition))
        {
            return true;
        }
    }
    return false;
}

void UBTBBuildWidget::HandleHotbarClicked(FString Payload)
{
    UseHotbar(FCString::Atoi(*Payload), false);
}

void UBTBBuildWidget::PersistHotbarSlot(int32 Index)
{
    if (!HotbarParts.IsValidIndex(Index) || !HotbarMaterials.IsValidIndex(Index))
    {
        return;
    }
    const FString Value = HotbarMaterials[Index].IsEmpty()
        ? HotbarParts[Index] : HotbarParts[Index] + TEXT("|") + HotbarMaterials[Index];
    GConfig->SetString(TEXT("BTB.WorkshopHotbar"), *FString::FromInt(Index), *Value, GGameUserSettingsIni);
    GConfig->Flush(false, GGameUserSettingsIni);
}

void UBTBBuildWidget::UseHotbar(int32 Index, bool bAssign)
{
    if (!Workshop || !HotbarParts.IsValidIndex(Index) || !HotbarMaterials.IsValidIndex(Index) ||
        (PausePanel && PausePanel->IsVisible()))
    {
        return;
    }
    if (bAssign && Workshop->GetTool() == BTB::Build::EBuildTool::Build)
    {
        const auto* Part = Workshop->FindPart(Workshop->GetPendingPartId());
        if (!Part)
        {
            return;
        }
        HotbarParts[Index] = Part->Id;
        // Only structural blocks carry a finish; the source clears it for fixed modules.
        HotbarMaterials[Index] = BTB::Design::SupportsStructuralMaterial(*Part)
            ? Workshop->GetPendingMaterialId() : FString();
        PersistHotbarSlot(Index);
        RefreshHotbar();
    }
    else if (!bAssign && !HotbarParts[Index].IsEmpty())
    {
        EmitIntent(TEXT("Part"), HotbarParts[Index]);
        if (!HotbarMaterials[Index].IsEmpty())
        {
            EmitIntent(TEXT("StructuralMaterial"), HotbarMaterials[Index]);
        }
    }
}

void UBTBBuildWidget::RefreshHotbar()
{
    for (int32 Index = 0; Index < HotbarButtons.Num(); ++Index)
    {
        FString Id = HotbarParts.IsValidIndex(Index) ? HotbarParts[Index] : FString();
        FString Material = HotbarMaterials.IsValidIndex(Index) ? HotbarMaterials[Index] : FString();
        const auto* Part = Id.IsEmpty() ? nullptr : Workshop->FindPart(Id);
        bool bDirty = false;
        if (Part && !Part->bHangar && Part->GridSizeCells.GetMax() >= 3)
        {
            Part = nullptr;
        }
        if (!Id.IsEmpty() && !Part)
        {
            // The source drops slots whose part or finish no longer resolves.
            HotbarParts[Index].Reset();
            Id.Reset();
            bDirty = true;
        }
        if (!Material.IsEmpty())
        {
            HotbarMaterials[Index].Reset();
            Material.Reset();
            bDirty = true;
        }
        if (bDirty)
        {
            PersistHotbarSlot(Index);
        }
        const bool bStructural = Part && BTB::Design::SupportsStructuralMaterial(*Part);
        const FString PartName = Part ? BTB::Build::FBuildWorkshop::PartDisplayName(*Part) : TEXT("-");
        HotbarButtons[Index]->SetLabel(Material.IsEmpty()
            ? FString::Printf(TEXT("%d  %s"), Index + 1, *PartName)
            : FString::Printf(TEXT("%d  %s · %s"), Index + 1, *PartName, *SurfaceName(Material).ToUpper()));
        const bool bActive = Part && Workshop->GetTool() == BTB::Build::EBuildTool::Build &&
            Workshop->GetPendingPartId() == Id && (!bStructural || Material == Workshop->GetPendingMaterialId());
        HotbarButtons[Index]->SetSelected(bActive);
    }
}

FString UBTBBuildWidget::GetTargetLabel() const
{
    return TargetText ? TargetText->GetText().ToString() : FString();
}

FString UBTBBuildWidget::GetStatusLabel() const
{
    return StatusText ? StatusText->GetText().ToString() : FString();
}

FString UBTBBuildWidget::GetStatsLabel() const
{
    return StatsText ? StatsText->GetText().ToString() : FString();
}

FString UBTBBuildWidget::GetToastLabel() const
{
    return ToastText ? ToastText->GetText().ToString() : FString();
}

FString UBTBBuildWidget::GetHintLabel() const
{
    return HintText ? HintText->GetText().ToString() : FString();
}

void UBTBBuildWidget::ClearHotbarSlot(int32 Index)
{
    if (!HotbarParts.IsValidIndex(Index) || !HotbarMaterials.IsValidIndex(Index) || HotbarParts[Index].IsEmpty())
    {
        return;
    }
    HotbarParts[Index].Reset();
    HotbarMaterials[Index].Reset();
    PersistHotbarSlot(Index);
    RefreshHotbar();
}

FReply UBTBBuildWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    // The source clears a slot with a right click. Slate buttons only consume the left button, so the
    // right press reaches the widget; hit-test the eight slot widgets directly.
    if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
    {
        for (int32 Index = 0; Index < HotbarButtons.Num(); ++Index)
        {
            if (HotbarButtons[Index] &&
                HotbarButtons[Index]->GetCachedGeometry().IsUnderLocation(InMouseEvent.GetScreenSpacePosition()))
            {
                ClearHotbarSlot(Index);
                return FReply::Handled();
            }
        }
    }
    return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UBTBBuildWidget::NativeDestruct()
{
    if (auto* BuildStage = Stage.Get())
    {
        BuildStage->ClearOutpostPreview();
    }
    if (Workshop)
    {
        Workshop->OnChanged.RemoveAll(this);
        Workshop->OnAction.RemoveAll(this);
    }
    Workshop = nullptr;
    Super::NativeDestruct();
}

void UBTBBuildWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
    Super::NativeTick(Geometry, DeltaSeconds);
    // Hover previews a library row until the pointer leaves the list; restore the loaded Design and its
    // highlight once no row is under the cursor. Skipped while a modal panel covers the library.
    const bool bLibraryUsable = Workshop && DesignList && LibraryPanel && LibraryPanel->IsVisible() &&
        !(PausePanel && PausePanel->IsVisible()) && !(OutpostPanel && OutpostPanel->IsVisible());
    if (bLibraryHoverLeft && bLibraryUsable)
    {
        bool bRowStillHovered = false;
        for (const UBTBBuildEntryButton* Entry : DesignEntries)
        {
            if (Entry && Entry->IsHovered())
            {
                bRowStillHovered = true;
                break;
            }
        }
        if (!bRowStillHovered)
        {
            bLibraryHoverLeft = false;
            bLibraryHoverPreview = false;
            const FString Current = Workshop->GetCurrentName();
            const TArray<FString> Names = Workshop->ListTargets(Workshop->GetTargetKind());
            const FString Target = Names.Contains(Current) ? Current : FString();
            if (!PreviewedDesign.Equals(Target, ESearchCase::CaseSensitive) ||
                !PreviewedKind.IsSet() || PreviewedKind.GetValue() != Workshop->GetTargetKind())
            {
                SelectLibraryDesign(Target);
            }
        }
    }
    if (LibraryRefreshDelay >= 0.f && (LibraryRefreshDelay -= DeltaSeconds) <= 0.f)
    {
        if (Workshop && PreviewedDesign == Workshop->GetCurrentName())
        {
            PreviewedKind.Reset();
        }
        RefreshLibrary();
    }
    if (LibraryPanel && LibraryPanel->IsVisible() && LibraryEntranceTime < 0.22f)
    {
        LibraryEntranceTime += DeltaSeconds;
        const float T = FMath::Clamp(LibraryEntranceTime / 0.22f, 0.0f, 1.0f);
        const float Ease = 1.0f - FMath::Pow(1.0f - T, 3.0f);
        LibraryPanel->SetRenderOpacity(Ease);
        LibraryPanel->SetRenderTranslation(FVector2D(-12.0f * (1.0f - Ease), 0));
    }
}
