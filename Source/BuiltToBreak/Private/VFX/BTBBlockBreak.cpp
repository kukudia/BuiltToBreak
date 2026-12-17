// World-owned cosmetic shrapnel: one ground sample per burst, one ISM for all live pieces.
#include "VFX/BTBWorldVfx.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"
#include "VFX/BTBVfxProfile.h"

void UBTBWorldVfx::InitializeBlockEffects()
{
    if (!FApp::CanEverRender() || GetWorld()->GetNetMode() == NM_DedicatedServer)
    {
        return;
    }
    WearMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/BTB/Art/VFX/Destruction/Debris/M_BlockWear.M_BlockWear"));
    auto* Mesh = LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/BTB/Art/VFX/Destruction/Mesh/SM_Chunks01.SM_Chunks01"));
    auto* Finish = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/BTB/Vehicles/Materials/M_HullFinish.M_HullFinish"));
    if (Mesh && Finish)
    {
        ShardBatch = NewObject<UInstancedStaticMeshComponent>(GetWorld()->GetWorldSettings());
        ShardBatch->SetStaticMesh(Mesh);
        ShardBatch->SetMaterial(0, Finish);
        ShardBatch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ShardBatch->SetCanEverAffectNavigation(false);
        ShardBatch->SetNumCustomDataFloats(3);
        ShardBatch->SetRemoveSwap();
        ShardBatch->RegisterComponent();
    }
}

void UBTBWorldVfx::ReleaseBlockEffects()
{
    Shards.Reset();
    if (IsValid(ShardBatch))
    {
        ShardBatch->DestroyComponent();
    }
    ShardBatch = nullptr;
}

void UBTBWorldVfx::BreakBlock(const AActor& Source, const FTransform& Pose, const FVector& Velocity,
    FLinearColor Color, const FString& MaterialId, bool bBurst)
{
    if (!Profile || !IsValid(ShardBatch) || !GetWorld()->HasBegunPlay())
    {
        return;
    }
    const FVector Center = Pose.GetLocation();
    const double Size = FMath::Clamp(Pose.GetScale3D().GetAbs().GetMax(), 0.25, 3.0);
    const double Now = GetWorld()->GetTimeSeconds();
    if (bBurst && Now >= NextBlockBurst && Profile->BlockBurstScale > 0)
    {
        // Coalesce chain reactions. Explosive parts already have their own authored fireball.
        NextBlockBurst = Now + 0.075;
        FBTBVfxBurst Burst = Profile->LocalExplosion;
        Burst.Scale = Profile->BlockBurstScale * FMath::Sqrt(Size);
        SpawnBurst(Burst, Center, FRotator::ZeroRotator, nullptr, 1.5f);
    }
    const int32 Count = FMath::Min(Profile->ShardsPerBlock, Profile->ShardBudget - Shards.Num());
    if (Count <= 0)
    {
        return;
    }
    if (MaterialId == TEXT("glass"))
    {
        Color = FLinearColor(0.26f, 0.72f, 0.86f);
    }
    else if (MaterialId == TEXT("wood"))
    {
        Color = FLinearColor(0.46f, 0.19f, 0.065f);
    }
    else if (MaterialId == TEXT("stone"))
    {
        Color = FLinearColor(0.42f, 0.39f, 0.34f);
    }
    FHitResult Ground;
    const bool bGround = GetWorld()->LineTraceSingleByObjectType(Ground, Center, Center - FVector(0, 0, 6000),
        FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(BlockFloor), false, &Source));
    const double Width = 2 * ShardBatch->GetStaticMesh()->GetBounds().BoxExtent.GetMax();
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const FVector Direction = ShardRandom.VRand();
        const float Span = Size * ShardRandom.FRandRange(19, 47);
        auto& Piece = Shards.AddDefaulted_GetRef();
        Piece.Pose = FTransform(Pose.GetRotation(), Center + Direction * (Size * 20),
            FVector(1, ShardRandom.FRandRange(0.45f, 1), ShardRandom.FRandRange(0.22f, 0.8f)) *
            (Span / FMath::Max(1.0, Width)));
        Piece.Velocity = Velocity + Direction * ShardRandom.FRandRange(290, 740) + FVector(0, 0, 265);
        Piece.Axis = ShardRandom.VRand();
        Piece.Spin = ShardRandom.FRandRange(5, 17);
        Piece.Remaining = Profile->ShardLifetime * ShardRandom.FRandRange(0.65f, 1);
        Piece.Floor = bGround ? Ground.ImpactPoint.Z + Span * 0.18 : -BIG_NUMBER;
        const int32 Slot = ShardBatch->AddInstance(Piece.Pose);
        const FLinearColor Tint = Color * ShardRandom.FRandRange(0.32f, 1.14f);
        const float RGB[] = {Tint.R, Tint.G, Tint.B};
        ShardBatch->SetCustomData(Slot, MakeArrayView(RGB), true);
    }
}

void UBTBWorldVfx::TickShards(float DeltaTime)
{
    for (int32 Slot = Shards.Num() - 1; Slot >= 0; --Slot)
    {
        auto& Piece = Shards[Slot];
        Piece.Remaining -= DeltaTime;
        if (Piece.Remaining <= 0)
        {
            ShardBatch->RemoveInstance(Slot);
            Shards.RemoveAtSwap(Slot, 1, EAllowShrinking::No);
            continue;
        }
        Piece.Velocity.Z += GetWorld()->GetGravityZ() * DeltaTime;
        FVector P = Piece.Pose.GetLocation() + Piece.Velocity * DeltaTime;
        if (P.Z < Piece.Floor && Piece.Velocity.Z < 0)
        {
            P.Z = Piece.Floor;
            Piece.Velocity *= FVector(0.65, 0.65, -0.34);
            Piece.Spin *= 0.57f;
        }
        Piece.Pose.SetLocation(P);
        Piece.Pose.SetRotation((FQuat(Piece.Axis, Piece.Spin * DeltaTime) * Piece.Pose.GetRotation()).GetNormalized());
        FTransform Visible = Piece.Pose;
        Visible.MultiplyScale3D(FVector(FMath::SmoothStep(0.f, 0.5f, Piece.Remaining)));
        ShardBatch->UpdateInstanceTransform(Slot, Visible, false, Slot == 0);
    }
}
