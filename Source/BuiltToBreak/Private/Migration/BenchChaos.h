// Declares the P0 benchmark entry and its run state.
// Declares the P0 Chaos contact and batch split probe used by BTBBench.
#pragma once

#include "CoreMinimal.h"
#include "Design/DesignStore.h"

class FJsonObject;
class UBenchCompoundBody;

namespace BTB::Migration
{
using Design::FDesignPart;

class FBenchChaos
{
public:
	bool Create(UWorld& World, const TArray<FDesignPart>& Parts, int32 Ships, bool bDense);
	bool Finish(FJsonObject& Report, int32 SplitShips);

private:
	TArray<UBenchCompoundBody*> Bodies;
	const TArray<FDesignPart>* Fixture = nullptr;
	bool bExpectContact = false;
};
}
