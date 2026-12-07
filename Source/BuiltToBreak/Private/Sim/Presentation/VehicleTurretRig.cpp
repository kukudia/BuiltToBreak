// Builds and steers a per-part turret rig. Both artwork paths share the same geometric muzzle.
#include "Sim/VehicleTurretRig.h"

#include "Build/PartArt.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

namespace BTB::Presentation
{
namespace
{
template <typename T>
T* AddVisual(USceneComponent& Parent)
{
    AActor* Owner = Parent.GetOwner();
    T* Component = NewObject<T>(Owner);
    Owner->AddInstanceComponent(Component);
    Component->SetupAttachment(&Parent);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCanEverAffectNavigation(false);
    return Component;
}

const TCHAR* FindTurretMesh(const FString& ResourcePath)
{
    const FString Type = FPaths::GetBaseFilename(ResourcePath);
    if (Type == TEXT("Turret"))
    {
        return TEXT("SK_Prop_Turret_Large_01");
    }
    if (Type == TEXT("ProjectileTurretSingle"))
    {
        return TEXT("SK_Prop_Turret_Base_Single_01");
    }
    if (Type == TEXT("ProjectileTurretDouble"))
    {
        return TEXT("SK_Prop_Turret_Base_Double_01");
    }
    return nullptr;
}

FQuat YawRotation(float Degrees)
{
    return FRotator(0, Degrees, 0).Quaternion();
}

FQuat PitchRotation(float Degrees)
{
    return FRotator(Degrees, 0, 0).Quaternion();
}
}

void FVehicleTurretRig::Initialize(USceneComponent& Parent, const FTransform& PartPose, const FString& ResourcePath)
{
    Mount = PartPose;
    Mount.SetScale3D(FVector::OneVector);
    const bool bDouble = FPaths::GetBaseFilename(ResourcePath) == TEXT("ProjectileTurretDouble");
    Muzzles.Reset();
    YawBone = INDEX_NONE;
    PitchBones.Reset();
    const TCHAR* Name = FindTurretMesh(ResourcePath);
    if (Name)
    {
        const FString Package = FString(TEXT("/Game/BTB/Art/PolygonSciFiSpace/Meshes/Weapons/")) + Name;
        auto* Art = FPackageName::DoesPackageExist(Package)
            ? LoadObject<USkeletalMesh>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
        if (Art)
        {
            const FReferenceSkeleton& Skeleton = Art->GetRefSkeleton();
            const auto& Rest = Skeleton.GetRefBonePose();
            // The three source skeletons contain a fixed root, one carriage and one or two barrels.
            for (int32 Index = 1; Index < Rest.Num(); ++Index)
            {
                const int32 ParentIndex = Skeleton.GetParentIndex(Index);
                const FString Bone = Skeleton.GetBoneName(Index).ToString();
                if (ParentIndex == 0 && !Bone.Contains(TEXT("Barrel")))
                {
                    YawBone = Index;
                }
                else if (YawBone != INDEX_NONE && ParentIndex == YawBone && Bone.Contains(TEXT("Barrel")))
                {
                    PitchBones.Add(Index);
                }
            }
            if (PitchBones.Num() == (bDouble ? 2 : 1))
            {
                const FQuat KitFrame = PartArt::SpaceKitToGameFrame();
                const FBox Bounds = Art->GetBounds().GetBox();
                const FBox MountedBounds = Bounds.TransformBy(FTransform(KitFrame));
                const FVector Size = MountedBounds.GetSize().ComponentMax(FVector::OneVector);
                const FVector Footprint = PartPose.GetScale3D() * 100;
                const double Scale = (Footprint / Size).GetMin();
                const FVector Adjust = FVector(-MountedBounds.GetCenter().X, -MountedBounds.GetCenter().Y,
                    -MountedBounds.Min.Z) * Scale -
                    FVector(0, 0, Footprint.Z * 0.5);
                const FTransform MeshPose(KitFrame, Adjust, FVector(Scale));
                const FTransform Carriage = Rest[YawBone] * Rest[0];
                YawPivot = MeshPose.TransformPosition(Carriage.GetLocation());
                // The articulated barrels already face +X in the source. Hold their neutral aim
                // as the fixed base rotates into the shared kit frame.
                const auto AimPoint = [&](const FVector& Point)
                {
                    return YawPivot + (Point - Carriage.GetLocation()) * Scale;
                };
                FVector BarrelCenter = FVector::ZeroVector;
                Muzzles.Reset();
                for (const int32 Index : PitchBones)
                {
                    const FVector Center = (Rest[Index] * Carriage).GetLocation();
                    BarrelCenter += Center;
                    Muzzles.Add(AimPoint(FVector(Bounds.Max.X, Center.Y, Center.Z)));
                }
                BarrelCenter /= PitchBones.Num();
                PitchPivot = AimPoint(BarrelCenter);
                // Preserve Unity's Muzzle_1 then Muzzle_2 order across skeletal imports.
                Muzzles.Sort([](const FVector& A, const FVector& B) { return A.Y < B.Y; });
                if (bDouble && FMath::IsNearlyEqual(Muzzles[0].Y, Muzzles[1].Y, 0.1))
                {
                    // This mesh has two bones with a shared pivot. Use the prefab's barrel
                    // separation relative to its visible width to recover the two tips.
                    const double HalfSeparation = Bounds.GetSize().Y * Scale * 0.25;
                    Muzzles[0].Y -= HalfSeparation;
                    Muzzles[1].Y += HalfSeparation;
                }
                // Sight and aim use the centerline. A salvo uses each physical muzzle.
                Muzzle = AimPoint(FVector(Bounds.Max.X, BarrelCenter.Y, BarrelCenter.Z));
                auto* Poseable = AddVisual<UPoseableMeshComponent>(Parent);
                Poseable->SetSkinnedAssetAndUpdate(Art);
                Poseable->SetRelativeTransform(MeshPose * Mount);
                Poseable->RegisterComponent();
                Mesh = Poseable;
                UpdateVisual();
                return;
            }
        }
    }

    if (bDouble)
    {
        Muzzles.Add(Muzzle - FVector(0, 19, 0));
        Muzzles.Add(Muzzle + FVector(0, 19, 0));
    }
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube)
    {
        auto* Base = AddVisual<UStaticMeshComponent>(Parent);
        Base->SetStaticMesh(Cube);
        FallbackBase = Base;
        Base->RegisterComponent();
        for (int32 Index = 0; Index < (bDouble ? 2 : 1); ++Index)
        {
            auto* Barrel = AddVisual<UStaticMeshComponent>(Parent);
            Barrel->SetStaticMesh(Cube);
            FallbackBarrels.Add(Barrel);
            Barrel->RegisterComponent();
        }
        UpdateVisual();
    }
}

void FVehicleTurretRig::RemoveVisual()
{
    const auto Remove = [](USceneComponent* Component)
    {
        if (Component)
        {
            Component->GetOwner()->RemoveInstanceComponent(Component);
            Component->DestroyComponent();
        }
    };
    Remove(Mesh.Get());
    Remove(FallbackBase.Get());
    for (const auto& Barrel : FallbackBarrels)
    {
        Remove(Barrel.Get());
    }
    Mesh.Reset();
    FallbackBase.Reset();
    FallbackBarrels.Reset();
}

void FVehicleTurretRig::AimAt(const FTransform& VehiclePose, const FVector& Target, float DeltaSeconds,
    float YawSpeed, float PitchSpeed, float MinPitch, float MaxPitch)
{
    const FVector LocalTarget = (Mount * VehiclePose).InverseTransformPosition(Target);
    const FVector ToYaw = LocalTarget - YawPivot;
    const float OldYaw = Yaw;
    const float OldPitch = Pitch;
    if (ToYaw.SizeSquared2D() > 1.0)
    {
        Yaw = FMath::FixedTurn(Yaw, FMath::RadiansToDegrees(FMath::Atan2(ToYaw.Y, ToYaw.X)), YawSpeed * DeltaSeconds);
    }
    const FVector ToPitch = YawRotation(Yaw).UnrotateVector(ToYaw) - (PitchPivot - YawPivot);
    const float DesiredPitch = FMath::Clamp(static_cast<float>(FMath::RadiansToDegrees(
        FMath::Atan2(ToPitch.Z, ToPitch.Size2D()))), MinPitch, MaxPitch);
    Pitch = FMath::FInterpConstantTo(Pitch, DesiredPitch, DeltaSeconds, PitchSpeed);
    if (OldYaw != Yaw || OldPitch != Pitch)
    {
        UpdateVisual();
    }
}

FTransform FVehicleTurretRig::GetMuzzlePose(const FTransform& VehiclePose) const
{
    const FQuat Horizontal = YawRotation(Yaw);
    const FQuat Vertical = PitchRotation(Pitch);
    const FVector Position = YawPivot + Horizontal.RotateVector(PitchPivot - YawPivot +
        Vertical.RotateVector(Muzzle - PitchPivot));
    return FTransform(Horizontal * Vertical, Position) * Mount * VehiclePose;
}

void FVehicleTurretRig::GetMuzzlePoses(const FTransform& VehiclePose, FTurretMuzzlePoses& OutMuzzles) const
{
    OutMuzzles.Reset();
    if (Muzzles.IsEmpty())
    {
        OutMuzzles.Add(GetMuzzlePose(VehiclePose));
        return;
    }
    const FQuat Horizontal = YawRotation(Yaw);
    const FQuat Vertical = PitchRotation(Pitch);
    for (const FVector& LocalMuzzle : Muzzles)
    {
        const FVector Position = YawPivot + Horizontal.RotateVector(PitchPivot - YawPivot +
            Vertical.RotateVector(LocalMuzzle - PitchPivot));
        OutMuzzles.Emplace(Horizontal * Vertical, Position, FVector::OneVector);
        OutMuzzles.Last() = OutMuzzles.Last() * Mount * VehiclePose;
    }
}

void FVehicleTurretRig::UpdateVisual() const
{
    if (auto* Poseable = Mesh.Get())
    {
        const auto& Rest = Poseable->GetSkinnedAsset()->GetRefSkeleton().GetRefBonePose();
        auto& Bones = Poseable->BoneSpaceTransforms;
        const FQuat RootRotation = Rest[0].GetRotation();
        const FQuat YawParent = RootRotation.Inverse() * PartArt::SpaceKitToGameFrame().Inverse() *
            YawRotation(Yaw) * RootRotation;
        const FQuat CarriageRotation = RootRotation * Rest[YawBone].GetRotation();
        const FQuat PitchParent = CarriageRotation.Inverse() * PitchRotation(Pitch) * CarriageRotation;
        Bones[YawBone].SetRotation(YawParent * Rest[YawBone].GetRotation());
        for (const int32 Index : PitchBones)
        {
            Bones[Index].SetRotation(PitchParent * Rest[Index].GetRotation());
        }
        Poseable->MarkRefreshTransformDirty();
    }
    else if (FallbackBase.IsValid())
    {
        FallbackBase->SetRelativeTransform(FTransform(YawRotation(Yaw), YawPivot, FVector(0.62, 0.54, 0.34)) * Mount);
        FTurretMuzzlePoses Tips;
        GetMuzzlePoses(FTransform::Identity, Tips);
        for (int32 Index = 0; Index < FallbackBarrels.Num(); ++Index)
        {
            if (auto* Barrel = FallbackBarrels[Index].Get())
            {
                const FTransform& Tip = Tips[Index];
                Barrel->SetRelativeTransform(FTransform(Tip.GetRotation(),
                    Tip.TransformPositionNoScale(FVector(-24, 0, 0)), FVector(0.48, 0.14, 0.14)));
            }
        }
    }
}
}
