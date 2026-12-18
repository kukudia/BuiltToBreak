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
    TEXT("Bit mask: 1 collision, 2 blast, 4 detached, 7 all. Zero disables."));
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
        FString::Printf(TEXT("Structure Debug | mesh slots %d/%d | packed boxes %d | rebuilt %d | cells %d | candidates %d | BFS %d | detached %d | drawn %d/512"),
            GetVisualInstanceCount(), GetModuleCount(), Boxes, LastRebuilt, LastBlastCells.Num(), LastCandidates, LastVisited, LastDetached.Num(), Drawn));
#endif
}
