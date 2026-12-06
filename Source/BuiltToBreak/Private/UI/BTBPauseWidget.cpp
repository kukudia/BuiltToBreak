#include "UI/BTBPauseWidget.h"

#include "InputCoreTypes.h"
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
            .ContentPadding(FMargin(28.0, 10.0))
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
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
            ];
    };

    return SNew(SBorder)
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        .Padding(FMargin(40.0))
        .BorderBackgroundColor(FLinearColor(0.02f, 0.04f, 0.07f, 0.92f))
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot()
            .AutoHeight()
            .HAlign(HAlign_Center)
            .Padding(0.0, 0.0, 0.0, 20.0)
            [
                SNew(STextBlock)
                .Text(FText::FromString(TEXT("PAUSED")))
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 28))
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(0.0, 0.0, 0.0, 8.0)
            [
                MakeButton(FText::FromString(TEXT("RESUME")), [this]()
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
                MakeButton(FText::FromString(TEXT("RESTART")), [this]()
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
                MakeButton(FText::FromString(TEXT("MAIN MENU")), [this]()
                {
                    if (MainMenuAction)
                    {
                        MainMenuAction();
                    }
                })
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .HAlign(HAlign_Center)
            .Padding(0.0, 18.0, 0.0, 4.0)
            [
                SAssignNew(SettingsText, STextBlock)
                .Text(FText::FromString(SettingsReadout ? SettingsReadout() : FString()))
                .Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .HAlign(HAlign_Center)
            .Padding(0.0, 4.0)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                .AutoWidth()
                .Padding(4.0)
                [
                    SNew(STextBlock)
                    .Text(FText::FromString(TEXT("VOLUME")))
                    .Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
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
            .HAlign(HAlign_Center)
            .Padding(0.0, 4.0)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                .AutoWidth()
                .Padding(4.0)
                [
                    SNew(STextBlock)
                    .Text(FText::FromString(TEXT("LOOK")))
                    .Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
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
        ];
}
