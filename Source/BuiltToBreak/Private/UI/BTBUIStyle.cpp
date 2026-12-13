// Shared visual tokens and control states for UMG menus, Workshop and Slate pause/settings.
#include "UI/BTBUIStyle.h"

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
        .SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.065f, 0.075f, 0.08f), 6.0f,
            FLinearColor(0.13f, 0.16f, 0.17f), 1.0f))
        .SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.10f, 0.19f, 0.18f), 6.0f,
            Get().AccentColor, 1.0f))
        .SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.04f, 0.11f, 0.10f), 6.0f,
            Get().AccentColor, 1.0f))
        .SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.035f, 0.04f, 0.045f), 6.0f))
        .SetNormalForeground(Get().TextColor)
        .SetHoveredForeground(FLinearColor::White)
        .SetPressedForeground(Get().AccentColor)
        .SetDisabledForeground(Get().MutedColor * 0.5f)
        .SetNormalPadding(FMargin(14.0f, 9.0f))
        .SetPressedPadding(FMargin(14.0f, 10.0f, 14.0f, 8.0f));
    return Style;
}

void UBTBUISettings::StyleButton(UButton* Button)
{
    Button->SetStyle(ButtonStyle());
    Button->SetBackgroundColor(FLinearColor::White);
    Button->SetColorAndOpacity(Get().TextColor);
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
    InitFont(FCoreStyle::GetDefaultFontStyle("Regular", 15));
    SetWidgetStyle(UBTBUISettings::ComboStyle());
    SetContentPadding(FMargin(6, 3));
}

void UBTBUISettings::StylePanel(UBorder* Panel)
{
    Panel->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White, 8.0f));
}
