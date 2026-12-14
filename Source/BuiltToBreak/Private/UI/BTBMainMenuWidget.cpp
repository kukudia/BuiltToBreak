// Builds the main menu and maps each visible Design choice to its validated file.
#include "UI/BTBMainMenuWidget.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBTypography.h"

#include "Design/Parts/PartCatalog.h"
#include "Build/BuildLibrary.h"
#include "Kismet/KismetSystemLibrary.h"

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
#include "UI/BTBHorizon.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "UI/Settings/BTBSettingsWidget.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Siege/BaseDesign.h"
#include "Styling/CoreStyle.h"
#include "UI/BTBUIStyle.h"
#include "Components/ButtonSlot.h"

namespace
{
UTextBlock* MakeMenuText(UWidgetTree* Tree, const TCHAR* Name, int32 Size, const FLinearColor& Color,
    ETextJustify::Type Justify = ETextJustify::Left)
{
    UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
    Text->SetFont(BTB::UI::Font("Regular", Size));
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
    Text->SetFont(BTB::UI::Font("Bold", FontSize));
    Text->SetText(FText::FromString(Label));
    Text->SetJustification(ETextJustify::Center);
    Button->SetContent(Text);
    UBTBUISettings::StyleButton(Button);
    CastChecked<UButtonSlot>(Text->Slot)->SetHorizontalAlignment(HAlign_Left);
    Text->SetColorAndOpacity(Color);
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
    if (BTB::Design::LoadPartCatalog(Catalog, CatalogError))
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
            const TCHAR* Origin = FPaths::IsUnderDirectory(Path, WorkshopDir) ? BTB_TEXT("Workshop", "工坊")
                : FPaths::IsUnderDirectory(Path, SamplesDir) ? BTB_TEXT("Sample", "示例") : BTB_TEXT("Imported", "导入");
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
    AddBase(Fixtures / TEXT("MeridianAirworks.layout.json"), BTB_TEXT("Meridian Airworks  [Example]", "子午线工厂  [示例]"));
    AddBase(Fixtures / TEXT("SiegeBases/StarterBastion.layout.json"), BTB_TEXT("Starter Bastion  [Example]", "初始堡垒  [示例]"));
    AddBase(Fixtures / TEXT("SiegeBases/SkylineLogistics.layout.json"), BTB_TEXT("Skyline Logistics  [Example]", "天际物流  [示例]"));
    AddBase(Fixtures / TEXT("SiegeBases/TwinFoundry.layout.json"), BTB_TEXT("Twin Foundry  [Example]", "双子铸造厂  [示例]"));

    const BTB::Build::FBuildLibrary Library;
    TArray<FString> WorkshopNames;
    FString Error;
    if (Library.List(BTB::Build::EBuildTargetKind::BaseDesign, WorkshopNames, Error))
    {
        for (const FString& Name : WorkshopNames)
        {
            AddBase(Library.GetPath(BTB::Build::EBuildTargetKind::BaseDesign, Name), Name + BTB_TEXT("  [Workshop]", "  [工坊]"));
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
            ? BTB_TEXT("MISSION PAUSED", "任务已暂停")
            : BTB_TEXT("SELECT MODE", "选择模式")));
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
        StatusText->SetText(FText::FromString(BTB_TEXT("No readable Design. Open the Workshop to create or import one.", "没有可用构型，请先在工坊创建或导入。")));
        return;
    }
    const int32 Index = FMath::Max(0, DesignPaths.IndexOfByKey(SelectedDesignPath));
    DesignCombo->SetSelectedIndex(Index);
    HandleDesignChanged(DesignLabels[Index], ESelectInfo::Direct);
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
        RefreshPreview();
    }
}

void UBTBMainMenuWidget::HandleBaseChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    const int32 Index = BaseCombo->FindOptionIndex(SelectedItem);
    SelectedBasePath = BasePaths.IsValidIndex(Index) ? BasePaths[Index] : FString();
    if (SiegeButton && LaunchButton)
    {
        RefreshPreview();
    }
    if (SelectionType != ESelectInfo::Direct)
    {
        PlayUiClick(this);
    }
}

void UBTBMainMenuWidget::SelectExploration()
{
    PlayUiClick(this);
    bSiege = false;
    RefreshPreview();
}

void UBTBMainMenuWidget::SelectSiege()
{
    PlayUiClick(this);
    bSiege = true;
    RefreshPreview();
}

void UBTBMainMenuWidget::HandleQuit()
{
    UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UBTBMainMenuWidget::RefreshPreview()
{
    const auto Visible = ESlateVisibility::Visible;
    const auto Hidden = ESlateVisibility::Collapsed;
    LaunchButton->SetVisibility(bSiege ? Hidden : Visible);
    SiegeButton->SetVisibility(bSiege ? Visible : Hidden);
    BaseCombo->SetVisibility(bSiege ? Visible : Hidden);
    GetWidgetFromName(TEXT("BaseLabel"))->SetVisibility(bSiege ? Visible : Hidden);
    const bool bReadable = DesignPreview->LoadDesign(bSiege ? SelectedBasePath : SelectedDesignPath);
    LaunchButton->SetIsEnabled(!SelectedDesignPath.IsEmpty() && (bSiege || bReadable));
    TrialButton->SetIsEnabled(LaunchButton->GetIsEnabled());
    SiegeButton->SetIsEnabled(LaunchButton->GetIsEnabled() && !SelectedBasePath.IsEmpty() && (!bSiege || bReadable));
    StatusText->SetText(FText::FromString(bReadable
        ? (bSiege ? BTB_TEXT("BASE  /  ", "基地  /  ") : BTB_TEXT("VEHICLE  /  ", "载具  /  ")) + BTB_FORMAT("%d parts", "%d 个部件", DesignPreview->GetPartCount())
        : FString(BTB_TEXT("Could not preview this Design. Check the file and reopen the menu.", "无法预览构型，请检查文件后重新打开菜单。"))));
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

void UBTBMainMenuWidget::HandleSettingsClicked()
{
    PlayUiClick(this);
    if (SettingsPage)
    {
        SettingsPage->RemoveFromParent();
    }
    SettingsPage = CreateWidget<UBTBSettingsWidget>(GetOwningPlayer());
    SettingsPage->Open();
    SettingsPage->OnClose = [this, WasChinese = BTB::UI::Chinese()]()
    {
        SettingsPage->RemoveFromParent();
        if (WasChinese != BTB::UI::Chinese())
        {
            // Recreate translated labels while keeping the controller delegates and selected paths.
            RemoveFromParent();
            WidgetTree = NewObject<UWidgetTree>(this);
            ModeButtons.Reset();
            SettingsPage = nullptr;
            AddToViewport(10);
        }
        SetKeyboardFocus();
    };
    SettingsPage->AddToViewport(100);
    SettingsPage->SetKeyboardFocus();
}

void UBTBMainMenuWidget::NativeConstruct()
{
    Super::NativeConstruct();
    EntranceTime = 0.0f;
}

void UBTBMainMenuWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
    Super::NativeTick(Geometry, DeltaSeconds);
    for (auto Weak : ModeButtons)
    {
        if (auto* Button = Weak.Get())
        {
            const bool bActive = Button->GetIsEnabled() && (Button->IsHovered() || Button->HasKeyboardFocus());
            const float X = FMath::FInterpTo(float(Button->GetRenderTransform().Translation.X),
                bActive ? 12.f : 0.f, DeltaSeconds, 15.f);
            Button->SetRenderTranslation(FVector2D(X, 0));
            Button->SetRenderOpacity(Button->GetIsEnabled() ? 1.f : 0.4f);
        }
    }
    if (MenuContent && EntranceTime < 0.45f)
    {
        EntranceTime += DeltaSeconds;
        const float T = FMath::Clamp(EntranceTime / 0.45f, 0.0f, 1.0f);
        const float Ease = 1.0f - FMath::Pow(1.0f - T, 3.0f);
        MenuContent->SetRenderOpacity(Ease);
        MenuContent->SetRenderTranslation(FVector2D(0, 18.0f * (1.0f - Ease)));
    }
}

void UBTBMainMenuWidget::NativeDestruct()
{
    if (SettingsPage)
    {
        SettingsPage->RemoveFromParent();
    }
    Super::NativeDestruct();
}

TSharedRef<SWidget> UBTBMainMenuWidget::RebuildWidget()
{
    if (!WidgetTree->RootWidget)
    {
        const UBTBUISettings& Style = UBTBUISettings::Get();
        SetIsFocusable(true);
        RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MenuRoot"));
        WidgetTree->RootWidget = RootCanvas;
        auto* Backdrop = CreateWidget<UBTBHorizon>(GetOwningPlayer());
        Backdrop->SetVisibility(ESlateVisibility::HitTestInvisible);
        auto* BackgroundSlot = RootCanvas->AddChildToCanvas(Backdrop);
        BackgroundSlot->SetAnchors(FAnchors(0, 0, 1, 1));
        BackgroundSlot->SetOffsets(FMargin(0));

        // One reference composition scales down for 720p and leaves deliberate space on ultrawide.
        auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
        Scale->SetStretch(EStretch::ScaleToFit);
        auto* ScaleSlot = RootCanvas->AddChildToCanvas(Scale);
        ScaleSlot->SetAnchors(FAnchors(0, 0, 1, 1));
        ScaleSlot->SetOffsets(FMargin(48));
        auto* Frame = WidgetTree->ConstructWidget<USizeBox>();
        Frame->SetWidthOverride(1180);
        Frame->SetHeightOverride(690);
        Scale->SetContent(Frame);
        auto* Layout = WidgetTree->ConstructWidget<UVerticalBox>();
        Frame->SetContent(Layout);
        MenuContent = Frame;

        auto* Brand = MakeMenuText(WidgetTree, TEXT("MenuBrand"), 12, Style.AccentColor);
        Brand->SetText(FText::FromString(BTB_TEXT("B T B     /     F L I G H T    D E C K", "B T B     /     飞行甲板")));
        AddMenuRow(Layout, Brand, 20);
        auto* Body = WidgetTree->ConstructWidget<UHorizontalBox>();
        AddMenuRow(Layout, Body)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        auto* ModeColumn = WidgetTree->ConstructWidget<UVerticalBox>();
        Body->AddChildToHorizontalBox(ModeColumn)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        auto* Title = MakeMenuText(WidgetTree, TEXT("MenuTitle"), 61, Style.TextColor);
        Title->SetFont(BTB::UI::Font("Bold", 61));
        Title->SetText(FText::FromString(TEXT("BUILT TO\nBREAK")));
        AddMenuRow(ModeColumn, Title, 10);
        ModeText = MakeMenuText(WidgetTree, TEXT("ModeText"), 13, Style.MutedColor);
        AddMenuRow(ModeColumn, ModeText, 30);
        auto AddAction = [&](const TCHAR* Name, const TCHAR* Label, const TCHAR* Hint)
        {
            auto* Button = MakeMenuButton(WidgetTree, Name, Label, Style.TextColor, 21);
            ModeButtons.Add(Button);
            auto* Size = WidgetTree->ConstructWidget<USizeBox>();
            Size->SetHeightOverride(54);
            Size->SetContent(Button);
            AddMenuRow(ModeColumn, Size, 7);
            auto* Description = MakeMenuText(WidgetTree, *FString::Printf(TEXT("%sHint"), Name), 12, Style.MutedColor);
            Description->SetText(FText::FromString(Hint));
            AddMenuRow(ModeColumn, Description, 18)->SetPadding(FMargin(16, 0, 0, 18));
            return Button;
        };
        auto* Workshop = AddAction(TEXT("WorkshopButton"), BTB_TEXT("01   BUILD WORKSHOP", "01   建造工坊"), BTB_TEXT("Create or edit a design", "创建或编辑构型"));
        Workshop->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleWorkshopClicked);
        auto* Explore = AddAction(TEXT("ExplorationMode"), BTB_TEXT("02   EXPLORATION", "02   探索"), BTB_TEXT("Explore islands and recover supplies", "探索群岛，回收物资"));
        Explore->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::SelectExploration);
        auto* Siege = AddAction(TEXT("SiegeMode"), BTB_TEXT("03   SIEGE", "03   攻城"), BTB_TEXT("Defend your base with a fleet", "指挥舰队，保卫基地"));
        Siege->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::SelectSiege);
        auto* Utilities = WidgetTree->ConstructWidget<UHorizontalBox>();
        AddMenuRow(ModeColumn, Utilities);
        TrialButton = MakeMenuButton(WidgetTree, TEXT("TrialButton"), BTB_TEXT("FLIGHT TRIAL", "试飞"), Style.MutedColor, 12);
        TrialButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleTrialClicked);
        Utilities->AddChildToHorizontalBox(TrialButton)->SetPadding(FMargin(0, 0, 8, 0));
        auto* SettingsButton = MakeMenuButton(WidgetTree, TEXT("SettingsButton"), BTB_TEXT("SETTINGS", "设置"), Style.AccentColor, 12);
        SettingsButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleSettingsClicked);
        Utilities->AddChildToHorizontalBox(SettingsButton)->SetPadding(FMargin(0, 0, 8, 0));
        auto* Quit = MakeMenuButton(WidgetTree, TEXT("QuitButton"), BTB_TEXT("QUIT GAME", "退出游戏"), Style.MutedColor, 12);
        Quit->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleQuit);
        Utilities->AddChildToHorizontalBox(Quit);
        ResumeButton = MakeMenuButton(WidgetTree, TEXT("ResumeButton"), BTB_TEXT("RESUME MISSION", "继续任务"), Style.AccentColor, 14);
        ResumeButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleResumeClicked);
        ResumeButton->SetVisibility(ESlateVisibility::Collapsed);
        AddMenuRow(ModeColumn, ResumeButton);

        auto* Panel = WidgetTree->ConstructWidget<UBorder>();
        UBTBUISettings::StylePanel(Panel);
        Panel->SetBrushColor(FLinearColor::Transparent);
        Panel->SetPadding(FMargin(4, 16));
        auto* PanelSlot = Body->AddChildToHorizontalBox(Panel);
        PanelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        PanelSlot->SetPadding(FMargin(64, 0, 0, 0));
        auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
        Panel->SetContent(Column);
        auto* DesignLabel = MakeMenuText(WidgetTree, TEXT("DesignLabel"), 12, Style.AccentColor);
        DesignLabel->SetText(FText::FromString(BTB_TEXT("ACTIVE DESIGN", "出战载具")));
        AddMenuRow(Column, DesignLabel, 20);
        DesignCombo = WidgetTree->ConstructWidget<UComboBoxString>(UBTBChoiceBox::StaticClass(), TEXT("DesignCombo"));
        DesignCombo->SetMaxListHeight(320);
        DesignCombo->OnSelectionChanged.AddDynamic(this, &UBTBMainMenuWidget::HandleDesignChanged);
        AddMenuRow(Column, DesignCombo, 14);
        DesignPreview = WidgetTree->ConstructWidget<UBTBMenuDesignPreview>(UBTBMenuDesignPreview::StaticClass(), TEXT("SelectedDesignPreview"));
        DesignPreview->SetVisibility(ESlateVisibility::HitTestInvisible);
        AddMenuRow(Column, DesignPreview, 18)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        StatusText = MakeMenuText(WidgetTree, TEXT("MenuStatus"), 13, Style.MutedColor);
        StatusText->SetAutoWrapText(true);
        AddMenuRow(Column, StatusText, 26);
        auto* BaseLabel = MakeMenuText(WidgetTree, TEXT("BaseLabel"), 12, Style.AccentColor);
        BaseLabel->SetText(FText::FromString(BTB_TEXT("SIEGE  /  HOME BASE", "防守基地")));
        AddMenuRow(Column, BaseLabel, 10);
        BaseCombo = WidgetTree->ConstructWidget<UComboBoxString>(UBTBChoiceBox::StaticClass(), TEXT("BaseCombo"));
        BaseCombo->SetMaxListHeight(280);
        BaseCombo->OnSelectionChanged.AddDynamic(this, &UBTBMainMenuWidget::HandleBaseChanged);
        AddMenuRow(Column, BaseCombo, 14);
        LaunchButton = MakeMenuButton(WidgetTree, TEXT("LaunchButton"), BTB_TEXT("START EXPLORATION", "开始探索"), Style.AccentColor, 16);
        LaunchButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleLaunchClicked);
        AddMenuRow(Column, LaunchButton, 0);
        SiegeButton = MakeMenuButton(WidgetTree, TEXT("SiegeButton"), BTB_TEXT("START SIEGE", "开始攻城"), Style.AccentColor, 16);
        SiegeButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleSiegeClicked);
        AddMenuRow(Column, SiegeButton, 0);
        auto* Footer = MakeMenuText(WidgetTree, TEXT("MenuFooter"), 12, Style.MutedColor);
        Footer->SetText(FText::FromString(TEXT("")));
        AddMenuRow(Layout, Footer, 0);
        SetDesignLibrary(DesignPaths);
        SetPaused(bPaused);
    }
    return Super::RebuildWidget();
}
