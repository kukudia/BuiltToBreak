// Deterministic Vehicle generation. Callers own the catalog, naming and persistence.
#pragma once

#include "Design/DesignStore.h"

namespace BTB::DesignGeneration
{
inline constexpr int32 GeneratorVersion = 1;
inline constexpr int32 ReportVersion = 1;

struct FVehicleRequest
{
    int32 Seed = 42;
    int32 TurretCount = 2;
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
    double MassKg = 0;
    double Durability = 0;
    double GeneratorCapacity = 0;
    double RequestedPower = 0;
    double DeliveredPower = 0;
    double WorstSupplyFraction = 0;
    double HoverCapacityN = 0;
    double ForwardCapacityN = 0;
};

struct FVehicleResult
{
    TOptional<Design::FDesignDocument> Design;
    FGenerationReport Report;
};

// M1 intentionally exposes only the Medium Vehicle preset. Does not load assets or write files.
BTBDESIGNGENERATOR_API FVehicleResult GenerateMediumVehicle(
    const FVehicleRequest& Request, const Design::FDesignCatalog& Catalog);
}
