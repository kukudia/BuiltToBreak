// Builds the shared settings page and owns the timed video-confirmation transaction.
#include "UI/Settings/BTBSettingsWidget.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "Gameplay/BTBGameSettings.h"
#include "InputCoreTypes.h"
#include "RHI.h"
#include "UI/BTBUIStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "BTBSettings"

UBTBSettingsWidget::UBTBSettingsWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    SetIsFocusable(true);
}

void UBTBSettingsWidget::Open()
{
    RevertVideo();
    Preferences = UBTBGameSettings::LoadOrCreate();
    DraftVolume = Preferences->MasterVolume;
    DraftSensitivity = Preferences->MouseSensitivity;
    DraftLanguage = Preferences->Language;
    const UGameUserSettings* Video = GEngine->GetGameUserSettings();
    DraftMode = Video->GetFullscreenMode();
    DraftResolution = Video->GetScreenResolution();
    DraftQuality = Video->GetOverallScalabilityLevel();
    Modes = {MakeShared<FString>(TEXT("Fullscreen")), MakeShared<FString>(TEXT("Borderless")),
        MakeShared<FString>(TEXT("Windowed"))};
    Languages = {MakeShared<FString>(TEXT("English")), MakeShared<FString>(TEXT("Chinese / 中文"))};
    Qualities = {MakeShared<FString>(TEXT("Low")), MakeShared<FString>(TEXT("Medium")),
        MakeShared<FString>(TEXT("High")), MakeShared<FString>(TEXT("Epic"))};
    if (DraftQuality < 0 || DraftQuality >= Qualities.Num())
    {
        DraftQuality = Qualities.Add(MakeShared<FString>(TEXT("Custom")));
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

TSharedRef<SWidget> UBTBSettingsWidget::MakeChoice(const TArray<TSharedPtr<FString>>& Options,
    int32 Index, TFunction<void(int32)> Changed)
{
    const auto* Source = &Options;
    // Supply the label through the default slot; SetContent would replace the combo button itself.
    auto Label = SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))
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
                .Font(FCoreStyle::GetDefaultFontStyle("Regular", 16));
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
    auto AddRow = [&Rows, &Style](FText Label, TSharedRef<SWidget> Control)
    {
        Rows->AddSlot().AutoHeight().Padding(0, 6)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(0.45f).VAlign(VAlign_Center)
            [SNew(STextBlock).Text(Label).ColorAndOpacity(Style.TextColor)
                .Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))]
            + SHorizontalBox::Slot().FillWidth(0.55f)[Control]
        ];
    };
    AddRow(LOCTEXT("Mode", "Display mode"), MakeChoice(Modes, static_cast<int32>(DraftMode),
        [this](int32 Index) { DraftMode = static_cast<EWindowMode::Type>(Index); }));
    AddRow(LOCTEXT("Resolution", "Resolution"), MakeChoice(ResolutionLabels, Resolutions.IndexOfByKey(DraftResolution),
        [this](int32 Index) { DraftResolution = Resolutions[Index]; }));
    AddRow(LOCTEXT("Quality", "Graphics quality"), MakeChoice(Qualities, DraftQuality,
        [this](int32 Index) { DraftQuality = Index; }));
    AddRow(LOCTEXT("Language", "Language"), MakeChoice(Languages, DraftLanguage == TEXT("zh-Hans") ? 1 : 0,
        [this](int32 Index) { DraftLanguage = Index == 1 ? TEXT("zh-Hans") : TEXT("en"); }));
    AddRow(LOCTEXT("Volume", "Master volume"), SNew(SSlider).SliderBarColor(Style.MutedColor).SliderHandleColor(Style.AccentColor).Value(DraftVolume)
        .OnValueChanged_Lambda([this](float Value) { DraftVolume = Value; }));
    AddRow(LOCTEXT("Look", "Mouse sensitivity"), SNew(SSlider).SliderBarColor(Style.MutedColor).SliderHandleColor(Style.AccentColor).Value((DraftSensitivity - 0.25f) / 3.75f)
        .OnValueChanged_Lambda([this](float Value) { DraftSensitivity = 0.25f + Value * 3.75f; }));

    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(0.008f, 0.01f, 0.012f, 1.0f))
        .Padding(72)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(SBox).WidthOverride(660)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
                    [SNew(STextBlock).Text(LOCTEXT("Category", "DISPLAY   /   AUDIO   /   INPUT"))
                        .ColorAndOpacity(Style.AccentColor).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 28)
                    [SNew(STextBlock).Text(LOCTEXT("Title", "Settings"))
                        .ColorAndOpacity(Style.TextColor).Font(FCoreStyle::GetDefaultFontStyle("Bold", 36))]
                    + SVerticalBox::Slot().AutoHeight()[Rows]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 18)
                    [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12)).Text(LOCTEXT("LanguageNote", "Language preference is saved. Translations are coming later."))
                        .AutoWrapText(true).ColorAndOpacity(Style.MutedColor)]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 20)
                    [SAssignNew(Feedback, STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 13)).AutoWrapText(true).ColorAndOpacity(Style.AccentColor)
                        .Text(LOCTEXT("Hint", "Display changes can be reverted before saving."))]
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 8, 0)
                        [SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8, 6)).ButtonStyle(&UBTBUISettings::ButtonStyle())
                            .OnClicked_Lambda([this]() { CancelChanges(); return FReply::Handled(); })
                            [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).Text_Lambda([this]() { return IsAwaitingConfirmation()
                                ? LOCTEXT("Revert", "REVERT") : LOCTEXT("Back", "BACK"); })]]
                        + SHorizontalBox::Slot().FillWidth(1)
                        [SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8, 6)).ButtonStyle(&UBTBUISettings::ButtonStyle())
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
                            [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).Text_Lambda([this]() { return IsAwaitingConfirmation()
                                ? LOCTEXT("Keep", "KEEP CHANGES") : LOCTEXT("Apply", "APPLY & SAVE"); })]]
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
    // Reload before merging so pause-menu volume edits cannot overwrite the selected language.
    Preferences = UBTBGameSettings::LoadOrCreate();
    Preferences->MasterVolume = DraftVolume;
    Preferences->MouseSensitivity = DraftSensitivity;
    Preferences->Language = DraftLanguage;
    Preferences->Apply(GetWorld());
    const bool bSaved = Preferences->Save();
    if (Feedback)
    {
        Feedback->SetText(bSaved ? LOCTEXT("Saved", "Preferences saved.")
            : LOCTEXT("SaveFailed", "Could not save preferences. Please try again."));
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
            Feedback->SetText(LOCTEXT("Reverted", "Display changes reverted. Choose a mode to try again."));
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
            Feedback->SetText(FText::Format(LOCTEXT("Countdown", "Keep this display mode? Reverting in {0}s."), Remaining));
        }
    }
}

void UBTBSettingsWidget::NativeDestruct()
{
    RevertVideo();
    Super::NativeDestruct();
}

#undef LOCTEXT_NAMESPACE
