// Project-level UI style. Widgets read one settings object so colors and sizes are data-driven.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Components/ComboBoxString.h"
#include "Styling/SlateBrush.h"
#include "BTBUIStyle.generated.h"

class UButton;
// UMG exposes selected text color and font only at construction.
UCLASS()
class BUILTTOBREAK_API UBTBChoiceBox : public UComboBoxString
{
    GENERATED_BODY()

public:
    UBTBChoiceBox(const FObjectInitializer& Initializer);
};

class UBorder;

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "BTB UI"))
class BUILTTOBREAK_API UBTBUISettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    UBTBUISettings();

    static const UBTBUISettings& Get();

    // Shared controls keep pointer, keyboard focus and disabled states consistent across screens.
    static const FButtonStyle& ButtonStyle();
    static const FButtonStyle& PrimaryButtonStyle();
    static const FButtonStyle& TabButtonStyle(bool bSelected);
    static void StyleButton(UButton* Button);
    static void StylePrimaryButton(UButton* Button);
    static const FComboBoxStyle& ComboStyle();
    static void StylePanel(UBorder* Panel);
    static const FSlateBrush& CardBrush();
    static const FSlateBrush& RowBrush();

    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor PanelColor = FLinearColor(0.005f, 0.013f, 0.023f, 0.76f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor AccentColor = FLinearColor(0.4f, 0.91f, 0.86f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor TextColor = FLinearColor(0.92f, 0.91f, 0.87f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor MutedColor = FLinearColor(0.62f, 0.68f, 0.74f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor WarningColor = FLinearColor(1.0f, 0.58f, 0.2f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor DangerColor = FLinearColor(1.0f, 0.28f, 0.24f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor SurfaceColor = FLinearColor(0.031f, 0.070f, 0.098f, 0.80f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor OutlineColor = FLinearColor(0.62f, 0.68f, 0.74f, 0.24f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor OnAccentColor = FLinearColor(0.006f, 0.019f, 0.028f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Layout", meta = (ClampMin = "0", ClampMax = "32"))
    float CornerRadius = 8.0f;

    UPROPERTY(Config, EditAnywhere, Category = "Type", meta = (ClampMin = "8", ClampMax = "96"))
    int32 TitleFontSize = 30;

    UPROPERTY(Config, EditAnywhere, Category = "Type", meta = (ClampMin = "8", ClampMax = "96"))
    int32 BodyFontSize = 18;

    UPROPERTY(Config, EditAnywhere, Category = "Type", meta = (ClampMin = "8", ClampMax = "96"))
    int32 HintFontSize = 14;
};
