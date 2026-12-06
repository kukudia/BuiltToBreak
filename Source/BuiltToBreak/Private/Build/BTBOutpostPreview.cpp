// Draws saved garrison snapshots and the selected draft pose without spawning vehicles.
#include "Build/BTBBuildStage.h"
#include "Build/PartArt.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LineBatchComponent.h"

namespace
{
FBox PreviewBounds(const FTransform& Pose)
{
    const FVector Half = Pose.GetScale3D() * 50.0;
    return FBox(-Half, Half).TransformBy(FTransform(Pose.GetRotation(), Pose.GetLocation()));
}
}

void ABTBBuildStage::ClearOutpostPreview()
{
    if (OutpostPreviewParts)
    {
        OutpostPreviewParts->ClearInstances();
        BTB::PartArt::ClearBatches(OutpostPreviewBatches);
        BTB::PartArt::ClearStructuralInstances(*OutpostPreviewParts);
        OutpostPreviewLines->Flush();
    }
}

FString ABTBBuildStage::ShowOutpostPreview(const BTB::Design::FOutpostDefinition& Outpost, int32 Selected,
    const FVector& Deployment, double Yaw)
{
    if (!Workshop || !Parts || !Outpost.Defenders.IsValidIndex(Selected))
    {
        ClearOutpostPreview();
        return FString();
    }
    if (!OutpostPreviewParts)
    {
        OutpostPreviewParts = NewObject<UInstancedStaticMeshComponent>(this, TEXT("OutpostPreviewParts"));
        OutpostPreviewParts->SetupAttachment(SceneRoot);
        OutpostPreviewParts->SetMobility(EComponentMobility::Movable);
        OutpostPreviewParts->SetStaticMesh(Parts->GetStaticMesh());
        OutpostPreviewParts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        OutpostPreviewParts->SetCanEverAffectNavigation(false);
        OutpostPreviewParts->SetCastShadow(false);
        OutpostPreviewParts->RegisterComponent();

        OutpostPreviewLines = NewObject<ULineBatchComponent>(this, TEXT("OutpostPreviewLines"));
        OutpostPreviewLines->RegisterComponent();
    }
    ClearOutpostPreview();

    TArray<FBox> BuildingBounds;
    for (const auto& Block : Workshop->GetSession().GetBlocks())
    {
        BuildingBounds.Add(PreviewBounds(FTransform(Block.Rotation, Block.CenterCm, FVector(Block.Dimensions))));
    }
    TMap<FString, UStaticMesh*> MeshesByType;
    TArray<FBox> Bounds;
    TArray<FTransform> Poses;
    bool bOverlapsBuilding = false;
    for (int32 Index = 0; Index < Outpost.Defenders.Num(); ++Index)
    {
        const auto& Guard = Outpost.Defenders[Index];
        const bool bSelected = Index == Selected;
        const FTransform Pose(FRotator(0, bSelected ? Yaw : Guard.YawDegrees, 0),
            bSelected ? Deployment : Guard.DeploymentCm);
        Poses.Add(Pose);
        FBox GuardBounds(ForceInit);
        for (const auto& Part : Guard.Parts)
        {
            const FTransform PartPose = Part.LocalTransform * Pose;
            const FBox BoundsOfPart = PreviewBounds(PartPose);
            GuardBounds += BoundsOfPart;
            if (bSelected && !bOverlapsBuilding)
            {
                bOverlapsBuilding = BuildingBounds.ContainsByPredicate([&BoundsOfPart](const FBox& BuildingPart)
                {
                    return BTB::Build::FBuildGeometry::Overlaps(BuildingPart, BoundsOfPart);
                });
            }
            UStaticMesh** Cached = MeshesByType.Find(Part.TypeId);
            if (!Cached)
            {
                const auto* Definition = Workshop->FindPart(Part.TypeId);
                Cached = &MeshesByType.Add(Part.TypeId,
                    Definition ? BTB::PartArt::LoadMesh(Definition->UnityPath) : nullptr);
            }
            if (Part.MaterialId.IsEmpty())
            {
                BTB::PartArt::AddInstance(*OutpostPreviewParts, OutpostPreviewBatches, *Cached, PartPose);
            }
            else
            {
                BTB::PartArt::AddStructuralInstance(*OutpostPreviewParts, Part.MaterialId, PartPose);
            }
        }
        Bounds.Add(GuardBounds);
    }
    const bool bOverlapsGuard = Bounds.ContainsByPredicate([&Bounds, Selected](const FBox& GuardBounds)
    {
        return &GuardBounds != &Bounds[Selected] &&
            BTB::Build::FBuildGeometry::Overlaps(Bounds[Selected], GuardBounds);
    });

    // Only this component owns these persistent world lines, so clearing the panel leaves other debug draw intact.
    constexpr float UntilPanelCloses = -1.0f;
    for (int32 Index = 0; Index < Bounds.Num(); ++Index)
    {
        const FLinearColor Color = Index != Selected ? FLinearColor(0.55f, 0.65f, 0.75f) :
            (bOverlapsBuilding || bOverlapsGuard ? FLinearColor(1, 0.35f, 0.2f) : FLinearColor(0, 1, 1));
        const auto& Pose = Poses[Index];
        const FVector Start = Pose.GetLocation();
        const FVector Tip = Pose.TransformPosition(FVector(500, 0, 0));
        OutpostPreviewLines->DrawBox(Bounds[Index].GetCenter(), Bounds[Index].GetExtent(), Color,
            UntilPanelCloses, SDPG_Foreground, 2.0f);
        OutpostPreviewLines->DrawLine(Start, Tip, Color, SDPG_Foreground, 3, UntilPanelCloses);
        for (const double Side : {-100.0, 100.0})
        {
            OutpostPreviewLines->DrawLine(Tip, Pose.TransformPosition(FVector(350, Side, 0)), Color,
                SDPG_Foreground, 3, UntilPanelCloses);
        }
    }
    const FVector Size = Bounds[Selected].GetSize() / 100.0;
    const TCHAR* State = bOverlapsBuilding ? TEXT("  /  overlaps building") :
        bOverlapsGuard ? TEXT("  /  overlaps another defender") : TEXT("");
    return FString::Printf(TEXT("DEPLOYMENT  %.1f × %.1f × %.1f m%s"), Size.X, Size.Y, Size.Z, State);
}
