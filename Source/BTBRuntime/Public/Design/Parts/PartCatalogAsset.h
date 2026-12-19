// Defines the two editable sources that make up the production part catalog.
#pragma once

#include "CoreMinimal.h"
#include "Design/Parts/PartCatalogTypes.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "PartCatalogAsset.generated.h"

class USkeletalMesh;
class UStaticMesh;
class UTexture2D;

UENUM()
enum class EBTBPartRole : uint8
{
    Block,
    Turret,
    Cockpit,
    Hangar,
    BaseCore,
};

UCLASS()
class BTBRUNTIME_API UBTBPartAsset : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category="Identity", meta=(ToolTip="Stable identifier stored in player designs. Never change after release."))
    FString PartId;

    UPROPERTY(EditAnywhere, Category="Identity", meta=(ToolTip="Unity prefab path used to resolve imported designs. Preserve the original spelling."))
    FString LegacyPrefabPath;

    UPROPERTY(EditAnywhere, Category="Identity")
    EBTBPartRole Role = EBTBPartRole::Block;

    UPROPERTY(EditAnywhere, Category="Presentation")
    TSoftObjectPtr<UStaticMesh> Mesh;

    UPROPERTY(EditAnywhere, Category="Presentation", meta=(ToolTip="Optional articulated mesh for a turret or universal thruster."))
    TSoftObjectPtr<USkeletalMesh> ArticulatedMesh;

    UPROPERTY(EditAnywhere, Category="Presentation")
    TSoftObjectPtr<UTexture2D> Icon;

    UPROPERTY(EditAnywhere, Category="Connections", meta=(InlineEditConditionToggle))
    bool bHasConnections = true;

    UPROPERTY(EditAnywhere, Category="Connections", meta=(EditCondition="bHasConnections"))
    FDesignConnectionDefinition Connection;

    UPROPERTY(EditAnywhere, Category="Power", meta=(InlineEditConditionToggle))
    bool bHasPower = false;

    UPROPERTY(EditAnywhere, Category="Power", meta=(EditCondition="bHasPower"))
    FPowerPartDefinition Power;

    UPROPERTY(EditAnywhere, Category="Propulsion", meta=(InlineEditConditionToggle))
    bool bHasThrust = false;

    UPROPERTY(EditAnywhere, Category="Propulsion", meta=(EditCondition="bHasThrust"))
    FDesignThrustDefinition Thrust;

    UPROPERTY(EditAnywhere, Category="Hover Controller", meta=(InlineEditConditionToggle))
    bool bHasHoverController = false;

    UPROPERTY(EditAnywhere, Category="Hover Controller", meta=(EditCondition="bHasHoverController"))
    FDesignHoverDefinition HoverController;

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(InlineEditConditionToggle))
    bool bHasWing = false;

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(EditCondition="bHasWing"))
    FDesignWingDefinition Wing;

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(InlineEditConditionToggle))
    bool bHasWingController = false;

    UPROPERTY(EditAnywhere, Category="Flight Surface", meta=(EditCondition="bHasWingController"))
    FDesignWingControllerDefinition WingController;

    UPROPERTY(EditAnywhere, Category="Explosion")
    FDesignExplosionDefinition Explosion;
};

USTRUCT()
struct BTBRUNTIME_API FBTBPartStatsRow : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Part")
    TObjectPtr<UBTBPartAsset> Part = nullptr;

    UPROPERTY(EditAnywhere, Category="Part", meta=(ClampMin="0", ToolTip="Workshop catalog order; gaps are allowed."))
    int32 SortOrder = 0;

    UPROPERTY(EditAnywhere, Category="Stats", meta=(ClampMin="0.00001", ClampMax="1000000000", Units="kg"))
    float MassKg = 1.0f;

    UPROPERTY(EditAnywhere, Category="Stats", meta=(ClampMin="0.00001", ClampMax="1000000000"))
    float MaxDurability = 100.0f;

    UPROPERTY(EditAnywhere, Category="Stats", meta=(ClampMin="1", ClampMax="64"))
    FIntVector GridSizeCells = FIntVector(1, 1, 1);

    UPROPERTY(EditAnywhere, Category="Stats", meta=(ClampMin="0.001", ClampMax="100000", Units="cm"))
    FVector CollisionSizeCm = FVector(100.0);

    UPROPERTY(EditAnywhere, Category="Stats", meta=(ClampMin="0", Units="cm/s"))
    float CollisionSpeedThresholdCmPerSec = 200.0f;

    UPROPERTY(EditAnywhere, Category="Stats", meta=(ClampMin="0"))
    float CollisionDamagePerJoule = 0.1f;
};
