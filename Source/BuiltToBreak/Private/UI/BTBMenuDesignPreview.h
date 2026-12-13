// Read-only Design schematic shared by the main menu and Workshop library.
#pragma once

#include "Blueprint/UserWidget.h"
#include "BTBMenuDesignPreview.generated.h"

namespace BTB::Design { struct FDesignDocument; }

UCLASS()
class UBTBMenuDesignPreview : public UUserWidget
{
    GENERATED_BODY()

public:
    bool LoadDesign(const FString& Path);
    void SetDesign(const BTB::Design::FDesignDocument& Design);
    void Clear();
    int32 GetPartCount() const { return Parts.Num(); }

protected:
    int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
    struct FOutline
    {
        FVector2D Corners[8];
        double Depth = 0;
        bool bTurret = false;
    };
    TArray<FOutline> Parts;
    FBox2D Bounds{ForceInit};
};
