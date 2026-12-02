
// Registers compound hulls and measures contact and split publication in the P0 Chaos probe.
#include "BenchChaos.h"

#include "BenchCompoundBody.h"
#include "BenchDesign.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

void UBenchCompoundBody::Initialize(TArray<FKBoxElem>&& Boxes)
{
	ShapeBodySetup = NewObject<UBodySetup>(this);
	ShapeBodySetup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
	ShapeBodySetup->AggGeom.BoxElems = MoveTemp(Boxes);
	ShapeBodySetup->bNeverNeedsCookedCollisionData = true;
	SetCollisionProfileName(TEXT("PhysicsActor"));
	SetEnableGravity(false);
	SetLinearDamping(0);
	SetAngularDamping(0);
	SetNotifyRigidBodyCollision(true);
	OnComponentHit.AddDynamic(this, &UBenchCompoundBody::OnProbeHit);
}

UBodySetup* UBenchCompoundBody::GetBodySetup()
{
	return ShapeBodySetup;
}

FBoxSphereBounds UBenchCompoundBody::CalcBounds(const FTransform& LocalToWorld) const
{
	return ShapeBodySetup ? FBoxSphereBounds(ShapeBodySetup->AggGeom.CalcAABB(LocalToWorld))
		: Super::CalcBounds(LocalToWorld);
}

void UBenchCompoundBody::OnProbeHit(UPrimitiveComponent*, AActor*, UPrimitiveComponent*, FVector NormalImpulse,
	const FHitResult&)
{
	ContactEvents += !NormalImpulse.IsNearlyZero() ? 1 : 0;
}

namespace BTB::Migration
{
namespace
{
UBenchCompoundBody* SpawnBody(UWorld& World, const TArray<const FDesignPart*>& Parts, const FTransform& Pose)
{
	TArray<FKBoxElem> Shapes;
	Shapes.Reserve(Parts.Num());
	for (const FDesignPart* Part : Parts)
	{
		const FVector Size = Part->LocalTransform.GetScale3D() * 98;
		FKBoxElem& Box = Shapes.Emplace_GetRef(Size.X, Size.Y, Size.Z);
		Box.Center = Part->LocalTransform.GetLocation();
		Box.Rotation = Part->LocalTransform.Rotator();
	}

	AActor* Actor = World.SpawnActor<AActor>();
	if (!Actor)
	{
		return nullptr;
	}
	auto* Body = NewObject<UBenchCompoundBody>(Actor);
	Actor->SetRootComponent(Body);
	Body->Initialize(MoveTemp(Shapes));
	Body->SetWorldTransform(Pose);
	Body->SetSimulatePhysics(true);
	Body->RegisterComponent();
	return Body;
}
}

bool FBenchChaos::Create(UWorld& World, const TArray<FDesignPart>& Parts, int32 Ships, bool bDense)
{
	Fixture = &Parts;
	bExpectContact = bDense;
	TArray<const FDesignPart*> All;
	for (const FDesignPart& Part : Parts)
	{
		All.Add(&Part);
	}

	for (int32 Index = 0; Index < Ships; ++Index)
	{
		const double Side = Index % 2 == 0 ? -1.0 : 1.0;
		const int32 Pair = Index / 2;
		const FVector Origin(Side * (bDense ? 1800 : 9000), (Pair % 5 - 2) * 3500,
			2000 + (Pair / 5) * 3500);
		UBenchCompoundBody* Body = SpawnBody(World, All, FTransform(Origin));
		if (!Body || !Body->IsSimulatingPhysics() || !Body->BodyInstance.IsValidBodyInstance())
		{
			return false;
		}
		Body->SetPhysicsLinearVelocity(FVector(-Side * 850, 0, 0));
		Bodies.Add(Body);
	}
	return true;
}

namespace
{
bool SplitProbeHull(UBenchCompoundBody& Parent, const TArray<const FDesignPart*> (&Fragments)[2],
	int32 ExpectedParts, int32& PublishedCount)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(BTBBench_ChaosSplitHull);
	const FTransform Pose = Parent.GetComponentTransform();
	// Exercise omega cross r even when the contact itself produced no spin.
	Parent.SetPhysicsAngularVelocityInRadians(FVector(0.15, -0.2, 0.25));
	const FVector Angular = Parent.GetPhysicsAngularVelocityInRadians();
	const FVector ParentCenter = Parent.GetCenterOfMass();
	const FVector ParentVelocity = Parent.GetPhysicsLinearVelocity();

	UBenchCompoundBody* Children[2] = {};
	TSet<FString> PublishedIds;
	bool bValid = !Angular.IsNearlyZero();
	for (int32 FragmentIndex = 0; FragmentIndex < UE_ARRAY_COUNT(Children) && bValid; ++FragmentIndex)
	{
		const auto& Fragment = Fragments[FragmentIndex];
		UBenchCompoundBody* Child = SpawnBody(*Parent.GetWorld(), Fragment, Pose);
		Children[FragmentIndex] = Child;
		if (!Child || !Child->IsSimulatingPhysics() || !Child->BodyInstance.IsValidBodyInstance())
		{
			bValid = false;
			break;
		}

		const FVector ChildVelocity = ParentVelocity + FVector::CrossProduct(Angular, Child->GetCenterOfMass() - ParentCenter);
		Child->SetPhysicsLinearVelocity(ChildVelocity);
		Child->SetPhysicsAngularVelocityInRadians(Angular);
		const auto& Shapes = Child->GetBodySetup()->AggGeom.BoxElems;
		bValid = Shapes.Num() == Fragment.Num() && Child->GetComponentTransform().Equals(Pose, 0.01)
			&& Child->GetPhysicsLinearVelocity().Equals(ChildVelocity, 0.01)
			&& Child->GetPhysicsAngularVelocityInRadians().Equals(Angular, 0.01);

		for (int32 Index = 0; Index < Fragment.Num() && bValid; ++Index)
		{
			const FDesignPart& Part = *Fragment[Index];
			const FKBoxElem& Shape = Shapes[Index];
			const FTransform LocalShape(Shape.Rotation, Shape.Center);
			const FTransform Expected(Part.LocalTransform.GetRotation(), Part.LocalTransform.GetLocation());
			const FVector ActualSize(Shape.X, Shape.Y, Shape.Z);
			bValid = !PublishedIds.Contains(Part.Id) && ActualSize.Equals(Part.LocalTransform.GetScale3D() * 98, 0.01)
				&& (LocalShape * Child->GetComponentTransform()).Equals(Expected * Pose, 0.01);
			PublishedIds.Add(Part.Id);
		}
	}

	if (bValid && PublishedIds.Num() == ExpectedParts && Parent.GetOwner()->Destroy())
	{
		PublishedCount += PublishedIds.Num();
		return true;
	}

	// A failed replacement must not leave overlapping child bodies registered.
	for (UBenchCompoundBody* Child : Children)
	{
		if (Child)
		{
			Child->GetOwner()->Destroy();
		}
	}
	return false;
}
}

bool FBenchChaos::Finish(FJsonObject& Report, int32 SplitShips)
{
	int32 ContactEvents = 0;
	for (const UBenchCompoundBody* Body : Bodies)
	{
		ContactEvents += Body->ContactEvents;
	}
	Report.SetNumberField(TEXT("bodiesBeforeSplit"), Bodies.Num());
	Report.SetNumberField(TEXT("boxShapesBeforeSplit"), Bodies.Num() * Fixture->Num());
	Report.SetNumberField(TEXT("nonzeroImpulseHitEvents"), ContactEvents);
	Report.SetBoolField(TEXT("dense"), bExpectContact);
	Report.SetStringField(TEXT("splitStrategy"), TEXT("local-y-plane"));
	Report.SetNumberField(TEXT("splitShipsRequested"), SplitShips);

	// Prepare the common synthetic cut once. All parents and children are published in this PostPhysics tick.
	TArray<const FDesignPart*> Fragments[2];
	for (const FDesignPart& Part : *Fixture)
	{
		Fragments[Part.LocalTransform.GetLocation().Y < 0 ? 0 : 1].Add(&Part);
	}
	if (Fragments[0].IsEmpty() || Fragments[1].IsEmpty())
	{
		return false;
	}

	int32 SplitCount = 0;
	int32 PublishedCount = 0;
	const double SplitStart = FPlatformTime::Seconds();
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(BTBBench_ChaosSplitBatch);
		for (int32 Index = 0; Index < SplitShips; ++Index)
		{
			if (!SplitProbeHull(*Bodies[Index], Fragments, Fixture->Num(), PublishedCount))
			{
				Report.SetNumberField(TEXT("splitFailedShipIndex"), Index);
				break;
			}
			++SplitCount;
		}
	}
	const bool bValid = SplitCount == SplitShips && PublishedCount == SplitShips * Fixture->Num();
	Report.SetNumberField(TEXT("splitGameThreadMs"), (FPlatformTime::Seconds() - SplitStart) * 1000);
	Report.SetNumberField(TEXT("splitShipsCompleted"), SplitCount);
	Report.SetNumberField(TEXT("splitChildBodies"), SplitCount * 2);
	// IDs are unique within each hull. The same fixture IDs repeat across hulls.
	Report.SetNumberField(TEXT("splitUniqueIds"), PublishedCount);
	Report.SetNumberField(TEXT("splitNewShapes"), PublishedCount);
	Report.SetBoolField(TEXT("splitPoseAndVelocityPassed"), bValid);
	return bValid && (bExpectContact ? ContactEvents > 0 : ContactEvents == 0);
}
}
