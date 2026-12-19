// Select one launch mode and present its saved Design in a single full-screen viewport.
#include "UI/BTBMainMenuWidget.h"
#include "UI/BTBPrompt.h"
#include "Gameplay/Input/BTBShortcuts.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Engine/Texture2D.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBTypography.h"

#include "Design/Parts/PartCatalog.h"
#include "Build/BuildLibrary.h"
#include "Kismet/KismetSystemLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "BTBAudioSubsystem.h"
#include "Design/DesignStore.h"
#include "Components/Button.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/TextBlock.h"
#include "Components/SizeBox.h"
#include "UI/BTBMenuDesignPreview.h"
#include "UI/BTBMenuPreviewMath.h"
#include "Components/Spacer.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScaleBox.h"
#include "UI/Settings/BTBSettingsWidget.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Siege/BaseDesign.h"
#include "UI/BTBUIStyle.h"
#include "Components/ButtonSlot.h"
#include "Brushes/SlateRoundedBoxBrush.h"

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
    int32 FontSize, bool bPrimary = false)
{
    UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), FName(Name));
    UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
        FName(*(FString(Name) + TEXT("Label"))));
    Text->SetFont(BTB::UI::Font("Bold", FontSize));
    Text->SetText(FText::FromString(Label));
    Text->SetJustification(ETextJustify::Center);
    Button->SetContent(Text);
    if (bPrimary)
    {
        UBTBUISettings::StylePrimaryButton(Button);
    }
    else
    {
        UBTBUISettings::StyleButton(Button);
    }
    CastChecked<UButtonSlot>(Text->Slot)->SetHorizontalAlignment(bPrimary ? HAlign_Center : HAlign_Left);
    Text->SetColorAndOpacity(bPrimary ? UBTBUISettings::Get().OnAccentColor : Color);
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
    const FString SamplesDir = FPaths::ProjectDir() / TEXT("Content/Demo/Vehicles");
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
            const TCHAR* Origin = FPaths::IsUnderDirectory(Path, WorkshopDir) ? BTB_LABEL("MainMenu.Workshop")
                : FPaths::IsUnderDirectory(Path, SamplesDir) ? BTB_LABEL("MainMenu.Sample") : BTB_LABEL("MainMenu.Imported");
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
        const FString DefaultPath = FPaths::ConvertRelativePathToFull(SamplesDir / TEXT("02 Vanguard.design.json"));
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
    const FString Fixtures = FPaths::ProjectContentDir() / TEXT("Demo/Bases");
    AddBase(Fixtures / TEXT("Harbor.json"), BTB_LABEL("MainMenu.Harbor2Bays"));
    AddBase(Fixtures / TEXT("Citadel.json"), BTB_LABEL("MainMenu.Citadel4Bays"));
    AddBase(Fixtures / TEXT("Crown.json"), BTB_LABEL("MainMenu.Crown6Bays"));

    const BTB::Build::FBuildLibrary Library;
    TArray<FString> WorkshopNames;
    FString Error;
    if (Library.List(BTB::Build::EBuildTargetKind::BaseDesign, WorkshopNames, Error))
    {
        for (const FString& Name : WorkshopNames)
        {
            AddBase(Library.GetPath(BTB::Build::EBuildTargetKind::BaseDesign, Name), Name + BTB_LABEL("MainMenu.Workshop.2"));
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
            ? BTB_LABEL("MainMenu.MissionPaused")
            : BTB_LABEL("MainMenu.SelectMode")));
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
    if (bHasDesign)
    {
        const int32 Index = FMath::Max(0, DesignPaths.IndexOfByKey(SelectedDesignPath));
        DesignCombo->SetSelectedIndex(Index);
    }
    RefreshPreview();
}

void UBTBMainMenuWidget::HandleDesignChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    if (SelectionType != ESelectInfo::Direct)
    {
        PlayUiClick(this);
    }
    const int32 Index = DesignCombo ? DesignCombo->FindOptionIndex(SelectedItem) : INDEX_NONE;
    if (DesignPaths.IsValidIndex(Index) && SelectedDesignPath != DesignPaths[Index])
    {
        SelectedDesignPath = DesignPaths[Index];
        RefreshPreview();
    }
}

void UBTBMainMenuWidget::HandleBaseChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    const int32 Index = BaseCombo->FindOptionIndex(SelectedItem);
    if (!BasePaths.IsValidIndex(Index) || SelectedBasePath == BasePaths[Index])
    {
        return;
    }
    SelectedBasePath = BasePaths[Index];
    RefreshPreview();
    if (SelectionType != ESelectInfo::Direct)
    {
        PlayUiClick(this);
    }
}

void UBTBMainMenuWidget::SelectExploration()
{
    if (!bSiege)
    {
        return;
    }
    PlayUiClick(this);
    bSiege = false;
    RefreshPreview();
}

void UBTBMainMenuWidget::SelectSiege()
{
    if (bSiege)
    {
        return;
    }
    PlayUiClick(this);
    bSiege = true;
    RefreshPreview();
}

FReply UBTBMainMenuWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Guide && Guide->IsVisible() && Event.GetKey() == BTB::Keys::Primary(TEXT("IA_Menu")))
    {
        ToggleGuide();
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void UBTBMainMenuWidget::ToggleGuide()
{
    if (!Guide)
    {
        const auto& Style = UBTBUISettings::Get();
        auto* Background = WidgetTree->ConstructWidget<UBorder>();
        Background->SetBrushColor(Style.PanelColor.CopyWithNewOpacity(1.f));
        auto* Layer = RootCanvas->AddChildToCanvas(Background);
        Layer->SetAnchors(FAnchors(0, 0, 1, 1));
        Layer->SetOffsets(FMargin(0));
        Layer->SetZOrder(10);
        Guide = Background;
        Guide->SetVisibility(ESlateVisibility::Collapsed);
        auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
        Scale->SetStretch(EStretch::ScaleToFit);
        Background->SetContent(Scale);
        auto* Frame = WidgetTree->ConstructWidget<USizeBox>();
        Frame->SetWidthOverride(1100);
        Frame->SetHeightOverride(640);
        Scale->SetContent(Frame);
        auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
        Frame->SetContent(Column);
        auto* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
        AddMenuRow(Column, Header, 18);
        auto* Title = MakeMenuText(WidgetTree, TEXT("GuideTitle"), 26, Style.AccentColor);
        Title->SetText(FText::FromString(BTB_LABEL("Guide.Title")));
        Header->AddChildToHorizontalBox(Title)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        auto* Back = MakeMenuButton(WidgetTree, TEXT("GuideBack"), BTB_LABEL("Settings.Back"), Style.TextColor, 15);
        Back->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::ToggleGuide);
        Header->AddChildToHorizontalBox(Back);
        auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
        AddMenuRow(Column, Scroll, 0)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        auto Section = [&](const TCHAR* Path, const TCHAR* Heading, std::initializer_list<const TCHAR*> Lines)
        {
            auto* Card = WidgetTree->ConstructWidget<UBorder>();
            Card->SetBrush(FSlateRoundedBoxBrush(Style.SurfaceColor, 10.f));
            Card->SetPadding(FMargin(16));
            Scroll->AddChild(Card);
            auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
            Card->SetContent(Row);
            auto* Photo = WidgetTree->ConstructWidget<UImage>();
            Photo->SetBrushFromTexture(LoadObject<UTexture2D>(nullptr, Path));
            auto* Size = WidgetTree->ConstructWidget<USizeBox>();
            Size->SetWidthOverride(432);
            Size->SetHeightOverride(243);
            Size->SetContent(Photo);
            Row->AddChildToHorizontalBox(Size)->SetVerticalAlignment(VAlign_Center);
            auto* Steps = WidgetTree->ConstructWidget<UVerticalBox>();
            auto* Details = Row->AddChildToHorizontalBox(Steps);
            Details->SetPadding(FMargin(28, 0, 8, 0));
            Details->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            Details->SetVerticalAlignment(VAlign_Center);
            auto* NameLabel = MakeMenuText(WidgetTree, TEXT("None"), 21, Style.AccentColor);
            NameLabel->SetText(FText::FromString(Heading));
            AddMenuRow(Steps, NameLabel, 14);
            for (const TCHAR* Line : Lines)
            {
                auto* Source = MakeMenuText(WidgetTree, TEXT("None"), 16, Style.TextColor);
                AddMenuRow(Steps, BTB::Prompt::Wrap(Source), 9);
                BTB::Prompt::Set(Source, Line);
            }
            auto* Gap = WidgetTree->ConstructWidget<USpacer>();
            Gap->SetSize(FVector2D(1, 14));
            Scroll->AddChild(Gap);
        };
        Section(TEXT("/Game/BTB/UI/Guide/T_GuideWorkshop.T_GuideWorkshop"), BTB_LABEL("Guide.Workshop"),
            {BTB_LABEL("Guide.Place"), BTB_LABEL("Guide.Edit"), BTB_LABEL("Guide.Move"), BTB_LABEL("Guide.History"), BTB_LABEL("Guide.Save")});
        Section(TEXT("/Game/BTB/UI/Guide/T_GuideExploration.T_GuideExploration"), BTB_LABEL("Guide.Flight"),
            {BTB_LABEL("Guide.Launch"), BTB_LABEL("Guide.Steer"), BTB_LABEL("Guide.Stop"), BTB_LABEL("Guide.Fire"), BTB_LABEL("Guide.Cargo")});
        Section(TEXT("/Game/BTB/UI/Guide/T_GuideSiege.T_GuideSiege"), BTB_LABEL("Guide.Siege"),
            {BTB_LABEL("Guide.Base"), BTB_LABEL("Guide.Deploy"), BTB_LABEL("Guide.Pilot"), BTB_LABEL("Guide.View"), BTB_LABEL("Guide.Tools")});
    }
    const bool bOpen = Guide->GetVisibility() == ESlateVisibility::Collapsed;
    MenuContent->SetVisibility(bOpen ? ESlateVisibility::Hidden : ESlateVisibility::Visible);
    Guide->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    GetWidgetFromName(bOpen ? TEXT("GuideBack") : TEXT("GuideButton"))->SetKeyboardFocus();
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
    DesignCombo->SetVisibility(bSiege ? Hidden : Visible);
    GetWidgetFromName(TEXT("DesignLabel"))->SetVisibility(bSiege ? Hidden : Visible);
    TrialButton->SetVisibility(bSiege ? Hidden : Visible);
    BaseCombo->SetVisibility(bSiege ? Visible : Hidden);
    GetWidgetFromName(TEXT("BaseLabel"))->SetVisibility(bSiege ? Visible : Hidden);
    const auto& Style = UBTBUISettings::Get();
    auto Highlight = [this, &Style](FName Name, bool bSelected)
    {
        auto* Button = CastChecked<UButton>(GetWidgetFromName(Name));
        FButtonStyle ButtonStyle = UBTBUISettings::ButtonStyle();
        if (bSelected)
        {
            // Selected keeps a stronger, persistent fill than the hover brush so a hovered-but-not-selected
            // mode can never look like the active selection.
            ButtonStyle.SetNormal(FSlateRoundedBoxBrush(Style.AccentColor.CopyWithNewOpacity(0.28f), Style.CornerRadius,
                Style.AccentColor, 1.5f));
        }
        Button->SetStyle(ButtonStyle);
        CastChecked<UTextBlock>(Button->GetContent())->SetColorAndOpacity(bSelected ? Style.AccentColor : Style.TextColor);
    };
    Highlight(TEXT("ExplorationMode"), !bSiege);
    Highlight(TEXT("SiegeMode"), bSiege);
    // Siege still needs the last chosen vehicle for its defender, but only displays the base.
    const bool bReadable = DesignPreview->LoadDesign(bSiege ? SelectedBasePath : SelectedDesignPath);
    LaunchButton->SetIsEnabled(!SelectedDesignPath.IsEmpty() && (bSiege || bReadable));
    TrialButton->SetIsEnabled(LaunchButton->GetIsEnabled());
    SiegeButton->SetIsEnabled(LaunchButton->GetIsEnabled() && !SelectedBasePath.IsEmpty() && (!bSiege || bReadable));
    if (SelectedDesignPath.IsEmpty())
    {
        StatusText->SetText(FText::FromString(BTB_LABEL("MainMenu.NoReadableDesignOpenTheWorkshopTo")));
        return;
    }
    StatusText->SetText(FText::FromString(bReadable
        ? (bSiege ? BTB_LABEL("MainMenu.Base") : BTB_LABEL("MainMenu.Vehicle")) + FString::Format(BTB_LABEL("MainMenu.Parts"), {FString::Printf(TEXT("%d"), DesignPreview->GetPartCount())})
        : FString(BTB_LABEL("MainMenu.CouldNotPreviewThisDesignCheckThe"))));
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
    SettingsPage->OnClose = [this, PreviousLanguage = BTB::UI::Language()]()
    {
        SettingsPage->RemoveFromParent();
        if (PreviousLanguage != BTB::UI::Language())
        {
            // Recreate translated labels while keeping the controller delegates and selected paths.
            RemoveFromParent();
            WidgetTree = NewObject<UWidgetTree>(this);
            Guide = nullptr;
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
    if (DesignPreview && DesignPreview->GetPartCount() == 0)
    {
        // Reopening after a trial creates a fresh preview world for the same selections.
        RefreshPreview();
    }
}

void UBTBMainMenuWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
    Super::NativeTick(Geometry, DeltaSeconds);
    for (auto Weak : ModeButtons)
    {
        if (auto* Button = Weak.Get())
        {
            const bool bActive = Button->GetIsEnabled() && (Button->IsHovered() || Button->HasKeyboardFocus());
            UTextBlock* Label = Cast<UTextBlock>(Button->GetContent());
            // The button itself stays put; the label carries the hover displacement. Interpolate from
            // the label's current offset, otherwise every tick restarts from zero and only crawls.
            const float Current = Label ? static_cast<float>(Label->GetRenderTransform().Translation.X) : 0.0f;
            const float X = FMath::FInterpTo(Current,
                bActive ? 12.f : 0.f, DeltaSeconds, 15.f);
            // Nudge the label, not the pill: translating the whole button moves its Slate hit region
            // with it, which offsets the highlighted control from the cursor and makes edge hover flicker.
            if (Label)
            {
                Label->SetRenderTranslation(FVector2D(X, 0));
            }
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
    if (DesignPreview)
    {
        DesignPreview->Clear();
    }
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
        DesignPreview = WidgetTree->ConstructWidget<UBTBMenuDesignPreview>(UBTBMenuDesignPreview::StaticClass(), TEXT("SelectedDesignPreview"));
        DesignPreview->EnableMenuOrbit();
        DesignPreview->SetVisibility(ESlateVisibility::HitTestInvisible);
        auto* BackgroundSlot = RootCanvas->AddChildToCanvas(DesignPreview);
        BackgroundSlot->SetAnchors(FAnchors(0, 0, 1, 1));
        BackgroundSlot->SetOffsets(FMargin(0));

        // One reference composition scales down for 720p and leaves deliberate space on ultrawide.
        auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
        Scale->SetStretch(EStretch::ScaleToFit);
        auto* ScaleSlot = RootCanvas->AddChildToCanvas(Scale);
        ScaleSlot->SetAnchors(FAnchors(0, 0, 1, 1));
        ScaleSlot->SetOffsets(FMargin(BTB::UI::MenuLayout::Margin));
        auto* Frame = WidgetTree->ConstructWidget<USizeBox>();
        Frame->SetWidthOverride(BTB::UI::MenuLayout::FrameWidth);
        Frame->SetHeightOverride(BTB::UI::MenuLayout::FrameHeight);
        Scale->SetContent(Frame);
        auto* Layout = WidgetTree->ConstructWidget<UVerticalBox>();
        Frame->SetContent(Layout);
        MenuContent = Frame;

        auto* Brand = MakeMenuText(WidgetTree, TEXT("MenuBrand"), 12, Style.AccentColor);
        Brand->SetText(FText::FromString(BTB_LABEL("MainMenu.BTBFLIG")));
        auto* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
        auto* BrandSlot = Header->AddChildToHorizontalBox(Brand);
        BrandSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        BrandSlot->SetVerticalAlignment(VAlign_Center);
        auto* Tutorial = MakeMenuButton(WidgetTree, TEXT("GuideButton"), BTB_LABEL("Guide.Title"), Style.AccentColor, 14);
        Tutorial->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::ToggleGuide);
        Header->AddChildToHorizontalBox(Tutorial);
        AddMenuRow(Layout, Header, 4);
        auto* Rule = WidgetTree->ConstructWidget<UBorder>();
        Rule->SetBrush(FSlateRoundedBoxBrush(Style.MutedColor.CopyWithNewOpacity(0.22f), 0.0f));
        auto* RuleHeight = WidgetTree->ConstructWidget<USizeBox>();
        RuleHeight->SetHeightOverride(1.0f);
        RuleHeight->SetContent(Rule);
        AddMenuRow(Layout, RuleHeight, 20);
        auto* Body = WidgetTree->ConstructWidget<UHorizontalBox>();
        AddMenuRow(Layout, Body)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        auto* ModeColumn = WidgetTree->ConstructWidget<UVerticalBox>();
        auto* ModeWidth = WidgetTree->ConstructWidget<USizeBox>();
        ModeWidth->SetWidthOverride(BTB::UI::MenuLayout::RailWidth);
        ModeWidth->SetContent(ModeColumn);
        Body->AddChildToHorizontalBox(ModeWidth);
        Body->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>())->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        auto* Title = MakeMenuText(WidgetTree, TEXT("MenuTitle"), 61, Style.TextColor);
        Title->SetFont(BTB::UI::Font("Bold", 61));
        Title->SetText(FText::FromString(TEXT("BUILT TO\nBREAK")));
        AddMenuRow(ModeColumn, Title, 10);
        ModeText = MakeMenuText(WidgetTree, TEXT("ModeText"), 13, Style.MutedColor);
        AddMenuRow(ModeColumn, ModeText, 16);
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
            AddMenuRow(ModeColumn, Description, 12)->SetPadding(FMargin(16, 0, 0, 12));
            return Button;
        };
        auto* Workshop = AddAction(TEXT("WorkshopButton"), BTB_LABEL("MainMenu.01BuildWorkshop"), BTB_LABEL("MainMenu.CreateOrEditADesign"));
        Workshop->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleWorkshopClicked);
        auto* Explore = AddAction(TEXT("ExplorationMode"), BTB_LABEL("MainMenu.02Exploration"), BTB_LABEL("MainMenu.ExploreIslandsAndRecoverSupplies"));
        Explore->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::SelectExploration);
        auto* Siege = AddAction(TEXT("SiegeMode"), BTB_LABEL("MainMenu.03Siege"), BTB_LABEL("MainMenu.DefendYourBaseWithAFleet"));
        Siege->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::SelectSiege);
        auto* Utilities = WidgetTree->ConstructWidget<UHorizontalBox>();
        AddMenuRow(ModeColumn, Utilities);
        TrialButton = MakeMenuButton(WidgetTree, TEXT("TrialButton"), BTB_LABEL("MainMenu.FlightTrial"), Style.MutedColor, 12);
        TrialButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleTrialClicked);
        Utilities->AddChildToHorizontalBox(TrialButton)->SetPadding(FMargin(0, 0, 8, 0));
        auto* SettingsButton = MakeMenuButton(WidgetTree, TEXT("SettingsButton"), BTB_LABEL("MainMenu.Settings"), Style.AccentColor, 12);
        SettingsButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleSettingsClicked);
        Utilities->AddChildToHorizontalBox(SettingsButton)->SetPadding(FMargin(0, 0, 8, 0));
        auto* Quit = MakeMenuButton(WidgetTree, TEXT("QuitButton"), BTB_LABEL("MainMenu.QuitGame"), Style.MutedColor, 12);
        Quit->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleQuit);
        Utilities->AddChildToHorizontalBox(Quit);
        ResumeButton = MakeMenuButton(WidgetTree, TEXT("ResumeButton"), BTB_LABEL("MainMenu.ResumeMission"),
            Style.OnAccentColor, 14, true);
        ResumeButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleResumeClicked);
        ResumeButton->SetVisibility(ESlateVisibility::Collapsed);
        AddMenuRow(ModeColumn, ResumeButton);

        auto* PanelBox = WidgetTree->ConstructWidget<USizeBox>();
        PanelBox->SetWidthOverride(BTB::UI::MenuLayout::PanelWidth);
        Body->AddChildToHorizontalBox(PanelBox);
        auto* Panel = WidgetTree->ConstructWidget<UVerticalBox>();
        PanelBox->SetContent(Panel);
        auto* PickerCard = WidgetTree->ConstructWidget<UBorder>();
        PickerCard->SetBrush(FSlateRoundedBoxBrush(Style.SurfaceColor, Style.CornerRadius + 4.0f, Style.OutlineColor, 1.0f));
        PickerCard->SetPadding(FMargin(22.0f, 18.0f, 22.0f, 20.0f));
        Panel->AddChildToVerticalBox(PickerCard);
        auto* PickerColumn = WidgetTree->ConstructWidget<UVerticalBox>();
        PickerCard->SetContent(PickerColumn);
        auto* DesignLabel = MakeMenuText(WidgetTree, TEXT("DesignLabel"), 12, Style.AccentColor);
        DesignLabel->SetText(FText::FromString(BTB_LABEL("MainMenu.ActiveDesign")));
        AddMenuRow(PickerColumn, DesignLabel, 10);
        DesignCombo = WidgetTree->ConstructWidget<UComboBoxString>(UBTBChoiceBox::StaticClass(), TEXT("DesignCombo"));
        DesignCombo->SetMaxListHeight(320);
        DesignCombo->OnSelectionChanged.AddDynamic(this, &UBTBMainMenuWidget::HandleDesignChanged);
        AddMenuRow(PickerColumn, DesignCombo, 14);
        auto* BaseLabel = MakeMenuText(WidgetTree, TEXT("BaseLabel"), 12, Style.AccentColor);
        BaseLabel->SetText(FText::FromString(BTB_LABEL("MainMenu.SiegeHomeBase")));
        AddMenuRow(PickerColumn, BaseLabel, 10);
        BaseCombo = WidgetTree->ConstructWidget<UComboBoxString>(UBTBChoiceBox::StaticClass(), TEXT("BaseCombo"));
        BaseCombo->SetMaxListHeight(280);
        BaseCombo->OnSelectionChanged.AddDynamic(this, &UBTBMainMenuWidget::HandleBaseChanged);
        AddMenuRow(PickerColumn, BaseCombo, 0);
        AddMenuRow(Panel, WidgetTree->ConstructWidget<USpacer>(), 0)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        auto* ActionCard = WidgetTree->ConstructWidget<UBorder>();
        ActionCard->SetBrush(FSlateRoundedBoxBrush(Style.SurfaceColor, Style.CornerRadius + 4.0f, Style.OutlineColor, 1.0f));
        ActionCard->SetPadding(FMargin(22.0f, 16.0f, 22.0f, 18.0f));
        Panel->AddChildToVerticalBox(ActionCard);
        auto* ActionColumn = WidgetTree->ConstructWidget<UVerticalBox>();
        ActionCard->SetContent(ActionColumn);
        StatusText = MakeMenuText(WidgetTree, TEXT("MenuStatus"), 13, Style.MutedColor);
        StatusText->SetAutoWrapText(true);
        AddMenuRow(ActionColumn, StatusText, 12);
        LaunchButton = MakeMenuButton(WidgetTree, TEXT("LaunchButton"), BTB_LABEL("MainMenu.StartExploration"),
            Style.OnAccentColor, 16, true);
        LaunchButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleLaunchClicked);
        AddMenuRow(ActionColumn, LaunchButton, 0);
        SiegeButton = MakeMenuButton(WidgetTree, TEXT("SiegeButton"), BTB_LABEL("MainMenu.StartSiege"),
            Style.OnAccentColor, 16, true);
        SiegeButton->OnClicked.AddDynamic(this, &UBTBMainMenuWidget::HandleSiegeClicked);
        AddMenuRow(ActionColumn, SiegeButton, 0);
        SetDesignLibrary(DesignPaths);
        SetPaused(bPaused);
    }
    return Super::RebuildWidget();
}
