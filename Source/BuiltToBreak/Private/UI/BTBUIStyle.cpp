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
        .SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.024f, 0.057f, 0.083f, 0.64f), 4.f,
            Get().MutedColor.CopyWithNewOpacity(0.44f), 1.f))
        .SetHovered(FSlateRoundedBoxBrush(Get().AccentColor.CopyWithNewOpacity(0.18f), 4.f,
            Get().AccentColor.CopyWithNewOpacity(0.8f), 1.f))
        .SetPressed(FSlateRoundedBoxBrush(Get().AccentColor.CopyWithNewOpacity(0.3f), 4.f,
            Get().AccentColor, 1.f))
        .SetDisabled(FSlateRoundedBoxBrush(Get().MutedColor.CopyWithNewOpacity(0.05f), 4.f,
            Get().MutedColor.CopyWithNewOpacity(0.16f), 1.f))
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
    InitFont(BTB::UI::Font("Regular", 15));
    SetWidgetStyle(UBTBUISettings::ComboStyle());
    SetContentPadding(FMargin(6, 3));
}

void UBTBUISettings::StylePanel(UBorder* Panel)
{
    Panel->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White, 8.0f));
}
