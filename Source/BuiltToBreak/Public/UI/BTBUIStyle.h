// Project-level UI style. Widgets read one settings object so colors and sizes are data-driven.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BTBUIStyle.generated.h"

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "BTB UI"))
class BUILTTOBREAK_API UBTBUISettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    UBTBUISettings();

    static const UBTBUISettings& Get();

    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor PanelColor = FLinearColor(0.02f, 0.045f, 0.07f, 0.88f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor AccentColor = FLinearColor(0.22f, 0.78f, 1.0f, 1.0f);

    UPROPERTY(Config, EditAnywhere, Category = "Colors")
    FLinearColor TextColor = FLinearColor(0.93f, 0.96f, 1.0f, 1.0f);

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
