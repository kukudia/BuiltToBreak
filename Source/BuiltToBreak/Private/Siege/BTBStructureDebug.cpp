// PIE overlay: inspect collision runs, the last blast and disconnected modules without modifying physics.
#include "Siege/BTBStructureActor.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#if ENABLE_DRAW_DEBUG
static TAutoConsoleVariable<int32> CVarStructureDebug(TEXT("btb.StructureDebug"), 0,
    TEXT("Bit mask: 1 collision, 2 blast, 4 detached, 8 chunks and connectors, 15 all. Zero disables."));
static TAutoConsoleVariable<float> CVarStructureRadius(TEXT("btb.StructureRadius"), 2000,
    TEXT("Inspection radius around cursor hit in cm. Zero shows whole base."));
#endif

void ABTBStructureActor::DrawStructureDebug()
{
#if ENABLE_DRAW_DEBUG
    const int32 Mask = CVarStructureDebug.GetValueOnGameThread();
    if (!Mask || !GEngine)
    {
        return;
    }
    UWorld* World = GetWorld();
    auto* PC = World->GetFirstPlayerController();
    FHitResult Hit;
    const FVector Focus = PC && PC->GetHitResultUnderCursor(ECC_Visibility, false, Hit)
        ? Hit.ImpactPoint : LastRadius > 0 ? LastBlast : GetActorLocation();
    const double Radius = CVarStructureRadius.GetValueOnGameThread();
    int32 Drawn = 0;
    const auto Draw = [&](const FBox& Box, const FColor& Color)
    {
        if (Drawn < 512 && (Radius <= 0 || Box.ComputeSquaredDistanceToPoint(Focus) <= Radius * Radius))
        {
            DrawDebugBox(World, Box.GetCenter(), Box.GetExtent(), Color, false, -1, 1, 2);
            ++Drawn;
        }
    };
    if (Mask & 8)
    {
        for (const auto& Cell : Connectivity.GetCells())
        {
            const FVector Min = FVector(Cell.Key) * BTB::Assembly::FChunkConnectivity::Width;
            Draw(FBox(Min, Min + FVector(800)).TransformBy(GetActorTransform()), FColor::Blue);
            for (const auto& Cluster : Cell.Clusters)
            {
                if (Drawn >= 512)
                {
                    break;
                }
                if (!IsModuleAlive(Cluster.Members[0]))
                {
                    continue;
                }
                const FVector Center = OrderedModules[Cluster.Members[0]]->GetComponentLocation();
                if (Radius > 0 && FVector::DistSquared(Center, Focus) > Radius * Radius)
                {
                    continue;
                }
                const FColor Color = Cluster.bSupported ? FColor::Green :
                    FLinearColor::MakeFromHSV8(uint8(Cluster.Members[0] * 71), 180, 255).ToFColor(true);
                DrawDebugPoint(World, Center, 12, Color, false, -1, 1);
                ++Drawn;
                for (int32 Exit : Cluster.Exits)
                {
                    if (Drawn < 512 && Connectivity.Resolve(Exit) && IsModuleAlive(Exit))
                    {
                        DrawDebugLine(World, Center, OrderedModules[Exit]->GetComponentLocation(), Color, false, -1, 1, 1);
                        ++Drawn;
                    }
                }
            }
        }
    }
    if (Mask & 4)
    {
        for (int32 Index : LastDetached)
        {
            Draw(OrderedModules[Index]->Bounds.GetBox(), FColor::Red);
        }
    }
    if ((Mask & 2) && LastRadius > 0)
    {
        DrawDebugSphere(World, LastBlast, LastRadius, 20, FColor::Yellow, false, -1, 1, 3);
        for (int32 Id : LastBlastCells)
        {
            Draw(BlastBuckets[Id].Bounds, FColor::Cyan);
        }
    }
    int32 Boxes = 0;
    for (const auto& Group : CollisionGroups)
    {
        Boxes += Group.Active;
        if (Mask & 1)
        {
            for (int32 Slot = 0; Slot < Group.Active; ++Slot)
            {
                auto* Box = Slot ? Group.Spare[Slot - 1] : Group.Box;
                Draw(Box->Bounds.GetBox(), Group.bDamaged ? FColor::Orange : FColor::Green);
            }
        }
    }
    GEngine->AddOnScreenDebugMessage(0x42544201, 0.1f, FColor::White,
        FString::Printf(TEXT("Structure Debug | mesh slots %d/%d | packed boxes %d | rebuilt %d | cells %d | candidates %d | dirty chunks %d | cluster BFS %d | detached %d | debris %d pending %d | drawn %d/512"),
            GetVisualInstanceCount(), GetModuleCount(), Boxes, LastRebuilt, LastBlastCells.Num(), LastCandidates, Connectivity.Rebuilt, LastVisited, LastDetached.Num(), Debris.Num(), PendingDebris.Num(), Drawn));
#endif
}
