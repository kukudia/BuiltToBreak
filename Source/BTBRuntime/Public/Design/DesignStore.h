// Defines the design snapshot and its JSON persistence boundary.
#pragma once

#include "CoreMinimal.h"
#include "Power/PowerTypes.h"

class FJsonObject;

namespace BTB::Design
{
struct FDesignPart
{
    FString Id;
    FString TypeId;
    FString ResourcePath;
    // UE centimeters and forward/right/up axes. Scale stores the integer grid dimensions.
    FTransform LocalTransform = FTransform::Identity;
    bool bTurret = false;
    TSharedPtr<const FJsonObject> SourceFields;
};

struct FDesignDocument
{
    FString Id;
    TArray<FDesignPart> Parts;
    TSharedPtr<const FJsonObject> SourceFields;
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
};

struct FDesignPartDefinition
{
    FString Id;
    FString UnityPath;
    bool bTurret = false;
    TOptional<FDesignConnectionDefinition> Connection;
    TOptional<Power::FPowerPartDefinition> Power;
};

using FDesignCatalog = TArray<FDesignPartDefinition>;

class BTBRUNTIME_API FDesignStore
{
public:
    // Both calls publish their output only on success.
    static bool LoadCatalog(const FString& Path, FDesignCatalog& OutCatalog, FString& OutError);
    static bool Load(const FString& Path, const FDesignCatalog& Catalog, FDesignDocument& InOutDesign, FString& OutError);
    static bool Save(const FString& Path, const FDesignCatalog& Catalog, const FDesignDocument& Design, FString& OutError);

    // P0 fixtures may contain types outside the current P1 catalog. They still share the v1 structural codec.
    static bool DecodeFixture(const FString& Json, FDesignDocument& OutDesign, FString& OutError);
};
}
