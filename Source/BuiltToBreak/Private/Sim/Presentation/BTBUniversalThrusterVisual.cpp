// Keeps the universal thruster base fixed and steers its nozzle bone and exhaust sockets together.
#include "Sim/BTBVehicle.h"

#include "Build/PartArt.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Math/RotationMatrix.h"
#include "Misc/Paths.h"
#include "Sim/BTBHullBody.h"

namespace
{
const FName NozzleBone(TEXT("SK_Prop_Turret_MissileLarge_Base_Double_01"));
// In the imported rest mesh the two outlet rings face -Y, with their centers on opposite sides of X.
const FQuat RestMeshToThrustFrame = FRotator(0, -90, 0).Quaternion();
}

bool ABTBVehicle::StepUniversalNozzle(FPropulsionMount& Mount, const FVector& LocalTarget,
    const FVector& LocalWorldUp, float ElapsedSimSeconds) const
{
    if (LocalTarget.IsNearlyZero())
    {
        return false;
    }
    const FQuat Target = FRotationMatrix::MakeFromXZ(LocalTarget, LocalWorldUp).ToQuat();
    const double MaxTurn = FMath::DegreesToRadians(
        static_cast<double>(FMath::Max(0.0f, UniversalThrusterTurnRateDegPerSec)) * ElapsedSimSeconds);
    const double Angle = Mount.LocalVisualRotation.AngularDistance(Target);
    Mount.LocalVisualRotation = Angle <= MaxTurn ? Target :
        FQuat::Slerp(Mount.LocalVisualRotation, Target, MaxTurn / Angle);
    Mount.LocalForceAxis = Mount.LocalVisualRotation.GetForwardVector();
    // The Unity nozzle only produces thrust within its alignment tolerance.
    return FVector::DotProduct(Mount.LocalForceAxis, LocalTarget) >= 0.995;
}

void ABTBVehicle::UpdateThrusterPresentation(float DeltaSeconds)
{
    if (!FApp::CanEverRender())
    {
        return;
    }

    bool bHasUniversal = false;
    for (FPropulsionMount& Mount : PropulsionMounts)
    {
        if (Mount.Kind != BTB::Flight::EThrusterKind::Universal)
        {
            continue;
        }
        bHasUniversal = true;
        UpdateUniversalThrusterVisual(Mount.PartIndex, Mount.LocalVisualRotation);
    }
    UpdateThrusterJets(DeltaSeconds, bHasUniversal);
}

bool ABTBVehicle::EnsureUniversalThrusterVisual(int32 PartIndex)
{
    const auto& Part = Design.Parts[PartIndex];
    const FString Name = FPaths::GetBaseFilename(Part.ResourcePath);
    if (Name != TEXT("UniversalThruster") && Name != TEXT("UniversalThrusterBig"))
    {
        return false;
    }
    if (UniversalThrusterVisuals.FindRef(PartIndex).IsValid())
    {
        return true;
    }
    auto* Mesh = BTB::PartArt::LoadUniversalThrusterRig();
    if (!Mesh)
    {
        return false;
    }
    const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
    const int32 NozzleIndex = Skeleton.FindBoneIndex(NozzleBone);
    if (NozzleIndex == INDEX_NONE || Skeleton.GetParentIndex(NozzleIndex) != 0)
    {
        return false;
    }

    const double Size = Part.LocalTransform.GetScale3D().X;
    const FTransform MeshPose(FQuat::Identity, FVector(0, 0, -30.0 * Size), FVector(0.45 * Size));
    auto* Visual = NewObject<UPoseableMeshComponent>(this);
    AddInstanceComponent(Visual);
    Visual->SetupAttachment(VisualParts);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual->SetCanEverAffectNavigation(false);
    Visual->SetSkinnedAssetAndUpdate(Mesh);
    Visual->SetRelativeTransform(MeshPose *
        FTransform(Part.LocalTransform.GetRotation(), Part.LocalTransform.GetLocation()));
    Visual->RegisterComponent();
    UniversalThrusterVisuals.Add(PartIndex, Visual);
    return true;
}

void ABTBVehicle::UpdateUniversalThrusterVisual(int32 PartIndex, const FQuat& LocalNozzleRotation) const
{
    if (auto* Visual = UniversalThrusterVisuals.FindRef(PartIndex).Get())
    {
        const auto& Skeleton = Visual->GetSkinnedAsset()->GetRefSkeleton();
        const int32 Index = Skeleton.FindBoneIndex(NozzleBone);
        const auto& Rest = Skeleton.GetRefBonePose();
        const FQuat RootRotation = Rest[0].GetRotation();
        // Convert the full hull-local pose through the fixed mount and imported root into bone space.
        const FQuat Delta = Visual->GetRelativeRotation().Quaternion().Inverse() * LocalNozzleRotation *
            RestMeshToThrustFrame;
        const FQuat Rotation = RootRotation.Inverse() * Delta * RootRotation * Rest[Index].GetRotation();
        if (!Visual->BoneSpaceTransforms[Index].GetRotation().Equals(Rotation))
        {
            Visual->BoneSpaceTransforms[Index].SetRotation(Rotation);
            Visual->MarkRefreshTransformDirty();
        }
    }
}

bool ABTBVehicle::GetUniversalThrusterSockets(int32 PartIndex, TArray<FVector, TInlineAllocator<4>>& OutSockets) const
{
    const auto* Visual = UniversalThrusterVisuals.FindRef(PartIndex).Get();
    if (!Visual)
    {
        return false;
    }
    const auto& Skeleton = Visual->GetSkinnedAsset()->GetRefSkeleton();
    const auto& Rest = Skeleton.GetRefBonePose();
    const int32 Index = Skeleton.FindBoneIndex(NozzleBone);
    const FTransform NozzleRest = Rest[Index] * Rest[0];
    // The bone-space pose is current even if Unreal has deferred publishing the component-space pose.
    const FTransform NozzlePose = Visual->BoneSpaceTransforms[Index] * Visual->BoneSpaceTransforms[0];
    // Ring centers measured on the imported LOD0 exhaust face, in component space (cm).
    for (const double Side : {-58.8, 58.8})
    {
        const FVector BonePoint = NozzleRest.InverseTransformPosition(FVector(Side, -89.5, 105.3));
        OutSockets.Add(Visual->GetRelativeTransform().TransformPosition(NozzlePose.TransformPosition(BonePoint)));
    }
    return true;
}
