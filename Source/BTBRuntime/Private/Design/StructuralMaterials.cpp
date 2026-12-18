// Resolves source material rates against the saved module volume, keeping untagged parts compatible.
#include "Design/StructuralMaterials.h"

#include "Design/DesignStore.h"

namespace BTB::Design
{
TConstArrayView<FStructuralMaterial> StructuralMaterials()
{
    static constexpr FStructuralMaterial Materials[] = {
        {TEXT("metal"), TEXT("Metal"), 2.0f, 150.0f, 8},
        {TEXT("wood"), TEXT("Wood"), 0.6f, 65.0f, 3},
        {TEXT("stone"), TEXT("Stone"), 2.6f, 190.0f, 5},
        {TEXT("glass"), TEXT("Glass"), 1.2f, 30.0f, 6}
    };
    return MakeArrayView(Materials);
}

const FStructuralMaterial* FindStructuralMaterial(const FString& Id)
{
    for (const auto& Material : StructuralMaterials())
    {
        if (Id.Equals(Material.Id, ESearchCase::CaseSensitive))
        {
            return &Material;
        }
    }
    return nullptr;
}

bool IsBasicBrickPath(const FString& UnityPath)
{
    return UnityPath.Equals(TEXT("Assets/Resources/Blocks/1x1x1.prefab"), ESearchCase::CaseSensitive) ||
        UnityPath.Equals(TEXT("Assets/Resources/Blocks/2x1x1.prefab"), ESearchCase::CaseSensitive) ||
        UnityPath.Equals(TEXT("Assets/Resources/Blocks/2x2x1.prefab"), ESearchCase::CaseSensitive) ||
        UnityPath.Equals(TEXT("Assets/Resources/Blocks/2x2x2.prefab"), ESearchCase::CaseSensitive);
}

bool SupportsStructuralMaterial(const FDesignPartDefinition& Part)
{
    return IsBasicBrickPath(Part.UnityPath);
}

FStructuralProperties ResolveStructuralProperties(const FDesignPartDefinition& Part, const FString& MaterialId,
    const FVector& Dimensions, int32 LegacyCoinsPerCell)
{
    const double Volume = Dimensions.X * Dimensions.Y * Dimensions.Z;
    if (const auto* Material = FindStructuralMaterial(MaterialId); Material && SupportsStructuralMaterial(Part))
    {
        return {static_cast<float>(Volume * Material->MassPerCell),
            static_cast<float>(Volume * Material->DurabilityPerCell), FMath::RoundToInt64(Volume * Material->CoinsPerCell)};
    }
    return {Part.MassKg, Part.MaxDurability, FMath::RoundToInt64(Volume * LegacyCoinsPerCell)};
}
}
