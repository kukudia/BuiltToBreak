// Editable presentation settings for world effects. Distances and widths are in UE centimeters.
#pragma once

#include "Engine/DataAsset.h"
#include "BTBVfxProfile.generated.h"

class UNiagaraSystem;
class UStaticMesh;
class UMaterialInterface;

USTRUCT()
struct FBTBVfxBurst
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="VFX")
    TObjectPtr<UNiagaraSystem> System;

    UPROPERTY(EditAnywhere, Category="VFX", meta=(ClampMin="0.01"))
    float Scale = 1.0f;
};

UCLASS()
class BUILTTOBREAK_API UBTBVfxProfile : public UDataAsset
{
    GENERATED_BODY()

public:
    static constexpr const TCHAR* ObjectPath = TEXT("/Game/BTB/Art/VFX/DA_GameVFX.DA_GameVFX");

    UPROPERTY(EditAnywhere, Category="Weapons")
    FBTBVfxBurst CannonMuzzle;

    UPROPERTY(EditAnywhere, Category="Weapons")
    FBTBVfxBurst LaserMuzzle;

    UPROPERTY(EditAnywhere, Category="Destruction")
    FBTBVfxBurst CockpitExplosion;

    UPROPERTY(EditAnywhere, Category="Destruction")
    FBTBVfxBurst LocalExplosion;

    UPROPERTY(EditAnywhere, Category="Destruction", meta=(ClampMin="0.1", Units="s"))
    float CockpitExplosionMaxSeconds = 5.0f;

    UPROPERTY(EditAnywhere, Category="Destruction", meta=(ClampMin="0.1", Units="s"))
    float LocalExplosionMaxSeconds = 3.0f;

    // A 100 x 100 cm cross card extending along +X from its origin, with a Tint material parameter.
    UPROPERTY(EditAnywhere, Category="Beams")
    TObjectPtr<UStaticMesh> BeamMesh;

    UPROPERTY(EditAnywhere, Category="Weapons", meta=(ClampMin="1", Units="cm"))
    float TracerLength = 300.0f;

    UPROPERTY(EditAnywhere, Category="Weapons", meta=(ClampMin="1", Units="cm"))
    float TracerWidth = 45.0f;

    UPROPERTY(EditAnywhere, Category="Weapons", meta=(ClampMin="1", Units="cm"))
    float LaserWidth = 65.0f;

    UPROPERTY(EditAnywhere, Category="Weapons", meta=(ClampMin="0.01", Units="s"))
    float LaserLifetime = 0.24f;

    // Dedicated assets isolate endpoint shaping from repair beams and cannon tracers.
    UPROPERTY(EditAnywhere, Category="Weapons|Laser")
    TObjectPtr<UStaticMesh> LaserBeamMesh;

    UPROPERTY(EditAnywhere, Category="Weapons|Laser")
    TObjectPtr<UStaticMesh> LaserContactMesh;

    UPROPERTY(EditAnywhere, Category="Weapons|Laser", meta=(ClampMin="1", Units="cm"))
    float LaserContactDiameter = 52.0f;

    UPROPERTY(EditAnywhere, Category="Weapons|Laser")
    bool bShowHitEffects = false;

    UPROPERTY(EditAnywhere, Category="Weapons|Laser", meta=(ClampMin="1", ClampMax="256"))
    int32 LaserPoolBudget = 64;

    // World-space, camera-facing puffs. The subsystem owns particles after the source body disappears.
    UPROPERTY(EditAnywhere, Category="Debris")
    TObjectPtr<UStaticMesh> DebrisSmokeMesh;

    // Serialized legacy input only; emission has no duration cap and follows absolute world Z velocity.
    UPROPERTY()
    float DebrisSmokeDuration = 6.0f;

    // Speed thresholds use absolute world Z velocity; horizontal motion does not emit smoke.
    UPROPERTY(EditAnywhere, Category="Debris", meta=(ClampMin="0", Units="cm/s"))
    float DebrisSmokeMinimumSpeed = 70.0f;

    UPROPERTY(EditAnywhere, Category="Debris", meta=(ClampMin="1", Units="cm/s"))
    float DebrisSmokeFullSpeed = 800.0f;

    UPROPERTY(EditAnywhere, Category="Debris", meta=(ClampMin="0", ClampMax="60"))
    float DebrisSmokeRate = 26.0f;

    UPROPERTY(EditAnywhere, Category="Debris", meta=(ClampMin="0.1", Units="s"))
    float DebrisSmokeParticleLifetime = 1.8f;

    UPROPERTY(EditAnywhere, Category="Debris", meta=(ClampMin="1", Units="cm"))
    float DebrisSmokeDiameter = 110.0f;

    UPROPERTY(EditAnywhere, Category="Debris", meta=(ClampMin="1", ClampMax="4096"))
    int32 DebrisSmokeParticleBudget = 2048;

    UPROPERTY(EditAnywhere, Category="Debris|Cleanup")
    TObjectPtr<UMaterialInterface> DebrisDissolveMaterial;

    UPROPERTY(EditAnywhere, Category="Debris|Cleanup", meta=(ClampMin="0.1", ClampMax="3", Units="s"))
    float DebrisDissolveSeconds = 0.8f;

    UPROPERTY(EditAnywhere, Category="Debris|Cleanup")
    FLinearColor DebrisDissolveColor = FLinearColor(0.12f, 0.65f, 1.0f);

    UPROPERTY(EditAnywhere, Category="Repair", meta=(ClampMin="1", Units="cm"))
    float RepairBeamWidth = 12.0f;

    UPROPERTY(EditAnywhere, Category="Repair")
    FLinearColor RepairColor = FLinearColor(0.12f, 1.0f, 0.5f);
};
