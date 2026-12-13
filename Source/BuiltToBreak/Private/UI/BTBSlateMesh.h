// Small untextured Slate batches for the horizon and depth-sorted Design silhouettes.
#pragma once

#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Framework/Application/SlateApplication.h"

struct FBTBSlateMesh
{
    const FGeometry& Geometry;
    FSlateWindowElementList& Elements;
    int32 Layer;
    TArray<FSlateVertex> Vertices;
    TArray<SlateIndex> Indices;

    void Quad(FVector2D A, FVector2D B, FVector2D C, FVector2D D, FColor Top, FColor Bottom)
    {
        if (Vertices.Num() > 65000)
        {
            Flush();
        }
        const int32 Start = Vertices.Num();
        for (auto Point : {A, B, C, D})
        {
            Vertices.Add(FSlateVertex::Make(Geometry.GetAccumulatedRenderTransform(), FVector2f(Point),
                FVector2f(0.5f), Vertices.Num() < Start + 2 ? Top : Bottom));
        }
        for (int32 Corner : {0, 1, 2, 0, 2, 3})
        {
            Indices.Add(Start + Corner);
        }
    }

    void Flush()
    {
        const auto Brush = FCoreStyle::Get().GetBrush("WhiteBrush");
        const auto Resource = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*Brush, FVector2f(1), 1);
        FSlateDrawElement::MakeCustomVerts(Elements, Layer, Resource, Vertices, Indices, nullptr, 0, 0);
        Vertices.Reset();
        Indices.Reset();
    }
};
