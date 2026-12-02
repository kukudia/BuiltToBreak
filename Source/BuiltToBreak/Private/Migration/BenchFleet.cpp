
#include "Migration/BenchFleet.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Migration/BenchDesign.h"

namespace BTB::Migration
{
namespace
{
TArray<TArray<FTransform>> GroupRecords(const TArray<FDesignPart>& Parts, FJsonObject& Report)
{
	const double Start = FPlatformTime::Seconds();
	TArray<TArray<FTransform>> Groups;
	TMap<FString, int32> GroupIds;
	for (const FDesignPart& Part : Parts)
	{
		int32* Group = GroupIds.Find(Part.TypeId);
		const int32 GroupIndex = Group ? *Group : Groups.AddDefaulted();
		if (!Group)
		{
			GroupIds.Add(Part.TypeId, GroupIndex);
		}
		Groups[GroupIndex].Add(Part.LocalTransform);
	}
	Report.SetNumberField(TEXT("singleDesignRecordAssemblyMs"), (FPlatformTime::Seconds() - Start) * 1000);
	return Groups;
}
}

int32 AssembleBenchRecords(const TArray<FDesignPart>& Parts, FJsonObject& Report)
{
	const auto Groups = GroupRecords(Parts, Report);
	int32 Records = 0;
	for (const auto& Group : Groups)
	{
		Records += Group.Num();
	}
	Report.SetNumberField(TEXT("recordGroups"), Groups.Num());
	Report.SetNumberField(TEXT("assembledRecords"), Records);
	return Records;
}

FTransform FBenchFleet::FShip::Pose(double Seconds) const
{
	const double Angle = Seconds * 0.6 + Phase;
	return FTransform(FRotator(0, 18 * FMath::Sin(Angle), 0),
		Origin + FVector(150 * FMath::Sin(Angle), 120 * FMath::Cos(Angle), 40 * FMath::Sin(2 * Angle)));
}

bool FBenchFleet::Create(UWorld& World, const TArray<FDesignPart>& Parts, int32 ShipCount, int32 Seed,
	EFleetPath InPath, FJsonObject& Report)
{
	Path = InPath;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return false;
	}
	const bool bHism = Path == EFleetPath::StaticHism || Path == EFleetPath::RootHism;
	const bool bBatch = Path == EFleetPath::BatchIsm;
	const bool bStatic = Path == EFleetPath::StaticHism;
	const EComponentMobility::Type Mobility = bStatic ? EComponentMobility::Static : EComponentMobility::Movable;
	const auto Groups = GroupRecords(Parts, Report);
	ShipPoses.SetNum(ShipCount);

	FRandomStream Random(Seed);
	for (int32 Index = 0; Index < ShipCount; ++Index)
	{
		FShip& Ship = Ships.AddDefaulted_GetRef();
		Ship.Origin = FVector((Index / 8 - 2) * 3200, (Index % 8 - 3.5) * 3100, 2000);
		Ship.Phase = Random.FRandRange(0.f, 2.f * UE_PI);
	}

	const double RegistrationStart = FPlatformTime::Seconds();
	for (int32 Index = 0; Index < (bBatch ? 1 : Ships.Num()); ++Index)
	{
		AActor* Actor = World.SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(Actor);
		Actor->SetRootComponent(Root);
		Root->SetMobility(Mobility);
		if (!bBatch)
		{
			Ships[Index].Root = Root;
			Root->SetWorldTransform(Ships[Index].Pose(0));
		}
		Root->RegisterComponent();

		for (const TArray<FTransform>& Group : Groups)
		{
			FComponent& Component = Components.AddDefaulted_GetRef();
			Component.Mesh = bHism ? NewObject<UHierarchicalInstancedStaticMeshComponent>(Actor)
				: NewObject<UInstancedStaticMeshComponent>(Actor);
			Component.Mesh->SetupAttachment(Root);
			Component.Mesh->SetMobility(Mobility);
			Component.Mesh->SetStaticMesh(Cube);
			Component.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component.Mesh->SetCanEverAffectNavigation(false);
			Component.Mesh->SetCastShadow(false);

			if (bBatch)
			{
				Component.LocalTransforms = Group;
				Component.WorldTransforms.Reserve(Group.Num() * Ships.Num());
				for (const FShip& Ship : Ships)
				{
					for (const FTransform& Local : Group)
					{
						Component.WorldTransforms.Add(Local * Ship.Pose(0));
					}
				}
			}
			Component.Mesh->AddInstances(bBatch ? Component.WorldTransforms : Group, false, false, false);
			Component.Mesh->RegisterComponent();
		}
	}
	int32 RegisteredInstances = 0;
	for (const FComponent& Component : Components)
	{
		RegisteredInstances += Component.Mesh->GetInstanceCount();
	}
	Report.SetNumberField(TEXT("components"), Components.Num());
	Report.SetNumberField(TEXT("instances"), RegisteredInstances);
	Report.SetNumberField(TEXT("registrationGameThreadMs"), (FPlatformTime::Seconds() - RegistrationStart) * 1000);
	return RegisteredInstances == ShipCount * Parts.Num();
}

bool FBenchFleet::Update(double Seconds)
{
	if (Path == EFleetPath::StaticHism)
	{
		return true;
	}
	if (Path != EFleetPath::BatchIsm)
	{
		for (const FShip& Ship : Ships)
		{
			Ship.Root->SetWorldTransform(Ship.Pose(Seconds));
		}
		return true;
	}

	// Calculate motion once per ship for every path. Only the submission layout differs.
	for (int32 Ship = 0; Ship < Ships.Num(); ++Ship)
	{
		ShipPoses[Ship] = Ships[Ship].Pose(Seconds);
	}
	for (FComponent& Component : Components)
	{
		int32 Index = 0;
		for (const FTransform& Pose : ShipPoses)
		{
			for (const FTransform& Local : Component.LocalTransforms)
			{
				Component.WorldTransforms[Index++] = Local * Pose;
			}
		}
		if (!Component.Mesh->BatchUpdateInstancesTransforms(0, Component.WorldTransforms, false, true))
		{
			return false;
		}
	}
	return true;
}

int32 FBenchFleet::CountAsyncTrees() const
{
	int32 Count = 0;
	for (const FComponent& Component : Components)
	{
		const auto* Hism = Cast<UHierarchicalInstancedStaticMeshComponent>(Component.Mesh);
		Count += Hism && Hism->IsAsyncBuilding() ? 1 : 0;
	}
	return Count;
}
}
