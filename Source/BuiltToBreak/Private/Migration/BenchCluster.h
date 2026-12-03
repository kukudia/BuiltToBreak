// M10/M11 probe: builds a greedy cluster mesh for a design and records the native-path comparison.
#pragma once

#include "CoreMinimal.h"

class FJsonObject;

namespace BTB::Migration
{
// Loads the design and catalog, builds 8^3 clusters and writes the comparison fields to Report.
bool RunClusterProbe(const FString& DesignPath, const FString& CatalogPath, FJsonObject& Report);
}
