// Declares the P0 benchmark entry and its run state.
#pragma once

#include "CoreMinimal.h"
#include "Design/DesignStore.h"

class FJsonObject;
class UInstancedStaticMeshComponent;
class USceneComponent;

namespace BTB::Migration
{
using Design::FDesignPart;

/** Measures grouping instance records without mesh loading or registration. */
int32 AssembleBenchRecords(const TArray<FDesignPart>& Parts, FJsonObject& Report);

enum class EFleetPath : uint8
{
	StaticHism,
	RootIsm,
	RootHism,
	BatchIsm
};

/** Runs equal geometry and ship motion through four native instance layouts. */
class FBenchFleet
{
public:
	bool Create(UWorld& World, const TArray<FDesignPart>& Parts, int32 Ships, int32 Seed, EFleetPath Path,
		FJsonObject& Report);
	bool Update(double Seconds);
	int32 CountAsyncTrees() const;

private:
	struct FShip
	{
		USceneComponent* Root = nullptr;
		FVector Origin;
		double Phase = 0;

		FTransform Pose(double Seconds) const;
	};

	struct FComponent
	{
		UInstancedStaticMeshComponent* Mesh = nullptr;
		TArray<FTransform> LocalTransforms;
		TArray<FTransform> WorldTransforms;
	};

	EFleetPath Path = EFleetPath::StaticHism;
	TArray<FShip> Ships;
	TArray<FTransform> ShipPoses;
	TArray<FComponent> Components;
};
}
