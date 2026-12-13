// Full-bleed atmospheric backdrop drawn at viewport resolution, with a dark reading edge.
#include "UI/BTBHorizon.h"
#include "UI/BTBSlateMesh.h"

int32 UBTBHorizon::NativePaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
    FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const
{
    FBTBSlateMesh Mesh{Geometry, Elements, Layer};
    const auto Size = Geometry.GetLocalSize();
    const double W = Size.X, H = Size.Y;
    Mesh.Quad({0,0},{W,0},{W,H},{0,H}, FColor(10,22,35), FColor(94,151,159));
    for (int32 Band = 0; Band < 4; ++Band)
    {
        auto Ridge = [&](double X)
        {
            const double T = X * 6 + Band * 14;
            const double Height = 0.58 + Band * 0.104 + 0.075 * FMath::Sin(2.4 * T)
                + 0.035 * FMath::PerlinNoise1D(T * 4) + 0.015 * FMath::PerlinNoise1D(T * 17);
            return FVector2D(X * W, Height * H);
        };
        const FColor Top(52 - Band * 14, 94 - Band * 24, 107 - Band * 24);
        FVector2D A = Ridge(0);
        for (int32 I = 1; I <= 320; ++I)
        {
            const FVector2D B = Ridge(I / 320.0);
            Mesh.Quad(A, B, {B.X,H}, {A.X,H}, Top, FColor(7,16,24));
            A = B;
        }
    }
    Mesh.Quad({0,0},{0,H},{W,H},{W,0}, FColor(5,12,20,250), FColor(5,12,20,40));
    Mesh.Flush();
    return Layer;
}
