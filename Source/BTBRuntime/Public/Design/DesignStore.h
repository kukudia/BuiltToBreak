// Defines the design snapshot and its JSON persistence boundary.
#pragma once

#include "CoreMinimal.h"
#include "Flight/ThrustModel.h"
#include "Power/PowerTypes.h"
#include "Salvage/Cargo.h"
#include "Siege/HangarRules.h"

class FJsonObject;

namespace BTB::Design
{
struct FDesignPart
{
    FString Id;
    FString TypeId;
    FString MaterialId;
    FString ResourcePath;
    // UE centimeters and forward/right/up axes. Scale stores the integer grid dimensions.
    FTransform LocalTransform = FTransform::Identity;
    bool bTurret = false;
    // Unity stores cargo per block id. Unset preserves the raw cargo field of a legacy or opaque save; set means
    // this document owns typed contents and the encoder rewrites the array.
    TOptional<TArray<Salvage::FCargoItem>> Cargo;
    TSharedPtr<const FJsonObject> SourceFields;
    TOptional<Siege::EHangarEntrance> HangarEntrance;
};

// Dimensions and offsets follow Unity's width (X) / length (Z) convention, in meters.
struct FDesignFoundation
{
    double WidthM = 0.0;
    double LengthM = 0.0;
    double OffsetXM = 0.0;
    double OffsetZM = 0.0;

    // Grid-aligned XY footprint on the local ground plane. Legacy offsets default to (-2 m, -2 m).
    FBox GetLocalBoundsCm() const
    {
        const FVector Corner((OffsetZM - 2.0) * 100.0, (OffsetXM - 2.0) * 100.0, 0.0);
        return FBox(Corner, Corner + FVector(LengthM * 100.0, WidthM * 100.0, 0.0));
    }

    static FDesignFoundation FromModuleBounds(const FBox& Bounds, int32 PaddingCells = 1)
    {
        const int32 Margin = FMath::Clamp(PaddingCells, 0, 8);
        // Match the source tolerance for rotation noise at cell boundaries (1 mm).
        const double MinX = FMath::FloorToDouble((Bounds.Min.X + 0.1) / 100.0) - Margin;
        const double MinY = FMath::FloorToDouble((Bounds.Min.Y + 0.1) / 100.0) - Margin;
        const double MaxX = FMath::CeilToDouble((Bounds.Max.X - 0.1) / 100.0) + Margin;
        const double MaxY = FMath::CeilToDouble((Bounds.Max.Y - 0.1) / 100.0) + Margin;
        return {FMath::Max(1.0, MaxY - MinY), FMath::Max(1.0, MaxX - MinX), MinY + 2.0, MinX + 2.0};
    }
};

struct FOutpostDefender
{
    FString Id;
    FString Name;
    FVector DeploymentCm = FVector(0, 0, 100);
    double YawDegrees = 0;
    // Embedded by value so later edits to a Workshop enemy design cannot change a saved outpost.
    TArray<FDesignPart> Parts;
    TSharedPtr<const FJsonObject> SourceFields;
    TSharedPtr<const FJsonObject> BlueprintSourceFields;
};

struct FOutpostDefinition
{
    double ActivationDistanceCm = 12000.0;
    TArray<FOutpostDefender> Defenders;
};

struct FDesignDocument
{
    FString Id;
    TArray<FDesignPart> Parts;
    TSharedPtr<const FJsonObject> SourceFields;
    FString CorePartId;
    TOptional<FDesignFoundation> Foundation;
    bool bOutpost = false;
    TOptional<FOutpostDefinition> Outpost;
};

struct FDesignConnector
{
    FVector PositionCm = FVector::ZeroVector;
    FVector Normal = FVector::ZeroVector;
};

struct FDesignConnectionDefinition
{
    FVector ProbeCenterCm = FVector::ZeroVector;
    TArray<FDesignConnector> Connectors;
    bool bAutoOrient = false;
};

// Durability's collision tuning. Energy is joules with meters per second; thresholds are authored in centimeters.
struct FDesignCollisionDefinition
{
    // Authored BoxCollider size. The connection probe center is the same collider's center.
    FVector SizeCm = FVector(100.0);
    float SpeedThresholdCmPerSec = 200.0f;
    float DamagePerJoule = 0.1f;
};

// Unity's Thruster subclasses. Newtons are converted to UE force units by the binding that consumes them.
struct FDesignThrustDefinition
{
    Flight::EThrusterKind Kind = Flight::EThrusterKind::Hover;
    float MaxThrustN = 0.0f;
    float MaxThrustChangeRateNPerSec = 0.0f;
};

// HoverFlightController settings. HeightP is not serialized by Unity and is applied per kilogram by the binding.
struct FDesignHoverDefinition
{
    float TargetHeightCm = 1000.0f;
    float ToleranceCm = 10.0f;
    float HeightI = 0.1f;
    float HeightD = 2.0f;
    float GravityCompensation = 1.0f;
    float TiltP = 8.0f;
    float TiltD = 2.0f;
    float MaxTiltDeg = 15.0f;
    float RotationSmoothing = 5.0f;
    float HeadingResponse = 5.0f;
};

// Authored Block explosion; an older catalog without the record leaves it disabled.
struct FDesignExplosionDefinition
{
    bool bEnabled = false;
    float ImpulseNs = 0.0f;
    float TerrainEnergy = 0.0f;
    float RadiusCm = 0.0f;
    float DisconnectProbability = 0.0f;
};

struct FDesignPartDefinition
{
    FString Id;
    FString UnityPath;
    bool bTurret = false;
    // Only the cockpit part is retained when a fracture splits the hull; it also bounds fragment lifetime.
    bool bCockpit = false;
    // Authored Block.mass in kg and Durability.maxDurability.
    float MassKg = 1.0f;
    float MaxDurability = 100.0f;
    // Grid footprint in UE axes, used by the build session to snap and validate placements.
    FIntVector GridSizeCells = FIntVector(1, 1, 1);
    FDesignCollisionDefinition Collision;
    FDesignExplosionDefinition Explosion;
    TOptional<FDesignConnectionDefinition> Connection;
    TOptional<Power::FPowerPartDefinition> Power;
    TOptional<FDesignThrustDefinition> Thrust;
    TOptional<FDesignHoverDefinition> Hover;
    bool bHangar = false;
};

using FDesignCatalog = TArray<FDesignPartDefinition>;

class BTBRUNTIME_API FDesignStore
{
public:
    // Both calls publish their output only on success.
    static bool LoadCatalog(const FString& Path, FDesignCatalog& OutCatalog, FString& OutError);
    // Only the workshop accepts empty drafts. Runtime assembly still requires a nonempty construct.
    static bool Load(const FString& Path, const FDesignCatalog& Catalog, FDesignDocument& InOutDesign, FString& OutError,
        bool bAllowEmpty = false);
    static bool Save(const FString& Path, const FDesignCatalog& Catalog, const FDesignDocument& Design, FString& OutError,
        bool bAllowEmpty = false);

    // P0 fixtures may contain types outside the current P1 catalog. They still share the v1 structural codec.
    static bool DecodeFixture(const FString& Json, FDesignDocument& OutDesign, FString& OutError);
};
}
