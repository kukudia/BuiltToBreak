// Shared visual tokens and control states for UMG menus, Workshop and Slate pause/settings.
#include "UI/BTBUIStyle.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBTypography.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Styling/CoreStyle.h"

UBTBUISettings::UBTBUISettings()
{
    CategoryName = TEXT("Game");
    SectionName = TEXT("BTB UI");
}

const UBTBUISettings& UBTBUISettings::Get()
{
    return *GetDefault<UBTBUISettings>();
}

const FButtonStyle& UBTBUISettings::ButtonStyle()
{
    static const FButtonStyle Style = FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(Get().SurfaceColor.CopyWithNewOpacity(0.72f), Get().CornerRadius,
            Get().OutlineColor, 1.f))
        .SetHovered(FSlateRoundedBoxBrush(Get().AccentColor.CopyWithNewOpacity(0.18f), Get().CornerRadius,
            Get().AccentColor.CopyWithNewOpacity(0.8f), 1.f))
        .SetPressed(FSlateRoundedBoxBrush(Get().AccentColor.CopyWithNewOpacity(0.3f), Get().CornerRadius,
            Get().AccentColor, 1.f))
        .SetDisabled(FSlateRoundedBoxBrush(Get().MutedColor.CopyWithNewOpacity(0.05f), Get().CornerRadius,
            Get().MutedColor.CopyWithNewOpacity(0.16f), 1.f))
        .SetNormalForeground(Get().TextColor)
        .SetHoveredForeground(FLinearColor::White)
        .SetPressedForeground(Get().AccentColor)
        .SetDisabledForeground(Get().MutedColor * 0.5f)
        .SetNormalPadding(FMargin(14.0f, 9.0f))
        .SetPressedPadding(FMargin(14.0f, 10.0f, 14.0f, 8.0f));
    return Style;
}

const FButtonStyle& UBTBUISettings::PrimaryButtonStyle()
{
    static const FButtonStyle Style = FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(Get().AccentColor.CopyWithNewOpacity(0.92f), Get().CornerRadius))
        .SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.58f, 1.0f, 0.95f, 1.0f), Get().CornerRadius))
        .SetPressed(FSlateRoundedBoxBrush(Get().AccentColor.CopyWithNewOpacity(0.74f), Get().CornerRadius))
        .SetDisabled(FSlateRoundedBoxBrush(Get().MutedColor.CopyWithNewOpacity(0.12f), Get().CornerRadius,
            Get().MutedColor.CopyWithNewOpacity(0.14f), 1.f))
        .SetNormalForeground(Get().OnAccentColor)
        .SetHoveredForeground(Get().OnAccentColor)
        .SetPressedForeground(Get().OnAccentColor)
        .SetDisabledForeground(Get().MutedColor.CopyWithNewOpacity(0.45f))
        .SetNormalPadding(FMargin(14.0f, 9.0f))
        .SetPressedPadding(FMargin(14.0f, 10.0f, 14.0f, 8.0f));
    return Style;
}

const FButtonStyle& UBTBUISettings::TabButtonStyle(bool bSelected)
{
    static const FButtonStyle Selected = []()
    {
        const auto& S = Get();
        return FButtonStyle()
            .SetNormal(FSlateRoundedBoxBrush(S.AccentColor.CopyWithNewOpacity(0.16f), S.CornerRadius,
                S.AccentColor.CopyWithNewOpacity(0.85f), 1.f))
            .SetHovered(FSlateRoundedBoxBrush(S.AccentColor.CopyWithNewOpacity(0.24f), S.CornerRadius, S.AccentColor, 1.f))
            .SetPressed(FSlateRoundedBoxBrush(S.AccentColor.CopyWithNewOpacity(0.32f), S.CornerRadius, S.AccentColor, 1.f))
            .SetDisabled(FSlateRoundedBoxBrush(S.MutedColor.CopyWithNewOpacity(0.05f), S.CornerRadius,
                S.MutedColor.CopyWithNewOpacity(0.16f), 1.f))
            .SetNormalPadding(FMargin(6.0f, 5.0f))
            .SetPressedPadding(FMargin(6.0f, 6.0f, 6.0f, 4.0f));
    }();
    static const FButtonStyle Idle = []()
    {
        const auto& S = Get();
        return FButtonStyle()
            .SetNormal(FSlateRoundedBoxBrush(S.SurfaceColor.CopyWithNewOpacity(0.55f), S.CornerRadius, S.OutlineColor, 1.f))
            .SetHovered(FSlateRoundedBoxBrush(S.AccentColor.CopyWithNewOpacity(0.16f), S.CornerRadius,
                S.AccentColor.CopyWithNewOpacity(0.7f), 1.f))
            .SetPressed(FSlateRoundedBoxBrush(S.AccentColor.CopyWithNewOpacity(0.26f), S.CornerRadius, S.AccentColor, 1.f))
            .SetDisabled(FSlateRoundedBoxBrush(S.MutedColor.CopyWithNewOpacity(0.05f), S.CornerRadius,
                S.MutedColor.CopyWithNewOpacity(0.16f), 1.f))
            .SetNormalPadding(FMargin(6.0f, 5.0f))
            .SetPressedPadding(FMargin(6.0f, 6.0f, 6.0f, 4.0f));
    }();
    return bSelected ? Selected : Idle;
}

void UBTBUISettings::StyleButton(UButton* Button)
{
    Button->SetStyle(ButtonStyle());
    Button->SetBackgroundColor(FLinearColor::White);
    Button->SetColorAndOpacity(Get().TextColor);
}

void UBTBUISettings::StylePrimaryButton(UButton* Button)
{
    Button->SetStyle(PrimaryButtonStyle());
    Button->SetBackgroundColor(FLinearColor::White);
    Button->SetColorAndOpacity(Get().OnAccentColor);
}

const FComboBoxStyle& UBTBUISettings::ComboStyle()
{
    static const FComboBoxStyle Choice = []()
    {
        FComboBoxStyle Style = FCoreStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
        Style.ComboButtonStyle.ButtonStyle = ButtonStyle();
        return Style;
    }();
    return Choice;
}

UBTBChoiceBox::UBTBChoiceBox(const FObjectInitializer& Initializer)
    : Super(Initializer)
{
    InitForegroundColor(UBTBUISettings::Get().TextColor);
    InitFont(BTB::UI::Font("Regular", 15));
    SetWidgetStyle(UBTBUISettings::ComboStyle());
    SetContentPadding(FMargin(6, 3));
}

void UBTBUISettings::StylePanel(UBorder* Panel)
{
    Panel->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White, Get().CornerRadius + 2.0f));
}

const FSlateBrush& UBTBUISettings::CardBrush()
{
    static const FSlateRoundedBoxBrush Brush = []()
    {
        const auto& S = Get();
        return FSlateRoundedBoxBrush(S.SurfaceColor, S.CornerRadius + 4.0f, S.OutlineColor, 1.f);
    }();
    return Brush;
}

const FSlateBrush& UBTBUISettings::RowBrush()
{
    static const FSlateRoundedBoxBrush Brush = []()
    {
        const auto& S = Get();
        return FSlateRoundedBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.035f),
            FMath::Max(0.0f, S.CornerRadius - 3.0f), FLinearColor(0.0f, 0.0f, 0.0f, 0.0f), 0.f);
    }();
    return Brush;
}
