// Builds the shared settings page and owns the timed video-confirmation transaction.
#include "UI/Settings/BTBSettingsWidget.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBTypography.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/BTBGameSettings.h"
#include "InputCoreTypes.h"
#include "RHI.h"
#include "UI/BTBUIStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

UBTBSettingsWidget::UBTBSettingsWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    SetIsFocusable(true);
}

void UBTBSettingsWidget::Open()
{
    RevertVideo();
    Category = ECategory::Display;
    Preferences = UBTBGameSettings::LoadOrCreate();
    DraftVolume = Preferences->MasterVolume;
    DraftSensitivity = Preferences->MouseSensitivity;
    DraftLanguage = Preferences->Language;
    const UGameUserSettings* Video = GEngine->GetGameUserSettings();
    DraftMode = Video->GetFullscreenMode();
    DraftResolution = Video->GetScreenResolution();
    DraftQuality = Video->GetOverallScalabilityLevel();
    Modes = {MakeShared<FString>(BTB_LABEL("Settings.Fullscreen")), MakeShared<FString>(BTB_LABEL("Settings.Borderless")),
        MakeShared<FString>(BTB_LABEL("Settings.Windowed"))};
    Languages.Reset();
    for (const FString& Code : BTB::UI::Languages())
    {
        Languages.Add(MakeShared<FString>(BTB::UI::NativeName(Code)));
    }
    Qualities = {MakeShared<FString>(BTB_LABEL("Settings.Low")), MakeShared<FString>(BTB_LABEL("Settings.Medium")),
        MakeShared<FString>(BTB_LABEL("Settings.High")), MakeShared<FString>(BTB_LABEL("Settings.Epic"))};
    if (DraftQuality < 0 || DraftQuality >= Qualities.Num())
    {
        DraftQuality = Qualities.Add(MakeShared<FString>(BTB_LABEL("Settings.Custom")));
    }
    Resolutions.Reset();
    FScreenResolutionArray Available;
    if (RHIGetAvailableResolutions(Available, true))
    {
        for (const auto& Resolution : Available)
        {
            if (Resolution.Width >= 1280 && Resolution.Height >= 720)
            {
                Resolutions.AddUnique(FIntPoint(Resolution.Width, Resolution.Height));
            }
        }
    }
    Resolutions.AddUnique(DraftResolution);
    // Window sizes need not be monitor-exclusive modes. Keep useful smaller windows available.
    Resolutions.AddUnique(FIntPoint(1280, 720));
    Resolutions.AddUnique(FIntPoint(1600, 900));
    Resolutions.AddUnique(FIntPoint(1920, 1080));
    Resolutions.Sort([](FIntPoint A, FIntPoint B) { return A.X == B.X ? A.Y < B.Y : A.X < B.X; });
    ResolutionLabels.Reset();
    for (FIntPoint Resolution : Resolutions)
    {
        ResolutionLabels.Add(MakeShared<FString>(FString::Printf(TEXT("%d × %d"), Resolution.X, Resolution.Y)));
    }
}

void UBTBSettingsWidget::ShowModal(TFunction<void()> InReturn)
{
    Open();
    OnClose = [this, Return = MoveTemp(InReturn)]()
    {
        RemoveFromParent();
        Return();
    };
    AddToViewport(300);
    FInputModeUIOnly Mode;
    Mode.SetWidgetToFocus(TakeWidget());
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    GetOwningPlayer()->SetInputMode(Mode);
    SetKeyboardFocus();
}

TSharedRef<SWidget> UBTBSettingsWidget::MakeNavigation()
{
    auto Bar = SNew(SHorizontalBox).IsEnabled_Lambda([this]() { return !IsAwaitingConfirmation(); });
    const TSharedRef<TArray<TWeakPtr<SButton>>> Tabs = MakeShared<TArray<TWeakPtr<SButton>>>();
    const auto RefreshTabs = [this, Tabs]()
    {
        for (int32 Index = 0; Index < Tabs->Num(); ++Index)
        {
            if (const TSharedPtr<SButton> Button = (*Tabs)[Index].Pin())
            {
                Button->SetButtonStyle(&UBTBUISettings::TabButtonStyle(Index == static_cast<int32>(Category)));
            }
        }
    };
    auto AddTab = [this, &Bar, Tabs, RefreshTabs](ECategory Tab, const TCHAR* Label)
    {
        TSharedPtr<SButton> Button;
        Bar->AddSlot().FillWidth(1).Padding(3, 0)
        [
            SAssignNew(Button, SButton).ButtonStyle(&UBTBUISettings::TabButtonStyle(Tab == Category)).HAlign(HAlign_Center)
            .ContentPadding(FMargin(2, 4))
            .OnClicked_Lambda([this, Tab, RefreshTabs]()
            {
                Category = Tab;
                RefreshTabs();
                return FReply::Handled();
            })
            [
                SNew(STextBlock).Font(BTB::UI::Font("Bold", 15)).Text(FText::FromString(Label))
                .ColorAndOpacity_Lambda([this, Tab]()
                {
                    const auto& Style = UBTBUISettings::Get();
                    return FSlateColor(Tab == Category ? Style.AccentColor : Style.MutedColor);
                })
            ]
        ];
        Tabs->Add(Button);
    };
    AddTab(ECategory::Display, BTB_LABEL("Settings.Display"));
    AddTab(ECategory::Audio, BTB_LABEL("Settings.Audio"));
    AddTab(ECategory::Controls, BTB_LABEL("Settings.Controls"));
    AddTab(ECategory::General, BTB_LABEL("Settings.General"));
    return Bar;
}

TSharedRef<SWidget> UBTBSettingsWidget::MakeSlider(bool bVolume)
{
    const auto& Style = UBTBUISettings::Get();
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
        [
            SNew(SSlider).SliderBarColor(Style.MutedColor).SliderHandleColor(Style.AccentColor)
            .Value(bVolume ? DraftVolume : (DraftSensitivity - 0.25f) / 3.75f)
            .OnValueChanged_Lambda([this, bVolume](float Value)
            {
                if (bVolume)
                {
                    DraftVolume = Value;
                }
                else
                {
                    DraftSensitivity = 0.25f + Value * 3.75f;
                }
            })
        ]
        + SHorizontalBox::Slot().AutoWidth().Padding(12, 0)
        [
            SNew(SBox).WidthOverride(70).HAlign(HAlign_Right)
            [
                SNew(STextBlock).Font(BTB::UI::Font("Bold", 16)).ColorAndOpacity(Style.AccentColor)
                .Text_Lambda([this, bVolume]()
                {
                    return FText::FromString(bVolume ? FString::Printf(TEXT("%.0f%%"), DraftVolume * 100.0f)
                        : FString::Printf(TEXT("%.2f×"), DraftSensitivity));
                })
            ]
        ];
}

TSharedRef<SWidget> UBTBSettingsWidget::MakeChoice(const TArray<TSharedPtr<FString>>& Options,
    int32 Index, TFunction<void(int32)> Changed)
{
    const auto* Source = &Options;
    // Supply the label through the default slot; SetContent would replace the combo button itself.
    auto Label = SNew(STextBlock).Font(BTB::UI::Font("Regular", 16))
        .ColorAndOpacity(UBTBUISettings::Get().TextColor)
        .Text(FText::FromString(*Options[Index]));
    return SNew(SComboBox<TSharedPtr<FString>>)
        .ComboBoxStyle(&UBTBUISettings::ComboStyle())
        .OptionsSource(Source)
        .InitiallySelectedItem(Options[FMath::Clamp(Index, 0, Options.Num() - 1)])
        .ContentPadding(FMargin(6, 2))
        .OnGenerateWidget_Lambda([](TSharedPtr<FString> Item)
        {
            return SNew(STextBlock).Text(FText::FromString(*Item))
                .Font(BTB::UI::Font("Regular", 16));
        })
        .OnSelectionChanged_Lambda([Source, Changed, Label](TSharedPtr<FString> Item, ESelectInfo::Type)
        {
            const int32 Selected = Source->IndexOfByKey(Item);
            if (Selected != INDEX_NONE)
            {
                Label->SetText(FText::FromString(*Item));
                Changed(Selected);
            }
        })
        [Label];
}

TSharedRef<SWidget> UBTBSettingsWidget::RebuildWidget()
{
    if (!Preferences)
    {
        Open();
    }
    const auto& Style = UBTBUISettings::Get();
    auto Rows = SNew(SVerticalBox).IsEnabled_Lambda([this]() { return !IsAwaitingConfirmation(); });
    // Keep controls mounted so switching categories preserves pending edits until Apply.
    auto AddRow = [this, &Rows, &Style](ECategory Tab, FText Label, TSharedRef<SWidget> Control)
    {
        Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
        [
            SNew(SBorder)
            .BorderImage(&UBTBUISettings::RowBrush())
            .Padding(FMargin(14, 3))
            .Visibility_Lambda([this, Tab]() { return Tab == Category ? EVisibility::Visible : EVisibility::Collapsed; })
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(0.45f).VAlign(VAlign_Center)
                [SNew(STextBlock).Text(Label).ColorAndOpacity(Style.TextColor)
                    .Font(BTB::UI::Font("Regular", 16))]
                + SHorizontalBox::Slot().FillWidth(0.55f)[Control]
            ]
        ];
    };
    AddRow(ECategory::Display, FText::FromString(BTB_LABEL("Settings.DisplayMode")), MakeChoice(Modes, static_cast<int32>(DraftMode),
        [this](int32 Index) { DraftMode = static_cast<EWindowMode::Type>(Index); }));
    AddRow(ECategory::Display, FText::FromString(BTB_LABEL("Settings.Resolution")), MakeChoice(ResolutionLabels, Resolutions.IndexOfByKey(DraftResolution),
        [this](int32 Index) { DraftResolution = Resolutions[Index]; }));
    AddRow(ECategory::Display, FText::FromString(BTB_LABEL("Settings.GraphicsQuality")), MakeChoice(Qualities, DraftQuality,
        [this](int32 Index) { DraftQuality = Index; }));
    AddRow(ECategory::General, FText::FromString(BTB_LABEL("Settings.Language")), MakeChoice(Languages, BTB::UI::Languages().IndexOfByKey(DraftLanguage),
        [this](int32 Index) { DraftLanguage = BTB::UI::Languages()[Index]; }));
    AddRow(ECategory::Audio, FText::FromString(BTB_LABEL("Settings.MasterVolume")), MakeSlider(true));
    AddRow(ECategory::Controls, FText::FromString(BTB_LABEL("Settings.MouseSensitivity")), MakeSlider(false));

    return SNew(SBackgroundBlur).BlurStrength(7.0f)
        [
            SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(0.004f, 0.010f, 0.017f, 0.80f))
            .Padding(28)
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [
                    SNew(SBox).WidthOverride(760)
                    [
                        SNew(SBorder).BorderImage(&UBTBUISettings::CardBrush()).Padding(FMargin(36, 24, 36, 22))
                        [
                            SNew(SVerticalBox)
                            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
                            [SNew(STextBlock).Text(FText::FromString(BTB_LABEL("Settings.PREFERE")))
                                .ColorAndOpacity(Style.AccentColor).Font(BTB::UI::Font("Bold", 12))]
                            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)
                            [SNew(STextBlock).Text(FText::FromString(BTB_LABEL("Settings.Settings")))
                                .ColorAndOpacity(Style.TextColor).Font(BTB::UI::Font("Bold", 36))]
                            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[MakeNavigation()]
                            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
                            [SNew(SBox).HeightOverride(1)
                                [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                                    .BorderBackgroundColor(Style.MutedColor.CopyWithNewOpacity(0.18f))]]
                            + SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(196)[Rows]]
                            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
                            [SAssignNew(Feedback, STextBlock).Font(BTB::UI::Font("Regular", 13)).AutoWrapText(true).ColorAndOpacity(Style.AccentColor)
                                .Text_Lambda([this]()
                                {
                                    if (Category == ECategory::General)
                                    {
                                        return FText::FromString(BTB_LABEL("Settings.LanguageChangesApplyWhenSaved"));
                                    }
                                    return Category == ECategory::Display
                                        ? FText::FromString(BTB_LABEL("Settings.DisplayChangesCanBeRevertedBeforeSaving")) : FText::GetEmpty();
                                })]
                            + SVerticalBox::Slot().AutoHeight()
                            [
                                SNew(SHorizontalBox)
                                + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 8, 0)
                                [SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8, 6)).ButtonStyle(&UBTBUISettings::ButtonStyle())
                                    .OnClicked_Lambda([this]() { CancelChanges(); return FReply::Handled(); })
                                    [SNew(STextBlock).Font(BTB::UI::Font("Bold", 13)).Text_Lambda([this]() { return IsAwaitingConfirmation()
                                        ? FText::FromString(BTB_LABEL("Settings.Revert")) : FText::FromString(BTB_LABEL("Settings.Back")); })]]
                                + SHorizontalBox::Slot().FillWidth(1)
                                [SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8, 6)).ButtonStyle(&UBTBUISettings::PrimaryButtonStyle())
                                    .OnClicked_Lambda([this]()
                                    {
                                        if (IsAwaitingConfirmation())
                                        {
                                            ConfirmChanges();
                                        }
                                        else
                                        {
                                            ApplyChanges();
                                        }
                                        return FReply::Handled();
                                    })
                                    [SNew(STextBlock).Font(BTB::UI::Font("Bold", 13)).ColorAndOpacity(Style.OnAccentColor)
                                        .Text_Lambda([this]() { return IsAwaitingConfirmation()
                                        ? FText::FromString(BTB_LABEL("Settings.KeepChanges")) : FText::FromString(BTB_LABEL("Settings.ApplySave")); })]]
                            ]
                        ]
                    ]
                ]
            ]
        ];
}

void UBTBSettingsWidget::ApplyChanges()
{
    UGameUserSettings* Video = GEngine->GetGameUserSettings();
    if (IsAwaitingConfirmation())
    {
        return;
    }
    const bool bVideoChanged = DraftMode != Video->GetFullscreenMode() ||
        DraftResolution != Video->GetScreenResolution();
    if (bVideoChanged)
    {
        // Establish the actual starting mode as the rollback target, including first launch.
        Video->ConfirmVideoMode();
        Video->SetFullscreenMode(DraftMode);
        Video->SetScreenResolution(DraftResolution);
        Video->ApplyResolutionSettings(false);
        ConfirmDeadline = FPlatformTime::Seconds() + 15.0;
    }
    else
    {
        SavePreferences();
    }
}

void UBTBSettingsWidget::SavePreferences()
{
    UGameUserSettings* Video = GEngine->GetGameUserSettings();
    if (DraftQuality < 4)
    {
        Video->SetOverallScalabilityLevel(DraftQuality);
    }
    Video->ApplyNonResolutionSettings();
    Video->SaveSettings();
    Preferences->MasterVolume = DraftVolume;
    Preferences->MouseSensitivity = DraftSensitivity;
    Preferences->Language = DraftLanguage;
    const bool bLanguageChanged = BTB::UI::Language() != DraftLanguage;
    const bool bSaved = Preferences->Save();
    if (bSaved)
    {
        Preferences->Apply(GetWorld());
        if (bLanguageChanged && OnClose)
        {
            OnClose();
            return;
        }
    }
    if (Feedback)
    {
        Feedback->SetText(bSaved ? FText::FromString(BTB_LABEL("Settings.PreferencesSaved"))
            : FText::FromString(BTB_LABEL("Settings.CouldNotSavePreferencesPleaseTryAgain")));
    }
}

void UBTBSettingsWidget::ConfirmChanges()
{
    if (IsAwaitingConfirmation())
    {
        ConfirmDeadline = 0.0;
        GEngine->GetGameUserSettings()->ConfirmVideoMode();
        SavePreferences();
    }
}

void UBTBSettingsWidget::RevertVideo()
{
    if (IsAwaitingConfirmation() && GEngine)
    {
        ConfirmDeadline = 0.0;
        UGameUserSettings* Video = GEngine->GetGameUserSettings();
        Video->RevertVideoMode();
        Video->ApplyResolutionSettings(false);
        if (Feedback)
        {
            Feedback->SetText(FText::FromString(BTB_LABEL("Settings.DisplayChangesRevertedChooseAModeTo")));
        }
    }
}

void UBTBSettingsWidget::CancelChanges()
{
    if (IsAwaitingConfirmation())
    {
        RevertVideo();
        return;
    }
    if (OnClose)
    {
        OnClose();
    }
}

FReply UBTBSettingsWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Event.GetKey() == EKeys::Escape)
    {
        CancelChanges();
        return FReply::Handled();
    }
    return Super::NativeOnKeyDown(Geometry, Event);
}

void UBTBSettingsWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
    Super::NativeTick(Geometry, DeltaSeconds);
    if (IsAwaitingConfirmation())
    {
        const int32 Remaining = FMath::CeilToInt(ConfirmDeadline - FPlatformTime::Seconds());
        if (Remaining <= 0)
        {
            RevertVideo();
        }
        else if (Feedback)
        {
            Feedback->SetText(FText::Format(FText::FromString(BTB_LABEL("Settings.KeepThisDisplayModeRevertingIn0")), Remaining));
        }
    }
}

void UBTBSettingsWidget::NativeDestruct()
{
    RevertVideo();
    Super::NativeDestruct();
}
