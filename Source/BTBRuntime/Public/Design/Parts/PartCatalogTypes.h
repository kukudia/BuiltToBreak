// Shared reflected part parameters retain the same units in Details and simulation.
#pragma once

#include "CoreMinimal.h"
#include "PartCatalogTypes.generated.h"

UENUM()
enum class EBTBPartPowerRole : uint8
{
    None,
    Generator,
    Relay,
    Load,
};

UENUM()
enum class EBTBPartThrustKind : uint8
{
    Hover,
    Main,
    Universal,
};

USTRUCT()
struct BTBRUNTIME_API FDesignConnector
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Part", meta=(Units="cm"))
    FVector PositionCm = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ToolTip="Unit vector pointing out of the part."))
    FVector Normal = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category="Part")
    bool bCanConnect = true;
};

USTRUCT()
struct BTBRUNTIME_API FDesignConnectionDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Part", meta=(Units="cm", ToolTip="Local center of the collision box and connection probe."))
    FVector ProbeCenterCm = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category="Part")
    TArray<FDesignConnector> Connectors;

    UPROPERTY(EditAnywhere, Category="Part")
    bool bAutoOrient = false;
};

USTRUCT()
struct BTBRUNTIME_API FDesignExplosionDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Part")
    bool bEnabled = false;

    UPROPERTY(EditAnywhere, Category="Part", meta=(EditCondition="bEnabled", ClampMin="0"))
    float ImpulseNs = 0.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(EditCondition="bEnabled", ClampMin="0"))
    float TerrainEnergy = 0.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(EditCondition="bEnabled", ClampMin="0", Units="cm"))
    float RadiusCm = 0.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(EditCondition="bEnabled", ClampMin="0", ClampMax="1"))
    float DisconnectProbability = 0.0f;
};

USTRUCT()
struct BTBRUNTIME_API FPowerPartDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Part")
    EBTBPartPowerRole Role = EBTBPartPowerRole::None;

    UPROPERTY(EditAnywhere, Category="Part", meta=(Units="cm"))
    FVector OffsetCm = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0", EditCondition="Role == EBTBPartPowerRole::Generator", EditConditionHides))
    float OutputPower = 0.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0", EditCondition="Role == EBTBPartPowerRole::Relay", EditConditionHides, Units="cm"))
    float PowerRangeCm = 0.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0", EditCondition="Role == EBTBPartPowerRole::Relay", EditConditionHides, Units="cm"))
    float ConnectionRangeCm = 0.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0", EditCondition="Role == EBTBPartPowerRole::Load", EditConditionHides))
    float MinWorkingPower = 0.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0", EditCondition="Role == EBTBPartPowerRole::Load", EditConditionHides))
    float StandardWorkingPower = 0.0f;
};

USTRUCT()
struct BTBRUNTIME_API FDesignThrustDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Part")
    EBTBPartThrustKind Kind = EBTBPartThrustKind::Hover;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0", Units="N"))
    float MaxThrustN = 0.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0"))
    float MaxThrustChangeRateNPerSec = 0.0f;

    // Zero restores the absolute rate for custom motors.
    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0", Units="s"))
    float FullThrustSeconds = 0.25f;
};

USTRUCT()
struct BTBRUNTIME_API FDesignHoverDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0", Units="cm"))
    float TargetHeightCm = 1000.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0", Units="cm"))
    float ToleranceCm = 10.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0"))
    float HeightI = 0.1f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0"))
    float HeightD = 2.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0"))
    float GravityCompensation = 1.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0"))
    float TiltP = 8.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0"))
    float TiltD = 2.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0", ClampMax="90", Units="deg"))
    float MaxTiltDeg = 15.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0"))
    float RotationSmoothing = 5.0f;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0"))
    float HeadingResponse = 5.0f;
};

USTRUCT()
struct BTBRUNTIME_API FDesignWingDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(ClampMin="0.001", ToolTip="Planform area in square meters"))
    float AreaM2 = 2.0f;

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(ClampMin="0.01", ClampMax="10"))
    float LiftSlopePerRadian = 4.0f;

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(ClampMin="-10", ClampMax="20", Units="deg"))
    float IncidenceDegrees = 4.0f;

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(ClampMin="0", ClampMax="2"))
    float MaximumLiftCoefficient = 1.2f;

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(ClampMin="0", ClampMax="1"))
    float DragCoefficient = 0.08f;

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(ClampMin="1", ClampMax="60", Units="deg"))
    float StallAngleDegrees = 24.0f;

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(ClampMin="0", ClampMax="45", Units="deg"))
    float MaximumDeflectionDegrees = 14.0f;
};

USTRUCT()
struct BTBRUNTIME_API FDesignWingControllerDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(ClampMin="1", ClampMax="180", Units="deg/s"))
    float SurfaceResponseDegreesPerSecond = 90.0f;
};
