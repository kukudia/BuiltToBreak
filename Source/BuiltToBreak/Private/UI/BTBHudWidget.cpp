// Displays trial telemetry and target state from the HUD view model.
#include "UI/BTBHudWidget.h"
#include "UI/BTBPrompt.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBTypography.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Styling/CoreStyle.h"
#include "UI/BTBHudViewModel.h"
#include "UI/BTBUIStyle.h"

namespace
{
UTextBlock* MakeText(UWidgetTree* Tree, const TCHAR* Name, int32 Size, const FLinearColor& Color)
{
    UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
    Text->SetFont(BTB::UI::Font("Regular", Size));
    Text->SetColorAndOpacity(FSlateColor(Color));
    return Text;
}

UVerticalBoxSlot* AddRow(UVerticalBox* Box, UWidget* Child, float BottomPadding = 6.0f)
{
    UVerticalBoxSlot* Slot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(Child));
    Slot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, BottomPadding));
    return Slot;
}
}

void UBTBHudWidget::SetViewModel(UBTBHudViewModel* InViewModel)
{
    if (ViewModel)
    {
        ViewModel->OnChanged.RemoveAll(this);
    }
    ViewModel = InViewModel;
    if (ViewModel)
    {
        ViewModel->OnChanged.AddUObject(this, &UBTBHudWidget::HandleViewModelChanged);
    }
    Refresh();
}

void UBTBHudWidget::HandleViewModelChanged()
{
    Refresh();
}

void UBTBHudWidget::Refresh()
{
    if (!ViewModel || !HullText || !TargetsText || !HoverText || !TargetText || !PromptText || !HullBar ||
        !BannerText || !BannerPanel)
    {
        return;
    }
    HullText->SetText(ViewModel->GetHullText());
    TargetsText->SetText(ViewModel->GetTargetsText());
    HoverText->SetText(ViewModel->GetHoverText());
    TargetText->SetText(ViewModel->GetTargetText());
    BTB::Prompt::Set(PromptText, ViewModel->GetPromptText().ToString());
    HullBar->SetPercent(ViewModel->GetHullFraction());
    HullBar->SetFillColorAndOpacity(ViewModel->GetHullFraction() > 0.35f
        ? UBTBUISettings::Get().AccentColor
        : UBTBUISettings::Get().DangerColor);
    BTB::Prompt::Set(BannerText, ViewModel->GetBannerText().ToString());
    BannerPanel->SetVisibility(ViewModel->IsBannerVisible() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UBTBHudWidget::SetTargetMarker(const FVector2D& ScreenPosition, bool bVisible)
{
    if (!MarkerSlot || !MarkerText)
    {
        return;
    }
    MarkerSlot->SetPosition(ScreenPosition);
    MarkerText->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

TSharedRef<SWidget> UBTBHudWidget::RebuildWidget()
{
    if (!WidgetTree->RootWidget)
    {
        const UBTBUISettings& Style = UBTBUISettings::Get();
        RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("HudRoot"));
        WidgetTree->RootWidget = RootCanvas;

        // Status card: title, hull bar, counters and hover state.
        StatusPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("StatusPanel"));
        UBTBUISettings::StylePanel(StatusPanel);
        StatusPanel->SetBrushColor(Style.PanelColor);
        StatusPanel->SetPadding(FMargin(18.0f, 14.0f));
        UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("StatusColumn"));
        StatusPanel->SetContent(Column);

        UTextBlock* Title = MakeText(WidgetTree, TEXT("Title"), Style.TitleFontSize, Style.TextColor);
        Title->SetText(FText::FromString(TEXT("BUILT TO BREAK")));
        AddRow(Column, Title, 2.0f);
        UTextBlock* Subtitle = MakeText(WidgetTree, TEXT("Subtitle"), Style.HintFontSize, Style.MutedColor);
        Subtitle->SetText(FText::FromString(BTB_LABEL("Hud.FlightTrial")));
        AddRow(Column, Subtitle, 10.0f);

        HullText = MakeText(WidgetTree, TEXT("HullText"), Style.BodyFontSize, Style.TextColor);
        AddRow(Column, HullText, 4.0f);
        HullBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("HullBar"));
        HullBar->SetPercent(1.0f);
        HullBar->SetFillColorAndOpacity(Style.AccentColor);
        AddRow(Column, HullBar, 10.0f);

        TargetsText = MakeText(WidgetTree, TEXT("TargetsText"), Style.BodyFontSize, Style.TextColor);
        AddRow(Column, TargetsText, 2.0f);
        HoverText = MakeText(WidgetTree, TEXT("HoverText"), Style.BodyFontSize, Style.MutedColor);
        AddRow(Column, HoverText, 0.0f);

        UCanvasPanelSlot* StatusSlot = Cast<UCanvasPanelSlot>(RootCanvas->AddChildToCanvas(StatusPanel));
        StatusSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
        StatusSlot->SetAlignment(FVector2D(0.0f, 0.0f));
        StatusSlot->SetPosition(FVector2D(30.0f, 24.0f));
        StatusSlot->SetAutoSize(true);

        // Top-center target readout.
        TargetText = MakeText(WidgetTree, TEXT("TargetText"), Style.TitleFontSize, Style.AccentColor);
        TargetText->SetJustification(ETextJustify::Center);
        UCanvasPanelSlot* TargetSlot = Cast<UCanvasPanelSlot>(RootCanvas->AddChildToCanvas(TargetText));
        TargetSlot->SetAnchors(FAnchors(0.5f, 0.0f, 0.5f, 0.0f));
        TargetSlot->SetAlignment(FVector2D(0.5f, 0.0f));
        TargetSlot->SetPosition(FVector2D(0.0f, 34.0f));
        TargetSlot->SetAutoSize(true);

        // World-projected cockpit marker.
        MarkerText = MakeText(WidgetTree, TEXT("MarkerText"), Style.BodyFontSize, Style.WarningColor);
        MarkerText->SetText(FText::FromString(BTB_LABEL("Hud.Target")));
        MarkerText->SetJustification(ETextJustify::Center);
        MarkerSlot = Cast<UCanvasPanelSlot>(RootCanvas->AddChildToCanvas(MarkerText));
        MarkerSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
        MarkerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
        MarkerSlot->SetAutoSize(true);
        MarkerText->SetVisibility(ESlateVisibility::Collapsed);

        // Win/loss banner.
        BannerPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BannerPanel"));
        BannerPanel->SetBrushColor(FLinearColor(0.03f, 0.05f, 0.08f, 0.92f));
        BannerPanel->SetPadding(FMargin(28.0f, 16.0f));
        BannerText = MakeText(WidgetTree, TEXT("BannerText"), Style.TitleFontSize, Style.TextColor);
        BannerText->SetJustification(ETextJustify::Center);
        BannerPanel->SetContent(BTB::Prompt::Wrap(BannerText));
        UCanvasPanelSlot* BannerSlot = Cast<UCanvasPanelSlot>(RootCanvas->AddChildToCanvas(BannerPanel));
        BannerSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
        BannerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
        BannerSlot->SetAutoSize(true);
        BannerPanel->SetVisibility(ESlateVisibility::Collapsed);

        PromptText = MakeText(WidgetTree, TEXT("PromptText"), Style.HintFontSize, Style.MutedColor);
        PromptText->SetJustification(ETextJustify::Center);
        UBorder* PromptPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PromptPanel"));
        PromptPanel->SetBrushColor(FLinearColor(0.01f, 0.02f, 0.03f, 0.72f));
        PromptPanel->SetPadding(FMargin(16.0f, 6.0f));
        PromptPanel->SetContent(BTB::Prompt::Wrap(PromptText));
        UCanvasPanelSlot* PromptSlot = Cast<UCanvasPanelSlot>(RootCanvas->AddChildToCanvas(PromptPanel));
        PromptSlot->SetAnchors(FAnchors(0.5f, 1.0f, 0.5f, 1.0f));
        PromptSlot->SetAlignment(FVector2D(0.5f, 1.0f));
        PromptSlot->SetPosition(FVector2D(0.0f, -22.0f));
        PromptSlot->SetAutoSize(true);
    }

    return Super::RebuildWidget();
}

void UBTBHudWidget::NativeDestruct()
{
    if (ViewModel)
    {
        ViewModel->OnChanged.RemoveAll(this);
    }
    Super::NativeDestruct();
}
