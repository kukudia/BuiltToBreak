// Adapts the shared v1 codec to the P0 fixture loader and source hash.
#pragma once

#include "Design/DesignStore.h"

namespace BTB::Migration
{
using Design::FDesignPart;

bool LoadBenchDesign(const FString& Path, TArray<FDesignPart>& OutParts, FString& OutHash, FString& OutError);
}
