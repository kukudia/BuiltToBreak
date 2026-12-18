// PIE overlay: inspect collision runs, the last blast and disconnected modules without modifying physics.
#include "Siege/BTBStructureActor.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "Sim/BTBVehicle.h"
#include "Sim/BTBFragment.h"
#include "Sim/BTBHullBody.h"
#include "Siege/UI/BTBSiegeHUD.h"
#include "Siege/Hangars/BTBSiegeHangar.h"
#include "UI/BTBLanguage.h"
#include "UI/BTBUIStyle.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#if ENABLE_DRAW_DEBUG
static TAutoConsoleVariable<int32> CVarStructureDebug(TEXT("btb.StructureDebug"), 0,
    TEXT("Bit mask: 1 collision, 2 blast, 4 detached, 8 chunks and connectors, 16 mesh, 32 debris, 63 all. Zero disables."));
static TAutoConsoleVariable<float> CVarStructureRadius(TEXT("btb.StructureRadius"), 2000,
    TEXT("Inspection radius around cursor hit in cm. Zero shows whole base."));
#endif

#if ENABLE_DRAW_DEBUG
namespace
{
FString SummaryText(int32 Parts, int32 Slots, int32 Boxes, int32 Debris, int32 Pending,
    int32 Dirty, int32 Visited, double Ms)
{
    return FString::Format(BTB_LABEL("StructureHUD.Stats"), {Parts, Slots,
        Parts ? FMath::Max(0, 100 - FMath::RoundToInt(100.0 * Slots / Parts)) : 0}) + TEXT("\n") +
        FString::Format(BTB_LABEL("StructureHUD.Bodies"), {Boxes, Debris, Pending}) + TEXT("\n") +
        FString::Format(BTB_LABEL("StructureHUD.GraphStats"), {Dirty, Visited, FString::Printf(TEXT("%.3f"), Ms)});
}

template<typename F>
void DrawMeshSlots(const UInstancedStaticMeshComponent* Batch, int32& Drawn, F Draw)
{
    if (!Batch || !Batch->GetStaticMesh()) return;
    for (int32 I = 0; I < Batch->GetInstanceCount() && Drawn < 512; ++I)
    {
        FTransform Pose;
        if (Batch->GetInstanceTransform(I, Pose, true) && !Pose.GetScale3D().IsNearlyZero())
        {
            Draw(Batch->GetStaticMesh()->GetBoundingBox().TransformBy(Pose), FColor::Magenta);
        }
    }
}
}
#endif

FString ABTBStructureActor::DrawStructureDebug(const FVector& Focus)
{
#if ENABLE_DRAW_DEBUG
    const int32 Mask = CVarStructureDebug.GetValueOnGameThread();
    UWorld* World = GetWorld();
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
    if (Mask & 16)
    {
        for (const auto& Batch : VisualBatches) DrawMeshSlots(Batch.Get(), Drawn, Draw);
    }
    int32 Live = 0;
    for (const auto& Weak : Debris)
    {
        if (auto* Actor = Weak.Get())
        {
            ++Live;
            if (Mask & 32) Draw(Actor->GetComponentsBoundingBox(), FColor::White);
        }
    }
    return SummaryText(GetModuleCount(), GetVisualInstanceCount(), Boxes, Live, PendingDebris.Num(),
        Connectivity.Rebuilt, LastVisited, LastSupportMs);
#else
    return {};
#endif
}

FString ABTBVehicle::DrawStructureDebug(const FVector& Focus) const
{
#if ENABLE_DRAW_DEBUG
    const int32 Mask = CVarStructureDebug.GetValueOnGameThread();
    const double Radius = CVarStructureRadius.GetValueOnGameThread();
    int32 Drawn = 0;
    const auto Near = [&](const FBox& Box)
    {
        return Drawn < 512 && (Radius <= 0 || Box.ComputeSquaredDistanceToPoint(Focus) <= Radius * Radius);
    };
    const auto Draw = [&](const FBox& Box, FColor Color)
    {
        if (Near(Box))
        {
            DrawDebugBox(GetWorld(), Box.GetCenter(), Box.GetExtent(), Color, false, -1, 1, 2);
            ++Drawn;
        }
    };
    if ((Mask & 2) && LastBurstRadius > 0)
        DrawDebugSphere(GetWorld(), LastBurstCenter, LastBurstRadius, 20, FColor::Yellow, false, -1, 1, 3);
    if (Mask & 4)
        for (const FBox& Box : LastSplitBoxes) Draw(Box, FColor::Red);
    if (Mask & 32)
        for (auto Weak : SpawnedFragments)
            if (auto* Piece = Weak.Get()) Draw(Piece->GetComponentsBoundingBox(), FColor::White);
    if (Mask & 1)
    {
        for (int32 I : Hull->GetActivePartIndices())
        {
            const auto& Box = Body.Parts[I].Box;
            Draw(FBox(-Box.SizeCm * 0.5, Box.SizeCm * 0.5).TransformBy(
                FTransform(Box.Rotation, Box.CenterCm) * GetActorTransform()), FColor::Green);
        }
    }
    // The flight fast path may skip building clusters. Display current live connector edges directly.
    if (Mask & 8)
    {
        for (const auto& Cell : Connectivity.GetCells())
        {
            const FVector Min = FVector(Cell.Key) * BTB::Assembly::FChunkConnectivity::Width;
            const FBox Bounds = FBox(Min, Min + FVector(800)).TransformBy(GetActorTransform());
            if (!Near(Bounds)) continue;
            Draw(Bounds, FColor::Blue);
            for (int32 I : Cell.Parts)
            {
                if (!IsPartAlive(I)) continue;
                const FVector From = GetPartWorldTransform(I).GetLocation();
                for (int32 J : Graph.GetNeighbors(I))
                {
                    if (J > I && IsPartAlive(J) && Drawn < 512)
                    {
                        DrawDebugLine(GetWorld(), From, GetPartWorldTransform(J).GetLocation(), FColor::Cyan, false, -1, 1, 1);
                        ++Drawn;
                    }
                }
            }
        }
    }
    int32 Slots = 0;
    TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(this);
    for (auto* Batch : Meshes)
    {
        if (Batch != VisualParts && Batch->GetAttachParent() != VisualParts) continue;
        Slots += Batch->GetInstanceCount();
        if (Mask & 16) DrawMeshSlots(Batch, Drawn, Draw);
    }
    return SummaryText(GetRetainedPartCount(), Slots, Hull->GetActivePartIndices().Num(), GetFragmentCount(),
        0, Connectivity.Rebuilt, Connectivity.Visited, LastFractureMs);
#else
    return {};
#endif
}

bool ABTBSiegeHUD::HandleStructureClick(FName Name)
{
#if ENABLE_DRAW_DEBUG
    if (Name == TEXT("StructureTab"))
    {
        bStructurePage = !bStructurePage;
        return true;
    }
    if (Name == TEXT("SiegeDiagnosticsClear"))
    {
        CVarStructureDebug.AsVariable()->Set(0, ECVF_SetByConsole);
        bStructureLocked = false;
        return false;
    }
    if (!bStructurePage) return false;
    for (int32 I = 0; I < 6; ++I)
    {
        if (Name == FName(TEXT("StructureLayer"), I + 1))
        {
            CVarStructureDebug.AsVariable()->Set(CVarStructureDebug.GetValueOnGameThread() ^ (1 << I), ECVF_SetByConsole);
            return true;
        }
    }
    if (Name == TEXT("StructureLock"))
    {
        bStructureLocked = StructureTarget.IsValid() && !bStructureLocked;
        return true;
    }
    if (Name == TEXT("StructureRadius"))
    {
        const float R = CVarStructureRadius.GetValueOnGameThread();
        CVarStructureRadius.AsVariable()->Set(R <= 0 ? 500.f : R < 2000 ? 2000.f : R < 5000 ? 5000.f : 0.f, ECVF_SetByConsole);
        return true;
    }
#endif
    return false;
}

void ABTBSiegeHUD::InspectStructure(const AActor* Fallback)
{
#if ENABLE_DRAW_DEBUG
    const bool bPanel = bDiagnosticsOpen && bStructurePage;
    if (!bPanel && !CVarStructureDebug.GetValueOnGameThread()) return;
    if (!StructureTarget.IsValid() || StructureTarget->IsHidden())
    {
        StructureTarget.Reset();
        bStructureLocked = false;
    }
    float X = 0, Y = 0;
    const bool bOverPanel = bDiagnosticsOpen && PlayerOwner->GetMousePosition(X, Y) &&
        X >= StructureOrigin.X && Y >= StructureOrigin.Y - 30 && Y < StructureOrigin.Y + 262;
    FHitResult Hit;
    if (!bStructureLocked && !bOverPanel && PlayerOwner->GetHitResultUnderCursor(ECC_Visibility, false, Hit))
    {
        AActor* Target = Hit.GetActor();
        if (Cast<ABTBSiegeHangar>(Target))
        {
            TActorIterator<ABTBStructureActor> Base(GetWorld());
            if (Base) Target = *Base;
        }
        if (Cast<ABTBStructureActor>(Target) || Cast<ABTBVehicle>(Target))
        {
            StructureTarget = Target;
            StructureFocus = Target->GetActorTransform().InverseTransformPosition(Hit.ImpactPoint);
        }
    }
    if (!StructureTarget.IsValid())
    {
        StructureTarget = const_cast<AActor*>(Fallback);
        if (!Fallback)
        {
            TActorIterator<ABTBStructureActor> Base(GetWorld());
            if (Base) StructureTarget = *Base;
        }
        StructureFocus = FVector::ZeroVector;
    }
    StructureStats.Reset();
    if (auto* Target = StructureTarget.Get())
    {
        const FVector Focus = Target->GetActorTransform().TransformPosition(StructureFocus);
        if (auto* Ship = Cast<ABTBVehicle>(Target)) StructureStats = Ship->DrawStructureDebug(Focus);
        if (auto* Base = Cast<ABTBStructureActor>(Target)) StructureStats = Base->DrawStructureDebug(Focus);
        if (!bPanel && GEngine)
            GEngine->AddOnScreenDebugMessage(0x42544201, 0.1f, FColor::White, StructureStats);
    }
#endif
}

void ABTBSiegeHUD::DrawStructurePage(const FVector2D& Origin)
{
#if ENABLE_DRAW_DEBUG
    const auto& Theme = UBTBUISettings::Get();
    DrawRect(Theme.PanelColor, Origin.X, Origin.Y, 284, 262);
    DrawCommandButton(TEXT("StructureTab"), BTB_LABEL("SiegeHUD.Diagnostics"), Origin + FVector2D(8, 3), 128, true);
    DrawText(BTB_LABEL("StructureHUD.Structure"), Theme.AccentColor, Origin.X + 152, Origin.Y + 9, GEngine->GetSmallFont());
    const TCHAR* Labels[] = {BTB_LABEL("StructureHUD.Collision"), BTB_LABEL("StructureHUD.Blast"),
        BTB_LABEL("StructureHUD.Detached"), BTB_LABEL("StructureHUD.Graph"), BTB_LABEL("StructureHUD.Mesh"), BTB_LABEL("StructureHUD.Debris")};
    const int32 Mask = CVarStructureDebug.GetValueOnGameThread();
    for (int32 I = 0; I < 6; ++I)
    {
        DrawCommandButton(FName(TEXT("StructureLayer"), I + 1),
            FString::Printf(TEXT("[%s] %s"), Mask & (1 << I) ? TEXT("x") : TEXT(" "), Labels[I]),
            Origin + FVector2D(8 + 136 * (I % 2), 33 + 29 * (I / 2)), 132, true);
    }
    const float Radius = CVarStructureRadius.GetValueOnGameThread();
    const FString Range = Radius > 0 ? FString::Printf(TEXT("%.1f m"), Radius / 100) : FString(BTB_LABEL("StructureHUD.All"));
    DrawCommandButton(TEXT("StructureRadius"), FString(BTB_LABEL("StructureHUD.Radius")) + TEXT(" ") + Range,
        Origin + FVector2D(8, 121), 132, true);
    DrawCommandButton(TEXT("StructureLock"), bStructureLocked ? BTB_LABEL("StructureHUD.Unlock") : BTB_LABEL("StructureHUD.Lock"),
        Origin + FVector2D(144, 121), 132, StructureTarget.IsValid());
    DrawCommandButton(TEXT("SiegeDiagnosticsClear"), BTB_LABEL("SiegeHUD.AllOff"), Origin + FVector2D(186, 151), 90, true);
    DrawText(StructureTarget.IsValid() ? StructureTarget->GetName().Right(23) : FString(BTB_LABEL("StructureHUD.Aim")),
        Theme.AccentColor, Origin.X + 9, Origin.Y + 157, GEngine->GetSmallFont(), 0.9f);
    DrawText(StructureStats, FLinearColor::White, Origin.X + 9, Origin.Y + 186, GEngine->GetSmallFont());
#endif
}
