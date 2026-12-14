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
    if (!BTB::UI::Chinese())
    {
        return Name;
    }
    if (Name.Equals(TEXT("metal"), ESearchCase::IgnoreCase)) { return TEXT("金属"); }
    if (Name.Equals(TEXT("wood"), ESearchCase::IgnoreCase)) { return TEXT("木材"); }
    if (Name.Equals(TEXT("stone"), ESearchCase::IgnoreCase)) { return TEXT("石材"); }
    if (Name.Equals(TEXT("glass"), ESearchCase::IgnoreCase)) { return TEXT("玻璃"); }
    return Name;
}

const TCHAR* DiagnosticLabel(int32 Index)
{
    const TCHAR* const DiagnosticLabels[] = {BTB_TEXT("POWER COVERAGE", "供电范围"), BTB_TEXT("POWER CONNECTIONS", "电力连接"),
        BTB_TEXT("CONNECTION STATUS", "连接状态"), BTB_TEXT("DURABILITY", "耐久度"), BTB_TEXT("POWER STATUS", "供电状态")};
    static_assert(UE_ARRAY_COUNT(DiagnosticLabels) == static_cast<int32>(EBTBWorkshopDiagnostic::Count));
    return DiagnosticLabels[Index];
}

const TCHAR* CategoryLabel(int32 Index)
{
    const TCHAR* const PartCategories[] = {
    BTB_TEXT("ALL", "全部"), BTB_TEXT("STRUCTURE", "结构"), BTB_TEXT("FLIGHT", "飞行"), BTB_TEXT("POWER", "能源"), BTB_TEXT("COMBAT", "战斗"), BTB_TEXT("SALVAGE", "回收")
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
    TitleText->SetText(FText::FromString(BTB_TEXT("BUILD WORKSHOP", "建造工坊")));
    AddBuildRow(TopRow, TitleText, 18.0f);

    const TCHAR* KindLabels[4] = {BTB_TEXT("DESIGN", "载具"), BTB_TEXT("ENEMY", "敌机"), BTB_TEXT("BUILDING", "建筑"), BTB_TEXT("BASE", "基地")};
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

    UBTBBuildEntryButton* ExitButton = MakeEntry(TEXT("TopExit"), TEXT("Menu"), BTB_TEXT("MENU", "菜单"),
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
    NameInput->SetHintText(FText::FromString(BTB_TEXT("design name", "构型名称")));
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
    const TCHAR* FileLabels[4] = {BTB_TEXT("NEW", "新建"), BTB_TEXT("RENAME", "重命名"), BTB_TEXT("COPY", "复制"), BTB_TEXT("DELETE", "删除")};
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
    ListLabel->SetText(FText::FromString(BTB_TEXT("SAVED DESIGNS  /  CLICK TO OPEN", "已存构型  /  单击打开")));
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
    PartHeader->SetText(FText::FromString(BTB_TEXT("PART PALETTE", "部件库")));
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

    auto* Surface = WidgetTree->ConstructWidget<UComboBoxString>(UBTBChoiceBox::StaticClass(), TEXT("StructuralMaterial"));
    for (const auto& Material : BTB::Design::StructuralMaterials())
    {
        // The source overlay labels each option with its price per cubic metre.
        Surface->AddOption(FString::Printf(TEXT("%s  ·  %d/m³"), *SurfaceName(Material.Label), Material.CoinsPerCell));
    }
    Surface->SetSelectedIndex(0);
    Surface->OnSelectionChanged.AddDynamic(this, &UBTBBuildWidget::HandleStructuralMaterial);
    StructuralMaterialSelector = Surface;
    auto* SurfaceLabel = MakeBuildText(WidgetTree, TEXT("SurfaceLabel"), 11, Style.AccentColor);
    SurfaceLabel->SetText(FText::FromString(BTB_TEXT("MATERIAL FOR NEW STRUCTURAL BLOCKS", "新结构块材质")));
    AddBuildColumnRow(RightColumn, SurfaceLabel, 3.0f);
    AddBuildColumnRow(RightColumn, Surface, 6.0f);

    PartList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("BuildPartList"));
    USizeBox* PartSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BuildPartSize"));
    PartSize->SetHeightOverride(250.0f);
    PartSize->SetContent(PartList);
    AddBuildColumnRow(RightColumn, PartSize, 10.0f);

    UTextBlock* ToolHeader = MakeBuildText(WidgetTree, TEXT("ToolHeader"), 14, Style.AccentColor);
    ToolHeader->SetText(FText::FromString(BTB_TEXT("TOOL", "工具")));
    AddBuildColumnRow(RightColumn, ToolHeader, 4.0f);
    UHorizontalBox* ToolRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
        TEXT("BuildToolRow"));
    const TCHAR* ToolLabels[] = {BTB_TEXT("SELECT", "选择"), BTB_TEXT("MOVE", "移动"), BTB_TEXT("ROTATE", "旋转")};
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
    const TCHAR* ActionLabels[] = {BTB_TEXT("UNDO", "撤销"), BTB_TEXT("REDO", "重做"), BTB_TEXT("DELETE", "删除")};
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
    auto* SelectAll = MakeEntry(TEXT("SelectAllButton"), TEXT("SelectAll"), BTB_TEXT("SELECT ALL    /    CTRL + A", "全选    /    Ctrl + A"),
        Style.AccentColor, 12);
    SelectAll->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildColumnRow(RightColumn, SelectAll, 8.0f);

    HangarResizePanel = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("HangarResizePanel"));
    HangarSizeText = MakeBuildText(WidgetTree, TEXT("HangarSizeText"), 11, FLinearColor::White);
    AddBuildColumnRow(HangarResizePanel, HangarSizeText, 3.0f);
    // Design axes are forward, right and up. Display the matching player-facing dimension.
    const TCHAR* Dimensions[] = {BTB_TEXT("DEPTH", "深"), BTB_TEXT("WIDTH", "宽"), BTB_TEXT("HEIGHT", "高")};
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
    HangarDoorButton = MakeEntry(TEXT("HangarDoor"), TEXT("HangarDoor"), BTB_TEXT("DOOR: FRONT", "入口：正面"),
        FLinearColor(0.08f, 0.14f, 0.2f, 0.95f), 11);
    HangarDoorButton->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildColumnRow(HangarResizePanel, HangarDoorButton, 3.0f);
    AddBuildColumnRow(RightColumn, HangarResizePanel, 8.0f);
    OutpostButton = MakeEntry(TEXT("OpenOutpost"), TEXT("OpenOutpost"), BTB_TEXT("OUTPOST GARRISON", "前哨驻防"),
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
    DebugLabel->SetText(FText::FromString(BTB_TEXT("DEBUG GRID", "调试网格")));
    DebugLabel->SetAutoWrapText(false);
    AddBuildRow(DebugRow, DebugLabel, 0.0f);


    auto* DebugToggle = MakeEntry(TEXT("ToggleDebugPanel"), TEXT("ToggleDebugPanel"), BTB_TEXT("DEBUG OPTIONS  [F2]", "调试选项  [F2]"),
        FLinearColor(0.08f, 0.14f, 0.2f, 0.95f), 12);
    DebugToggle->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildColumnRow(RightColumn, DebugToggle, 4.0f);
    DebugPanel = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("BuildDiagnostics"));
    AddBuildColumnRow(DebugPanel, DebugRow, 6.0f);
    auto* DiagnosticHint = MakeBuildText(WidgetTree, TEXT("BuildDiagnosticHint"), 11, Style.MutedColor);
    DiagnosticHint->SetText(FText::FromString(BTB_TEXT("Design preview / all loads requested", "构型预览 / 所有设备满载")));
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
    for (const TCHAR* Action : { TEXT("Resume"), TEXT("Back to Menu") })
    {
        UBTBBuildEntryButton* Button = MakeEntry(TEXT("PauseAction"), Action, FString(Action) == TEXT("Resume") ? BTB_TEXT("Resume", "继续") : BTB_TEXT("Back to Menu", "返回主菜单"), Style.PanelColor, 16);
        Button->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
        AddBuildColumnRow(PauseActions, Button);
    }
    PlacePanel(RootCanvas, PausePanel, FAnchors(0.5f, 0.5f), FMargin(0, 0, 280, 128), FVector2D(0.5f, 0.5f));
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
    auto* CopyExample = MakeEntry(TEXT("CopyOutpostExample"), TEXT("CopyOutpostExample"), BTB_TEXT("COPY EXAMPLE", "复制示例"),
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
    OutpostGenerate = MakeEntry(TEXT("GenerateOutpost"), TEXT("GenerateOutpost"), BTB_TEXT("BUILD MATCHING BASE", "生成配套基地"),
        Style.PanelColor, 12);
    OutpostGenerate->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleCommandEntryClicked);
    AddBuildRow(EnemyActions, OutpostGenerate);
    AddBuildColumnRow(Column, EnemyActions);
    OutpostFields.Reset();
    for (const TCHAR* Label : {BTB_TEXT("Local X (m)", "局部 X（米）"), BTB_TEXT("Local Y (m)", "局部 Y（米）"), BTB_TEXT("Height Z (m)", "高度 Z（米）"),
        BTB_TEXT("Yaw (degrees)", "偏航角（度）"), BTB_TEXT("Activation (m)", "激活距离（米）")})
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
    const TCHAR* Labels[] = { BTB_TEXT("SAVE", "保存"), BTB_TEXT("REMOVE", "移除"), BTB_TEXT("DISABLE", "禁用"), BTB_TEXT("CLOSE", "关闭") };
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
        OutpostDefender->AddOption(BTB_TEXT("Add defender", "添加守卫"));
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
    OutpostStatus->SetText(FText::FromString(BTB_FORMAT("OUTPOST  /  %d OF 8 DEFENDERS  /  %s", "前哨  /  守卫 %d / 8  /  %s",
        Count, Session.IsOutpostEnabled() ? BTB_TEXT("ACTIVE", "已启用") : BTB_TEXT("DISABLED", "已禁用"))));
    OutpostToggle->SetLabel(Session.IsOutpostEnabled() ? BTB_TEXT("DISABLE", "禁用") : BTB_TEXT("ENABLE", "启用"));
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
            Error = BTB_TEXT("Enter a number in each deployment and activation field.", "请在部署和激活距离栏输入数字。");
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
            Label += BTB_TEXT("  [COCKPIT]", "  [驾驶舱]");
        }
        else if (Definition->bTurret)
        {
            Label += BTB_TEXT("  [TURRET]", "  [炮塔]");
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
    const auto Kind = Workshop->GetTargetKind();
    const TArray<FString> Names = Workshop->ListTargets(Kind);
    if (!PreviewedKind.IsSet() || PreviewedKind.GetValue() != Kind || !Names.Contains(PreviewedDesign))
    {
        const FString& Current = Workshop->GetCurrentName();
        SelectLibraryDesign(Names.Contains(Current) ? Current : FString());
    }
    for (const FString& Name : Names)
    {
        const bool bActive = Name.Equals(PreviewedDesign, ESearchCase::CaseSensitive);
        const FString Label = FString::Printf(TEXT("%s\n%s"), *Name,
            *BTB::Build::FBuildLibrary::FormatSize(Workshop->GetLibrary().GetSizeBytes(Workshop->GetTargetKind(),
                Name)));
        const FLinearColor Tint = bActive ? FLinearColor(0.06f, 0.3f, 0.46f, 0.98f)
                                          : FLinearColor(0.05f, 0.1f, 0.14f, 0.95f);
        UBTBBuildEntryButton* Entry = MakeEntry(TEXT("DesignEntry"), Name, Label, Tint, 13);
        Entry->OnEntryClicked.AddDynamic(this, &UBTBBuildWidget::HandleDesignEntryClicked);
        Entry->OnEntryHovered.AddDynamic(this, &UBTBBuildWidget::SelectLibraryDesign);
        Entry->SetSelected(Name == Workshop->GetCurrentName());
        DesignList->AddChild(Entry);
    }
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
    if (StructuralMaterialSelector)
    {
        // Keep the dropdown on the session's pending finish; this also repairs the index after a
        // rebuild. The resulting echo intent is idempotent.
        const auto Materials = BTB::Design::StructuralMaterials();
        for (int32 Index = 0; Index < Materials.Num(); ++Index)
        {
            if (Workshop->GetPendingMaterialId() == Materials[Index].Id)
            {
                if (StructuralMaterialSelector->GetSelectedIndex() != Index)
                {
                    StructuralMaterialSelector->SetSelectedIndex(Index);
                }
                break;
            }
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
        StatsText->SetText(FText::FromString(BTB_FORMAT("LOADING   BLOCKS %d / %d\nMASS %.2f t\nPOWER %.0f / %.0f", "加载中  部件 %d / %d\n质量 %.2f 吨\n功率 %.0f / %.0f",
            BuildStage->GetRenderedBlockCount(), Workshop->GetSession().GetBlockCount(),
            BuildStage->GetRenderedMassKg() / 1000.0, BuildStage->GetRenderedRequiredPower(),
            BuildStage->GetRenderedGeneratorOutput())));
        return;
    }
    const BTB::Build::FBuildWorkshopStats& Stats = Workshop->GetStats();
    FString Text = BTB_FORMAT("BLOCKS %d   TYPES %d   COCKPITS %d\nMASS %.2f t   DURABILITY %.0f\nPOWER %.0f / %.0f", "部件 %d   种类 %d   驾驶舱 %d\n质量 %.2f 吨   耐久 %.0f\n功率 %.0f / %.0f",
        Stats.BlockCount, Stats.UniquePartTypes, Stats.CockpitCount, Stats.MassKg / 1000.0, Stats.MaxDurability,
        Stats.RequiredPower, Stats.GeneratorOutput);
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
                const FString MaterialLabel = Material ? SurfaceName(Material->Label).ToUpper() : FString(BTB_TEXT("FIXED", "固定"));
                Text += BTB_FORMAT("\n%s · %s   HP %.0f   MASS %.1f   COINS %lld", "\n%s · %s  耐久 %.0f  质量 %.1f  金币 %lld", *Name,
                    *MaterialLabel, Properties.Durability, Properties.MassKg, Properties.Coins);
            }
            else
            {
                Text += BTB_FORMAT("\n%s   MODULE MATERIAL FIXED", "\n%s   模块材质固定", *Name);
            }
        }
    }
    StatsText->SetText(FText::FromString(Text));
}

void UBTBBuildWidget::Refresh()
{
    if (!Workshop || !RootCanvas)
    {
        return;
    }
    RefreshStats();
    const BTB::Build::FBuildActionCounts& Counts = Workshop->GetActionCounts();
    TargetText->SetText(FText::FromString(FString::Printf(TEXT("%s  /  %s"), Workshop->GetTarget().GetDisplayName(),
        *Workshop->GetCurrentName())));
    LibraryHeaderText->SetText(FText::FromString(BTB_FORMAT("LIBRARY  /  %s", "构型库  /  %s",
        Workshop->GetTarget().GetDisplayName())));
    CountsText->SetText(FText::FromString(BTB_FORMAT("ACTIONS %d  C%d D%d M%d R%d   UNDO %d   REDO %d", "操作 %d  建%d 删%d 移%d 转%d   撤销 %d   重做 %d", Counts.Total, Counts.Created, Counts.Deleted,
        Counts.Moved, Counts.Rotated, Workshop->GetSession().GetUndoCount(), Workshop->GetSession().GetRedoCount())));

    FString Status = Workshop->IsAllSelected()
        ? BTB_FORMAT("%d selected   /   Delete keeps cockpit and core", "已选择 %d 个部件  /  删除时保留驾驶舱和核心", Workshop->GetSession().GetBlockCount())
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
        HangarSizeText->SetText(FText::FromString(BTB_FORMAT("Hangar interior  %d W × %d D × %d H m", "机库内部  宽%d × 深%d × 高%d 米",
            FMath::Max(1, Size.Y - 2), FMath::Max(1, Size.X - 2), FMath::Max(1, Size.Z - 2))));
        if (HangarDoorButton)
        {
            HangarDoorButton->SetLabel(SelectedBlock->HangarEntrance.Get(BTB::Siege::EHangarEntrance::Front) == BTB::Siege::EHangarEntrance::Roof
                ? BTB_TEXT("DOOR: ROOF", "入口：顶部") : BTB_TEXT("DOOR: FRONT", "入口：正面"));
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
    // The controller validates before replacing the current session, so broken files remain recoverable.
    EmitIntent(TEXT("LoadDesign"), Payload);
}

void UBTBBuildWidget::SelectLibraryDesign(FString Name)
{
    PreviewedDesign = Name;
    PreviewedKind = Workshop->GetTargetKind();
    BTB::Design::FDesignDocument Design;
    FString Error;
    const bool bReadable = !Name.IsEmpty() && Workshop->GetLibrary().Load(PreviewedKind.GetValue(),
        Name, Workshop->GetCatalog(), Design, Error);

    if (bReadable)
    {
        LibraryPreview->SetDesign(Design);
        LibraryPreviewStatus->SetText(FText::FromString(BTB_FORMAT("%s  |  %d parts", "%s  |  %d 个部件",
            *Name, Design.Parts.Num())));
    }
    else
    {
        LibraryPreview->Clear();
        LibraryPreviewStatus->SetText(FText::FromString(Name.IsEmpty() ? BTB_TEXT("Select a saved target.", "请选择已存构型。")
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
            SetToast(BTB_FORMAT("Delete '%s'? Press DELETE again to confirm or Esc to cancel.", "删除“%s”？再次点击删除确认，Esc 取消。",
                *PendingDeleteName), true);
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
        if (!Id.IsEmpty() && !Part)
        {
            // The source drops slots whose part or finish no longer resolves.
            HotbarParts[Index].Reset();
            Id.Reset();
            bDirty = true;
        }
        if (!Material.IsEmpty() && (!Part || !BTB::Design::SupportsStructuralMaterial(*Part) ||
            !BTB::Design::FindStructuralMaterial(Material)))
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
