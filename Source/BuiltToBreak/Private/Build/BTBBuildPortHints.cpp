// Depth-tested, single-batch connector guides. The session owns exposure; the camera owns emphasis.
#include "Build/BTBBuildStage.h"

#include "Components/LineBatchComponent.h"
#include "Engine/World.h"

namespace
{
const TArray<FVector2D>& RoundedPort()
{
    static const TArray<FVector2D> Shape = []()
    {
        TArray<FVector2D> Points;
        for (int32 Corner = 0; Corner < 4; ++Corner)
        {
            const FVector2D Center(Corner == 0 || Corner == 3 ? 30 : -30, Corner < 2 ? 30 : -30);
            for (int32 I = 0; I <= 4; ++I)
            {
                const double Angle = (Corner + I * 0.25) * UE_DOUBLE_HALF_PI;
                Points.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * 10);
            }
        }
        return Points;
    }();
    return Shape;
}
}

void ABTBBuildStage::DrawPorts(float DeltaSeconds)
{
    if (!bShowPorts && PortStrength.IsEmpty())
    {
        return;
    }
    auto* Batch = GetWorld()->GetLineBatcher(UWorld::ELineBatcherType::World);
    if (!Batch)
    {
        return;
    }
    const auto& Ports = Workshop->ExposedPorts();
    PortStrength.SetNumZeroed(Ports.Num());
    const auto& Shape = RoundedPort();
    TArray<FBatchedLine> Lines;
    const double Range = Workshop->GetBuildRangeCm();
    for (int32 Index = 0; Index < Ports.Num(); ++Index)
    {
        const auto& Port = Ports[Index];
        const FVector Sight = Workshop->GetCameraLocation() - Port.Position;
        const double Distance = Sight.Size();
        const bool bVisible = bShowPorts && Distance <= Range && (Sight | Port.Normal) > 0;
        const bool bActive = LastPreview.Anchor.IsSet() && LastPreview.Anchor->Equals(Port.Position, 0.1);
        const float Target = !bVisible ? 0.f : bActive ? 1.f : 0.76f - 0.42f * float(Distance / Range);
        float& Fade = PortStrength[Index];
        Fade = FMath::FInterpConstantTo(Fade, Target, DeltaSeconds, bVisible ? 5.5f : 4.f);
        if (Fade < 0.02f)
        {
            continue;
        }
        FVector Right, Up;
        Port.Normal.FindBestAxisVectors(Right, Up);
        const FVector Center = Port.Position + Port.Normal * 1.5;
        auto Project = [&](FVector2D P)
        {
            return Center + (Right * P.X + Up * P.Y) * (0.88 + Fade * 0.2);
        };
        FVector Previous = Project(Shape.Last());
        for (FVector2D P : Shape)
        {
            const FVector Next = Project(P);
            Lines.Emplace(Previous, Next, FLinearColor::White.CopyWithNewOpacity(Fade),
                0.f, float(FMath::Max(1.6, Distance / 480.0)) * (0.8f + Fade), SDPG_World);
            Previous = Next;
        }
    }
    if (!Lines.IsEmpty())
    {
        Batch->DrawLines(Lines);
    }
    else if (!bShowPorts)
    {
        PortStrength.Reset();
    }
}
