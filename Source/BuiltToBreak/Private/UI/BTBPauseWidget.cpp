// Pause actions stay in the controller; translated labels follow changes made in Settings.
#include "UI/BTBPauseWidget.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBTypography.h"

#include "InputCoreTypes.h"
#include "UI/BTBUIStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

UBTBPauseWidget::UBTBPauseWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    // The overlay takes keyboard focus so Esc can resume while the world is paused.
    SetIsFocusable(true);
}

void UBTBPauseWidget::SetActions(TFunction<void()> InResume, TFunction<void()> InRestart,
    TFunction<void()> InMainMenu, TFunction<void()> InSettings)
{
    ResumeAction = MoveTemp(InResume);
    RestartAction = MoveTemp(InRestart);
    MainMenuAction = MoveTemp(InMainMenu);
    SettingsAction = MoveTemp(InSettings);
}

FReply UBTBPauseWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
    if (InKeyEvent.GetKey() == EKeys::Escape)
    {
        if (ResumeAction)
        {
            ResumeAction();
        }
        return FReply::Handled();
    }
    return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

TSharedRef<SWidget> UBTBPauseWidget::RebuildWidget()
{
    const auto MakeButton = [](const TCHAR* Key, TFunction<void()> Action)
    {
        return SNew(SButton)
            .ButtonStyle(&UBTBUISettings::ButtonStyle())
            .ContentPadding(FMargin(28, 14))
            .OnClicked_Lambda([Action = MoveTemp(Action)]()
            {
                if (Action)
                {
                    Action();
                }
                return FReply::Handled();
            })
            [
                SNew(STextBlock)
                .Text_Lambda([Key]() { return FText::FromString(BTB::UI::Label(Key)); })
                .Justification(ETextJustify::Center)
                .Font(BTB::UI::Font("Bold", 18))
            ];
    };

    return SNew(SBorder)
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        .Padding(FMargin(40.0))
        .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(UBTBUISettings::Get().PanelColor)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            [SNew(SBox).WidthOverride(440)
            [SNew(SVerticalBox)
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(0.0, 0.0, 0.0, 20.0)
            [
                SNew(STextBlock)
                .ColorAndOpacity(UBTBUISettings::Get().AccentColor)
                .Text_Lambda([]() { return FText::FromString(BTB_LABEL("Pause.Paused")); })
                .Font(BTB::UI::Font("Bold", 28))
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
            [MakeButton(TEXT("Pause.Resume"), ResumeAction)]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
            [MakeButton(TEXT("MainMenu.Settings"), SettingsAction)]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
            [MakeButton(TEXT("Pause.Restart"), RestartAction)]
            + SVerticalBox::Slot().AutoHeight()
            [MakeButton(TEXT("Pause.MainMenu"), MainMenuAction)]
            ]]
        ];
}
