// In-session controls retain keyboard focus and update the active player immediately.
#include "UI/BTBPauseWidget.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBTypography.h"

#include "InputCoreTypes.h"
#include "UI/BTBUIStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

UBTBPauseWidget::UBTBPauseWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    // The overlay takes keyboard focus so Esc can resume while the world is paused.
    SetIsFocusable(true);
}

void UBTBPauseWidget::SetActions(TFunction<void()> InResume, TFunction<void()> InRestart, TFunction<void()> InMainMenu)
{
    ResumeAction = MoveTemp(InResume);
    RestartAction = MoveTemp(InRestart);
    MainMenuAction = MoveTemp(InMainMenu);
}

void UBTBPauseWidget::SetSettingsActions(TFunction<void(float)> InVolume, TFunction<void(float)> InSensitivity,
    TFunction<FString()> InReadout, TFunction<float()> InVolumeValue, TFunction<float()> InSensitivityValue)
{
    VolumeAction = MoveTemp(InVolume);
    SensitivityAction = MoveTemp(InSensitivity);
    SettingsReadout = MoveTemp(InReadout);
    VolumeValue = MoveTemp(InVolumeValue);
    SensitivityValue = MoveTemp(InSensitivityValue);
    RefreshSettings();
}

void UBTBPauseWidget::RefreshSettings()
{
    if (SettingsText.IsValid() && SettingsReadout)
    {
        SettingsText->SetText(FText::FromString(SettingsReadout()));
    }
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
    const auto MakeButton = [](const FText& Label, TFunction<void()> Action)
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
                .Text(Label)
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
                .Text(FText::FromString(BTB_TEXT("Paused", "已暂停")))
                .Font(BTB::UI::Font("Bold", 28))
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(0.0, 0.0, 0.0, 8.0)
            [
                MakeButton(FText::FromString(BTB_TEXT("RESUME", "继续")), [this]()
                {
                    if (ResumeAction)
                    {
                        ResumeAction();
                    }
                })
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(0.0, 0.0, 0.0, 8.0)
            [
                MakeButton(FText::FromString(BTB_TEXT("RESTART", "重新开始")), [this]()
                {
                    if (RestartAction)
                    {
                        RestartAction();
                    }
                })
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            [
                MakeButton(FText::FromString(BTB_TEXT("MAIN MENU", "主菜单")), [this]()
                {
                    if (MainMenuAction)
                    {
                        MainMenuAction();
                    }
                })
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(0.0, 18.0, 0.0, 4.0)
            [
                SAssignNew(SettingsText, STextBlock)
                .Text(FText::FromString(SettingsReadout ? SettingsReadout() : FString()))
                .Font(BTB::UI::Font("Regular", 12))
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(0.0, 4.0)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                .FillWidth(0.34f)
                .Padding(4.0)
                [
                    SNew(STextBlock)
                    .Text(FText::FromString(BTB_TEXT("VOLUME", "音量")))
                    .Font(BTB::UI::Font("Regular", 12))
                ]
                + SHorizontalBox::Slot()
                .FillWidth(1.0f)
                .Padding(8.0)
                [
                    SAssignNew(VolumeSlider, SSlider)
                    .Value(VolumeValue ? VolumeValue() : 1.0f)
                    .OnValueChanged_Lambda([this](float Value)
                    {
                        if (VolumeAction)
                        {
                            VolumeAction(Value);
                        }
                        RefreshSettings();
                    })
                ]
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(0.0, 4.0)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                .FillWidth(0.34f)
                .Padding(4.0)
                [
                    SNew(STextBlock)
                    .Text(FText::FromString(BTB_TEXT("SENSITIVITY", "灵敏度")))
                    .Font(BTB::UI::Font("Regular", 12))
                ]
                + SHorizontalBox::Slot()
                .FillWidth(1.0f)
                .Padding(8.0)
                [
                    SAssignNew(SensitivitySlider, SSlider)
                    .Value(SensitivityValue ? SensitivityValue() : 1.0f)
                    .OnValueChanged_Lambda([this](float Value)
                    {
                        if (SensitivityAction)
                        {
                            SensitivityAction(Value);
                        }
                        RefreshSettings();
                    })
                ]
            ]
            ]]
        ];
}
