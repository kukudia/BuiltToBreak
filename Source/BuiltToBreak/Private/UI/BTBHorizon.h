// Decorative non-interactive background, independent of menu focus and input.
#pragma once
#include "Blueprint/UserWidget.h"
#include "BTBHorizon.generated.h"

UCLASS()
class UBTBHorizon : public UUserWidget
{
    GENERATED_BODY()

    int32 NativePaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&,
        int32, const FWidgetStyle&, bool) const override;
};
