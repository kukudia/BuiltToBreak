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
    const auto MakeButton = [](const TCHAR* Key, TFunction<void()> Action, bool bPrimary)
    {
        const auto& Style = UBTBUISettings::Get();
        return SNew(SButton)
            .ButtonStyle(bPrimary ? &UBTBUISettings::PrimaryButtonStyle() : &UBTBUISettings::ButtonStyle())
            .ContentPadding(FMargin(24, 12))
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
                .ColorAndOpacity(bPrimary ? Style.OnAccentColor : Style.TextColor)
                .Font(BTB::UI::Font("Bold", 17))
            ];
    };

    return SNew(SBorder)
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        .Padding(FMargin(24.0))
        .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(0.002f, 0.007f, 0.012f, 0.56f))
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            [SNew(SBox).WidthOverride(460)
            [
                SNew(SBorder)
                .BorderImage(&UBTBUISettings::CardBrush())
                .Padding(FMargin(30, 26, 30, 28))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .Padding(0.0, 0.0, 0.0, 12.0)
                    [
                        SNew(STextBlock)
                        .ColorAndOpacity(UBTBUISettings::Get().AccentColor)
                        .Text_Lambda([]() { return FText::FromString(BTB_LABEL("Pause.Paused")); })
                        .Font(BTB::UI::Font("Bold", 26))
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)
                    [
                        SNew(SBox).HeightOverride(1)
                        [
                            SNew(SBorder)
                            .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                            .BorderBackgroundColor(UBTBUISettings::Get().MutedColor.CopyWithNewOpacity(0.18f))
                        ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
                    [MakeButton(TEXT("Pause.Resume"), ResumeAction, true)]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
                    [MakeButton(TEXT("MainMenu.Settings"), SettingsAction, false)]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
                    [MakeButton(TEXT("Pause.Restart"), RestartAction, false)]
                    + SVerticalBox::Slot().AutoHeight()
                    [MakeButton(TEXT("Pause.MainMenu"), MainMenuAction, false)]
                ]
            ]]
        ];
}
