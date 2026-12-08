// Ports Unity's hangar rules: even sizing, shell tiling, shell cost, upright/count validation, clear-space fit,
// dock pose and the deployment bay scan. No scene objects are touched; the world layer supplies poses and bounds.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Siege
{
// Unity HangarEntrance; only Front and Roof are supported by the source rules.
enum class EHangarEntrance : uint8
{
    Front = 0,
    Roof = 1,
};

// Resources/Hangars/Limits. MaximumCount is clamped to [1, 6] by the source asset.
struct FHangarLimits
{
    int32 MaximumCount = 6;
    int32 ShellCoinsPerSquareMetre = 1;
    // BlockMaterialCatalog metal coinsPerCell; the shell costs four tiles per 2x2 footprint cell.
    int32 MetalCoinsPerCell = 5;
};

// Unity Block.x/y/z in meters: width, height, depth. The UE design grid stores (X=depth, Y=width, Z=height), so
// conversions go through FromDesignGrid/ToDesignGrid rather than swapping fields at call sites.
struct BTBRUNTIME_API FHangarSize
{
    int32 WidthM = 4;
    int32 HeightM = 4;
    int32 DepthM = 4;

    static FHangarSize FromDesignGrid(const FIntVector& GridCells);
    FIntVector ToDesignGrid() const;
    // Even 2 m shell grid clamped to the authored 4..64 m building limit.
    FHangarSize Even() const;
    // Unity InnerSize: (max(1, w-2), max(1, h-2), max(1, d-2)) meters, still in width/height/depth order.
    FVector InnerSizeM() const;
};

struct FHangarPlacement
{
    FString Id;
    FHangarSize Size;
    // Hangar-local rotation in UE design axes. Upright means the local up axis stays world up within 0.999.
    FQuat Rotation = FQuat::Identity;
    EHangarEntrance Entrance = EHangarEntrance::Front;
};

// One deployment bay. A pad-mounted base has bHasHangar=false; the clear-size check is skipped there.
struct FDeploymentSlotState
{
    bool bOccupied = false;
    bool bHasHangar = false;
    bool bOperational = true;
    FHangarSize HangarSizeM;
};

// HangarShellBlueprint.EvenSize: (m+1)/2*2 clamped to [4, 64].
BTBRUNTIME_API int32 EvenHangarSize(int32 Meters);

// Number of 2x2x1 shell tiles. Roof entrances reuse the front tiling with height and depth swapped.
BTBRUNTIME_API int32 HangarTileCount(const FHangarSize& SizeM, EHangarEntrance Entrance);

// Shell tiles in hangar-local UE centimeters, including each tile's rotation. Generated with the same
// non-overlapping floor/roof, side and back layout as the source so no corner block is duplicated.
BTBRUNTIME_API TArray<FTransform> HangarShellTiles(const FHangarSize& SizeM, EHangarEntrance Entrance);

// Unity HangarRules.ShellCost: metal for every shell tile plus a per-square-metre assembly fee over the full
// outer surface. The authored size is charged as-is; only the material tiling is even-sized.
BTBRUNTIME_API int64 HangarShellCost(const FHangarPlacement& Hangar, const FHangarLimits& Limits = {});

// Unity HangarRules.Validate: upright, at least 3x2x3 m clear space, a supported entrance direction, and no more
// than the configured number of hangars. Entries are the hangars already identified in the base blueprint.
BTBRUNTIME_API bool ValidateHangars(TConstArrayView<FHangarPlacement> Hangars, const FHangarLimits& Limits,
    FString& OutReason);

// Unity HangarModule.Fits: the blueprint's axis-aligned size must fit inside the clear space on all three axes.
BTBRUNTIME_API bool HangarFitsBlueprint(const FHangarSize& SizeM, const FVector& BlueprintSizeCm);

// Unity HangarModule.GetDockPose: centers the hull bounds under the bay and puts its lowest point just above the
// floor. Placement offsets use blueprint bounds because the authored origin may be far from the hull.
BTBRUNTIME_API FTransform GetHangarDockTransform(const FTransform& HangarTransform, const FHangarSize& SizeM,
    const FBox& BlueprintBoundsCm);

// Mirrors SiegeFleet.DeployAt's bay scan. RequestedSlot >= 0 checks only that bay; INDEX_NONE takes the first free
// bay that fits. Returns INDEX_NONE with the source reason when nothing can be deployed, and never spends coins.
BTBRUNTIME_API int32 FindDeploymentSlot(TConstArrayView<FDeploymentSlotState> Slots, const FVector& BlueprintSizeCm,
    int32 RequestedSlot, FString& OutReason);
}
