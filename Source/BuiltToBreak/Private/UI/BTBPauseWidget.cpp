#include "UI/BTBPauseWidget.h"

#include "InputCoreTypes.h"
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

void UBTBPauseWidget::SetActions(TFunction<void()> InResume, TFunction<void()> InRestart, TFunction<void()> InMainMenu)
{
    ResumeAction = MoveTemp(InResume);
    RestartAction = MoveTemp(InRestart);
    MainMenuAction = MoveTemp(InMainMenu);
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
        ];
}
