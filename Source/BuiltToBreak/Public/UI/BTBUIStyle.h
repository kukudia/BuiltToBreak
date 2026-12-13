// Project-level UI style. Widgets read one settings object so colors and sizes are data-driven.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Components/ComboBoxString.h"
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
    static void StyleButton(UButton* Button);
    static const FComboBoxStyle& ComboStyle();
    static void StylePanel(UBorder* Panel);

    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor PanelColor = FLinearColor(0.022f, 0.027f, 0.032f, 0.97f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor AccentColor = FLinearColor(0.34f, 0.82f, 0.76f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor TextColor = FLinearColor(0.92f, 0.91f, 0.87f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor MutedColor = FLinearColor(0.62f, 0.68f, 0.74f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor WarningColor = FLinearColor(1.0f, 0.58f, 0.2f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor DangerColor = FLinearColor(1.0f, 0.28f, 0.24f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Type", meta = (ClampMin = "8", ClampMax = "96"))
    int32 TitleFontSize = 30;

    UPROPERTY(Config, EditAnywhere, Category = "Type", meta = (ClampMin = "8", ClampMax = "96"))
    int32 BodyFontSize = 18;

    UPROPERTY(Config, EditAnywhere, Category = "Type", meta = (ClampMin = "8", ClampMax = "96"))
    int32 HintFontSize = 14;
};
