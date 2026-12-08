// Tracks one vehicle part's yaw, elevation and independently articulated presentation.
#pragma once

#include "CoreMinimal.h"

class UPoseableMeshComponent;
class USceneComponent;
class USkeletalMesh;

namespace BTB::Presentation
{
using FTurretMuzzlePoses = TArray<FTransform, TInlineAllocator<2>>;

struct FVehicleTurretRig
{
    void Initialize(USceneComponent& Parent, const FTransform& PartPose, const FString& ResourcePath, USkeletalMesh* Art);
    void RemoveVisual();
    void AimAt(const FTransform& VehiclePose, const FVector& Target, float DeltaSeconds,
        float YawSpeed, float PitchSpeed, float MinPitch, float MaxPitch);
    FTransform GetMuzzlePose(const FTransform& VehiclePose) const;
    void GetMuzzlePoses(const FTransform& VehiclePose, FTurretMuzzlePoses& OutMuzzles) const;

private:
    void UpdateVisual() const;

    FTransform Mount = FTransform::Identity;
    FVector YawPivot = FVector(0, 0, 20);
    FVector PitchPivot = FVector(0, 0, 30);
    FVector Muzzle = FVector(48, 0, 30);
    TArray<FVector, TInlineAllocator<2>> Muzzles;
    float Yaw = 0;
    float Pitch = 0;
    TWeakObjectPtr<UPoseableMeshComponent> Mesh;
    TWeakObjectPtr<USceneComponent> FallbackBase;
    TArray<TWeakObjectPtr<USceneComponent>, TInlineAllocator<2>> FallbackBarrels;
    int32 YawBone = INDEX_NONE;
    TArray<int32, TInlineAllocator<2>> PitchBones;
};
}
