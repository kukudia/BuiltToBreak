// Shared flat-shaded centimeter primitives for editor mesh recipes.
#pragma once
#include "StaticMeshAttributes.h"

namespace BTB::MeshRecipe
{
inline void AddBox(FMeshDescription& Description, FStaticMeshAttributes& Attributes, FPolygonGroupID Group,
    const FVector3f& Center, const FVector3f& Size)
{
    auto Positions = Attributes.GetVertexPositions();
    auto UV = Attributes.GetVertexInstanceUVs();
    auto Normals = Attributes.GetVertexInstanceNormals();
    auto Tangents = Attributes.GetVertexInstanceTangents();
    auto Signs = Attributes.GetVertexInstanceBinormalSigns();
    const FVector3f Half = Size * 0.5f;
    constexpr float SignsU[] = {-1, -1, 1, 1};
    constexpr float SignsV[] = {-1, 1, 1, -1};
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        const int32 U = (Axis + 1) % 3;
        const int32 V = (Axis + 2) % 3;
        for (const float FaceSign : {-1.0f, 1.0f})
        {
            FVector3f Normal = FVector3f::ZeroVector;
            FVector3f Tangent = FVector3f::ZeroVector;
            Normal[Axis] = FaceSign;
            Tangent[U] = FaceSign;
            FVertexInstanceID Corners[4];
            for (int32 Index = 0; Index < 4; ++Index)
            {
                FVector3f Point = Center;
                Point[Axis] += FaceSign * Half[Axis];
                Point[U] += FaceSign * SignsU[Index] * Half[U];
                Point[V] += SignsV[Index] * Half[V];
                const FVertexID Vertex = Description.CreateVertex();
                Positions[Vertex] = Point;
                Corners[Index] = Description.CreateVertexInstance(Vertex);
                Normals[Corners[Index]] = Normal;
                Tangents[Corners[Index]] = Tangent;
                Signs[Corners[Index]] = 1.0f;
                UV.Set(Corners[Index], 0, FVector2f(SignsU[Index], SignsV[Index]) * 0.5f + FVector2f(0.5f));
            }
            Description.CreatePolygon(Group, MakeArrayView(Corners));
        }
    }
}

}
