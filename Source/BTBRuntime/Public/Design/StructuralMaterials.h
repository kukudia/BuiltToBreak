// Shared structural material rules for placement, serialization, assembly and valuation.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Design
{
struct FDesignPartDefinition;

struct FStructuralMaterial
{
    const TCHAR* Id;
    const TCHAR* Label;
    float MassPerCell;
    float DurabilityPerCell;
    int32 CoinsPerCell;
};

struct FStructuralProperties
{
    float MassKg;
    float Durability;
    int64 Coins;
};

BTBRUNTIME_API TConstArrayView<FStructuralMaterial> StructuralMaterials();
BTBRUNTIME_API const FStructuralMaterial* FindStructuralMaterial(const FString& Id);
BTBRUNTIME_API bool IsBasicBrickPath(const FString& UnityPath);
BTBRUNTIME_API bool SupportsStructuralMaterial(const FDesignPartDefinition& Part);
BTBRUNTIME_API FStructuralProperties ResolveStructuralProperties(const FDesignPartDefinition& Part,
    const FString& MaterialId, const FVector& Dimensions, int32 LegacyCoinsPerCell = 0);
}
