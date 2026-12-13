// Projects the selected design's persisted part poses into a fitted orthographic wireframe.
#include "UI/BTBMenuDesignPreview.h"
#include "UI/BTBUIStyle.h"

#include "Design/Parts/PartCatalog.h"

#include "Design/DesignStore.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"

void UBTBMenuDesignPreview::Clear()
{
    Parts.Reset();
    Bounds = FBox2D(ForceInit);
    InvalidateLayoutAndVolatility();
}

bool UBTBMenuDesignPreview::LoadDesign(const FString& Path)
{
    using namespace BTB::Design;
    FDesignCatalog Catalog;
    FDesignDocument Design;
    FString Error;
    if (!LoadPartCatalog(Catalog, Error) ||
        !FDesignStore::Load(Path, Catalog, Design, Error))
    {
        Clear();
        return false;
    }
    SetDesign(Design);
    return true;
}

void UBTBMenuDesignPreview::SetDesign(const BTB::Design::FDesignDocument& Design)
{
    Clear();
    const FVector Right = FVector(1, -1, 0).GetSafeNormal();
    const FVector Up = FVector(1, 1, 2).GetSafeNormal();
    for (const auto& Part : Design.Parts)
    {
        FOutline& Outline = Parts.AddDefaulted_GetRef();
        Outline.bTurret = Part.bTurret;
        for (int32 Index = 0; Index < 8; ++Index)
        {
            const FVector Vertex = Part.LocalTransform.TransformPosition(FVector(
                Index & 1 ? 50.0 : -50.0, Index & 2 ? 50.0 : -50.0, Index & 4 ? 50.0 : -50.0));
            const FVector2D Point(Vertex | Right, -(Vertex | Up));
            Outline.Corners[Index] = Point;
            Bounds += Point;
        }
    }
}

int32 UBTBMenuDesignPreview::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
    const FSlateRect& CullingRect, FSlateWindowElementList& Elements, int32 Layer,
    const FWidgetStyle& Style, bool bParentEnabled) const
{
    const FVector2D Size = Geometry.GetLocalSize();
    if (Parts.IsEmpty() || Size.X < 20.0 || Size.Y < 20.0)
    {
        return Layer;
    }
    const FVector2D Span = Bounds.GetSize().ComponentMax(FVector2D(1.0, 1.0));
    const double Fit = FMath::Min((Size.X - 18.0) / Span.X, (Size.Y - 18.0) / Span.Y);
    const FVector2D Offset = Size * 0.5 - Bounds.GetCenter() * Fit;
    const FPaintGeometry Paint = Geometry.ToPaintGeometry();
    // Long strips draw all twelve edges with two short retraces and one closed face.
    constexpr int32 MainStrip[] = {0, 1, 3, 2, 0, 4, 5, 1, 5, 7, 3, 7, 6, 2, 6, 4};
    TArray<FVector2D> Line;
    Line.Reserve(UE_ARRAY_COUNT(MainStrip));
    for (const FOutline& Outline : Parts)
    {
        Line.Reset();
        for (int32 Corner : MainStrip)
        {
            Line.Add(Offset + Outline.Corners[Corner] * Fit);
        }
        FSlateDrawElement::MakeLines(Elements, Layer, Paint, Line, ESlateDrawEffect::None,
            Outline.bTurret ? FLinearColor(1.f, .68f, .26f, .9f) : UBTBUISettings::Get().AccentColor.CopyWithNewOpacity(0.62f),
            true, 1.0f);
    }
    return Layer;
}
