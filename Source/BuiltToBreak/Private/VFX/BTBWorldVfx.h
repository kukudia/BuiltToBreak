// Loads the shared VFX profile once per playable world, presents effects at simulation poses and keeps
// short muzzle bursts on the live firing muzzle until they finish.
#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "BTBWorldVfx.generated.h"

class ABTBVehicle;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
struct FBTBShard
{
    FTransform Pose;
    FVector Velocity;
    FVector Axis;
    float Spin;
    float Remaining;
    float Floor;
};
class UBTBVfxProfile;
class UNiagaraComponent;
class UStaticMeshComponent;
struct FBTBVfxBurst;

USTRUCT()
struct FBTBMuzzleBurst
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UNiagaraComponent> Effect;

    // Only weak references: destroying the shooter leaves the burst at its last pose until it finishes.
    TWeakObjectPtr<ABTBVehicle> Shooter;
    int32 Mount = INDEX_NONE;
    FVector LocalStart = FVector::ZeroVector;
    FQuat LocalRotation = FQuat::Identity;
    FTransform WorldPose = FTransform::Identity;
    float Age = 0.0f;
};

UCLASS()
class UBTBWorldVfx : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
    virtual void PostInitialize() override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
    void WarmExplosions();
    void BreakBlock(const AActor& Source, const FTransform& Pose, const FVector& Velocity,
        FLinearColor Color, const FString& MaterialId, bool bBurst = true);
    int32 GetShardCount() const { return Shards.Num(); }
    UMaterialInterface* GetWearMaterial() const { return WearMaterial; }

    UNiagaraComponent* PlayExplosion(const FVector& Center, bool bCockpit) const;
    void PlayLaser(const FVector& Start, const FVector& End, FLinearColor Color,
        const FHitResult* Hit = nullptr, ABTBVehicle* Shooter = nullptr, int32 Mount = INDEX_NONE) const;
    UStaticMeshComponent* StartShell(const FVector& Position, const FVector& Direction, FLinearColor Color,
        ABTBVehicle* Shooter = nullptr, int32 Mount = INDEX_NONE) const;
    void MoveShell(UStaticMeshComponent& Tracer, const FVector& Position, const FVector& Direction) const;
    UStaticMeshComponent* StartRepair(AActor& Bot) const;
    void MoveRepair(UStaticMeshComponent& Beam, const FVector& Start, const FVector& End) const;

    const UBTBVfxProfile* GetProfile() const { return Profile; }
    int32 GetMuzzleBurstCount() const { return MuzzleBursts.Num(); }
    const UNiagaraComponent* GetMuzzleBurst(int32 Index) const;

private:
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInterface> WearMaterial;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> ShardBatch;

    TArray<FBTBShard> Shards;
    FRandomStream ShardRandom{71033};
    double NextBlockBurst = 0;
    void TickShards(float DeltaTime);
    void InitializeBlockEffects();
    void ReleaseBlockEffects();

    bool bWarmedExplosions = false;
    UNiagaraComponent* SpawnBurst(const FBTBVfxBurst& Effect, const FVector& Position, const FRotator& Rotation,
        const FLinearColor* Color, float MaxSeconds = 0.0f) const;
    UNiagaraComponent* SpawnTrackedMuzzle(const FBTBVfxBurst& Effect, const FVector& Start, const FRotator& Rotation,
        const FLinearColor* Color, ABTBVehicle* Shooter, int32 Mount) const;
    UStaticMeshComponent* CreateBeam(AActor& Owner, FLinearColor Color) const;
    static void PositionBeam(UStaticMeshComponent& Beam, const FVector& Start, const FVector& End, float Width);

    UPROPERTY(Transient)
    TObjectPtr<UBTBVfxProfile> Profile;

    // Mutable because presentation is const while the bounded world-owned burst list changes.
    UPROPERTY(Transient)
    mutable TArray<FBTBMuzzleBurst> MuzzleBursts;
};
