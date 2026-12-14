// Builds the shared settings page and owns the timed video-confirmation transaction.
#include "UI/Settings/BTBSettingsWidget.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBTypography.h"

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
    Modes = {MakeShared<FString>(BTB_TEXT("Fullscreen", "全屏")), MakeShared<FString>(BTB_TEXT("Borderless", "无边框")),
        MakeShared<FString>(BTB_TEXT("Windowed", "窗口化"))};
    Languages = {MakeShared<FString>(TEXT("English")), MakeShared<FString>(TEXT("简体中文"))};
    Qualities = {MakeShared<FString>(BTB_TEXT("Low", "低")), MakeShared<FString>(BTB_TEXT("Medium", "中")),
        MakeShared<FString>(BTB_TEXT("High", "高")), MakeShared<FString>(BTB_TEXT("Epic", "极高"))};
    if (DraftQuality < 0 || DraftQuality >= Qualities.Num())
    {
        DraftQuality = Qualities.Add(MakeShared<FString>(BTB_TEXT("Custom", "自定义")));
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
    auto AddRow = [&Rows, &Style](FText Label, TSharedRef<SWidget> Control)
    {
        Rows->AddSlot().AutoHeight().Padding(0, 6)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(0.45f).VAlign(VAlign_Center)
            [SNew(STextBlock).Text(Label).ColorAndOpacity(Style.TextColor)
                .Font(BTB::UI::Font("Regular", 16))]
            + SHorizontalBox::Slot().FillWidth(0.55f)[Control]
        ];
    };
    AddRow(FText::FromString(BTB_TEXT("Display mode", "显示模式")), MakeChoice(Modes, static_cast<int32>(DraftMode),
        [this](int32 Index) { DraftMode = static_cast<EWindowMode::Type>(Index); }));
    AddRow(FText::FromString(BTB_TEXT("Resolution", "分辨率")), MakeChoice(ResolutionLabels, Resolutions.IndexOfByKey(DraftResolution),
        [this](int32 Index) { DraftResolution = Resolutions[Index]; }));
    AddRow(FText::FromString(BTB_TEXT("Graphics quality", "画质")), MakeChoice(Qualities, DraftQuality,
        [this](int32 Index) { DraftQuality = Index; }));
    AddRow(FText::FromString(BTB_TEXT("Language", "语言")), MakeChoice(Languages, DraftLanguage == TEXT("zh-Hans") ? 1 : 0,
        [this](int32 Index) { DraftLanguage = Index == 1 ? TEXT("zh-Hans") : TEXT("en"); }));
    AddRow(FText::FromString(BTB_TEXT("Master volume", "主音量")), SNew(SSlider).SliderBarColor(Style.MutedColor).SliderHandleColor(Style.AccentColor).Value(DraftVolume)
        .OnValueChanged_Lambda([this](float Value) { DraftVolume = Value; }));
    AddRow(FText::FromString(BTB_TEXT("Mouse sensitivity", "鼠标灵敏度")), SNew(SSlider).SliderBarColor(Style.MutedColor).SliderHandleColor(Style.AccentColor).Value((DraftSensitivity - 0.25f) / 3.75f)
        .OnValueChanged_Lambda([this](float Value) { DraftSensitivity = 0.25f + Value * 3.75f; }));

    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(0.008f, 0.01f, 0.012f, 0.92f))
        .Padding(72)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(SBox).WidthOverride(660)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
                    [SNew(STextBlock).Text(FText::FromString(BTB_TEXT("P R E F E R E N C E S", "偏好设置")))
                        .ColorAndOpacity(Style.AccentColor).Font(BTB::UI::Font("Bold", 12))]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 28)
                    [SNew(STextBlock).Text(FText::FromString(BTB_TEXT("Settings", "设置")))
                        .ColorAndOpacity(Style.TextColor).Font(BTB::UI::Font("Bold", 36))]
                    + SVerticalBox::Slot().AutoHeight()[Rows]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 18)
                    [SNew(STextBlock).Font(BTB::UI::Font("Regular", 12)).Text(FText::FromString(BTB_TEXT("Language changes apply when saved.", "保存后切换语言。")))
                        .AutoWrapText(true).ColorAndOpacity(Style.MutedColor)]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 20)
                    [SAssignNew(Feedback, STextBlock).Font(BTB::UI::Font("Regular", 13)).AutoWrapText(true).ColorAndOpacity(Style.AccentColor)
                        .Text(FText::FromString(BTB_TEXT("Display changes can be reverted before saving.", "保存前可还原显示设置。")))]
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 8, 0)
                        [SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(8, 6)).ButtonStyle(&UBTBUISettings::ButtonStyle())
                            .OnClicked_Lambda([this]() { CancelChanges(); return FReply::Handled(); })
                            [SNew(STextBlock).Font(BTB::UI::Font("Bold", 13)).Text_Lambda([this]() { return IsAwaitingConfirmation()
                                ? FText::FromString(BTB_TEXT("REVERT", "还原")) : FText::FromString(BTB_TEXT("BACK", "返回")); })]]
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
                            [SNew(STextBlock).Font(BTB::UI::Font("Bold", 13)).Text_Lambda([this]() { return IsAwaitingConfirmation()
                                ? FText::FromString(BTB_TEXT("KEEP CHANGES", "保留更改")) : FText::FromString(BTB_TEXT("APPLY & SAVE", "应用并保存")); })]]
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
    const bool bLanguageChanged = BTB::UI::Chinese() != (DraftLanguage == TEXT("zh-Hans"));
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
        Feedback->SetText(bSaved ? FText::FromString(BTB_TEXT("Preferences saved.", "已保存设置。"))
            : FText::FromString(BTB_TEXT("Could not save preferences. Please try again.", "保存失败，请重试。")));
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
            Feedback->SetText(FText::FromString(BTB_TEXT("Display changes reverted. Choose a mode to try again.", "已还原显示设置，请重新选择。")));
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
            Feedback->SetText(FText::Format(FText::FromString(BTB_TEXT("Keep this display mode? Reverting in {0}s.", "保留当前显示模式？{0} 秒后自动还原。")), Remaining));
        }
    }
}

void UBTBSettingsWidget::NativeDestruct()
{
    RevertVideo();
    Super::NativeDestruct();
}

#undef LOCTEXT_NAMESPACE
