
#pragma once

#include "CoreMinimal.h"

class FJsonObject;
class UBenchCompoundBody;

namespace BTB::Migration
{
struct FDesignPart;

class FBenchChaos
{
public:
	bool Create(UWorld& World, const TArray<FDesignPart>& Parts, int32 Ships, bool bDense);
	bool Finish(FJsonObject& Report);

private:
	TArray<UBenchCompoundBody*> Bodies;
	const TArray<FDesignPart>* Fixture = nullptr;
	bool bExpectContact = false;
};
}
