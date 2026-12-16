// Deterministic Vehicle generation. Callers own the catalog, naming and persistence.
#pragma once

#include "Design/DesignStore.h"

namespace BTB::DesignGeneration
{
inline constexpr int32 GeneratorVersion = 2;
inline constexpr int32 ReportVersion = 2;
inline constexpr int32 MaxVehicleTurrets = 4;

enum class EVehicleClass : uint8 { Light, Medium, Heavy };

BTBDESIGNGENERATOR_API const TCHAR* VehicleClassName(EVehicleClass Class);
BTBDESIGNGENERATOR_API bool ParseVehicleClass(const FString& Value, EVehicleClass& Out);
BTBDESIGNGENERATOR_API bool ParseGenerationInteger(const FString& Value, int32& Out);

struct FVehicleRequest
{
    int32 Seed = 42;
    int32 TurretCount = 2;
    EVehicleClass Class = EVehicleClass::Medium;
};

struct FGenerationReport
{
    FString CatalogFingerprint;
    FString Code;
    FString Detail;
    int32 Attempts = 0;
    int32 PartCount = 0;
    int32 TurretCount = 0;
    int32 StructuralCells = 0;
    int32 ConnectedComponents = 0;
    FVector BoundsCm = FVector::ZeroVector;
    double MassKg = 0;
    double Durability = 0;
    double GeneratorCapacity = 0;
    double RequestedPower = 0;
    double DeliveredPower = 0;
    double WorstSupplyFraction = 0;
    double HoverCapacityN = 0;
    double ForwardCapacityN = 0;
    double HoverCenterOffsetCm = 0;
    double ForwardCenterOffsetCm = 0;
};

struct FVehicleResult
{
    TOptional<Design::FDesignDocument> Design;
    FGenerationReport Report;
};

// Does not load assets or write files.
BTBDESIGNGENERATOR_API FVehicleResult GenerateVehicle(
    const FVehicleRequest& Request, const Design::FDesignCatalog& Catalog);
}
