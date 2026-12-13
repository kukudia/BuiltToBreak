// Projects the selected design's persisted part poses into a fitted axonometric silhouette.
#include "UI/BTBMenuDesignPreview.h"
#include "UI/BTBSlateMesh.h"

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
        Outline.Depth = Part.LocalTransform.GetLocation() | FVector(-1, -1, 1);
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
    Parts.StableSort([](const FOutline& A, const FOutline& B) { return A.Depth < B.Depth; });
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
    FBTBSlateMesh Mesh{Geometry, Elements, Layer};
    for (const FOutline& Part : Parts)
    {
        const FVector2D Center = (Part.Corners[0] + Part.Corners[7]) * 0.5;
        auto Point = [&](int32 I) { return Offset + (Center + (Part.Corners[I] - Center) * 0.975) * Fit; };
        // Pick the visible side of each pair from projected winding, including rotated parts.
        constexpr int32 Faces[][4] = {{0,1,3,2},{4,6,7,5},{0,4,5,1},{2,3,7,6},{0,2,6,4},{1,5,7,3}};
        for (const auto& Face : Faces)
        {
            const FVector2D A = Point(Face[0]), B = Point(Face[1]), C = Point(Face[2]), D = Point(Face[3]);
            if (((B - A) ^ (D - A)) <= 0)
            {
                continue;
            }
            const auto Normal = (A + C) * 0.5 - Offset - Center * Fit;
            FColor Shade = Normal.Y < 0 ? FColor(211, 240, 232) :
                Normal.X < 0 ? FColor(87, 150, 160) : FColor(37, 85, 105);
            if (Part.bTurret)
            {
                Shade = Normal.Y < 0 ? FColor(255, 219, 151) : FColor(196, 122, 61);
            }
            Shade.A = uint8(255 * Style.GetColorAndOpacityTint().A);
            Mesh.Quad(A, B, C, D, Shade, Shade);
        }
    }
    Mesh.Flush();
    return Layer;
}
