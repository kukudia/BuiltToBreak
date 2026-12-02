
#pragma once

#include "CoreMinimal.h"

namespace BTB::Migration
{
struct FDesignPart
{
	FString Id;
	FString TypeId;
	FTransform LocalTransform;
};

/** Reads the P0 v1 exchange fixture into scaled unit-cube transforms. */
bool LoadBenchDesign(const FString& Path, TArray<FDesignPart>& OutParts, FString& OutHash, FString& OutError);
}
