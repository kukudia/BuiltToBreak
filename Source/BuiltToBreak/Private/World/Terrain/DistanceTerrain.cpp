// Samples one shared grid at column spacing and omits cells with detailed, editable collision.
#include "World/Terrain/DistanceTerrain.h"

#include "ProceduralMeshComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "World/WorldStreaming.h"

namespace BTB::World
{
namespace
{
// Short flight movements reuse the height samples. The terrain window recenters on a larger grid.
constexpr int32 WindowSnapColumns = 4;
constexpr int32 MaxWindowRadiusColumns = 40;

int32 SnapColumn(int32 Coordinate)
{
    return FMath::FloorToInt(static_cast<double>(Coordinate) / WindowSnapColumns) * WindowSnapColumns;
}
}

void FDistanceTerrain::Refresh(UProceduralMeshComponent& Mesh, const FWorldSession& Session, FIntVector FocusColumn,
    float ViewDistanceCm, bool bLoadedColumnsChanged)
{
    const FWorldGenerationSettings& Settings = Session.GetSettings();
    const int32 Range = FMath::Clamp(FMath::CeilToInt(ViewDistanceCm / Settings.GetColumnSpanCm()),
        FMath::Min(Settings.LoadRadius + WindowSnapColumns, MaxWindowRadiusColumns), MaxWindowRadiusColumns);
    const int32 Limit = Settings.WorldRadiusInChunks;
    const FIntPoint Center(SnapColumn(FMath::Clamp(FocusColumn.X, -Limit, Limit)),
        SnapColumn(FMath::Clamp(FocusColumn.Y, -Limit, Limit)));
    const FIntRect Window(FMath::Max(-Limit, Center.X - Range), FMath::Max(-Limit, Center.Y - Range),
        FMath::Min(Limit + 1, Center.X + Range + 1), FMath::Min(Limit + 1, Center.Y + Range + 1));
    if (SampledWindow != Window)
    {
        SampleWindow(Session, Window);
    }
    else if (!bLoadedColumnsChanged)
    {
        return;
    }

    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_RefreshDistanceTerrain);
    const int32 Width = Window.Width();
    const int32 VertexStride = Width + 1;
    Indices.Reset(Width * Window.Height() * 6);
    for (int32 Y = Window.Min.Y; Y < Window.Max.Y; ++Y)
    {
        for (int32 X = Window.Min.X; X < Window.Max.X; ++X)
        {
            if (Session.HasColumn(FIntVector(X, Y, 0)))
            {
                continue;
            }
            const int32 A = (Y - Window.Min.Y) * VertexStride + X - Window.Min.X;
            const int32 B = A + VertexStride;
            Indices.Add(A);
            Indices.Add(B);
            Indices.Add(B + 1);
            Indices.Add(A);
            Indices.Add(B + 1);
            Indices.Add(A + 1);
        }
    }

    static const TArray<FProcMeshTangent> NoTangents;
    if (Indices.IsEmpty())
    {
        Mesh.ClearMeshSection(0);
    }
    else
    {
        Mesh.CreateMeshSection_LinearColor(0, Positions, Indices, Normals, UVs, Colors, NoTangents, false);
    }
}

void FDistanceTerrain::SampleWindow(const FWorldSession& Session, FIntRect Window)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_SampleDistanceTerrain);
    const FWorldGenerationSettings& Settings = Session.GetSettings();
    const double Span = Settings.GetColumnSpanCm();
    const int32 Chunk = Settings.ChunkSize;
    const double Offset = Settings.CellSizeCm;
    const int32 NumVertices = (Window.Width() + 1) * (Window.Height() + 1);
    const int32 Stride = Window.Width() + 1;
    SampledWindow = Window;
    Positions.SetNumUninitialized(NumVertices);
    Normals.SetNumUninitialized(NumVertices);
    UVs.SetNumUninitialized(NumVertices);
    Colors.SetNumUninitialized(NumVertices);
    for (int32 Y = Window.Min.Y; Y <= Window.Max.Y; ++Y)
    {
        for (int32 X = Window.Min.X; X <= Window.Max.X; ++X)
        {
            const int32 Index = (Y - Window.Min.Y) * Stride + X - Window.Min.X;
            const double Height = Session.SampleBaseHeightCm(X * Chunk, Y * Chunk) - Offset;
            Positions[Index] = FVector(X * Span, Y * Span, Height);
            UVs[Index] = FVector2D(X, Y);
            const float Tint = FMath::Clamp(static_cast<float>(Height / 3400.0), 0.46f, 0.83f);
            Colors[Index] = FLinearColor(0.25f, 0.19f, 0.135f) * Tint;
        }
    }
    for (int32 Row = 0; Row <= Window.Height(); ++Row)
    {
        for (int32 Col = 0; Col <= Window.Width(); ++Col)
        {
            const int32 Index = Row * Stride + Col;
            const FVector& LowX = Positions[Row * Stride + FMath::Max(0, Col - 1)];
            const FVector& HighX = Positions[Row * Stride + FMath::Min(Window.Width(), Col + 1)];
            const FVector& LowY = Positions[FMath::Max(0, Row - 1) * Stride + Col];
            const FVector& HighY = Positions[FMath::Min(Window.Height(), Row + 1) * Stride + Col];
            Normals[Index] = FVector::CrossProduct(HighX - LowX, HighY - LowY).GetSafeNormal();
        }
    }
}
}
