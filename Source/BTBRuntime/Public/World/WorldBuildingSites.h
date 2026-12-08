// Plans stable building sites and samples their terrain before voxel meshing.
#pragma once

#include "World/WorldBuildingLibrary.h"
#include "World/WorldStreaming.h"

namespace BTB::World
{
struct FWorldBuildingSite
{
    int32 TemplateIndex = INDEX_NONE;
    FTransform BuildingToWorld;
    FBox FootprintCm = FBox(ForceInit);
    int32 PlateauCell = 0;
};

class BTBRUNTIME_API FWorldBuildingSites
{
public:
    FWorldBuildingSites(const FWorldGenerationSettings& Settings, TConstArrayView<FWorldBuildingTemplate> Templates);
    TOptional<FWorldBuildingSite> Select(FIntPoint Column) const;
    int32 SampleHeight(int32 CellX, int32 CellY) const;

private:
    FWorldGenerationSettings Settings;
    FTerrainNoise Noise;
    TArray<FBox> Footprints;
    int32 Spacing = 1;
};
}
