
#include "BenchChaos.h"

#include "BenchCompoundBody.h"
#include "BenchDesign.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "PhysicsEngine/BodySetup.h"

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
		if (!Body->IsSimulatingPhysics() || !Body->BodyInstance.IsValidBodyInstance())
		{
			return false;
		}
		Body->SetPhysicsLinearVelocity(FVector(-Side * 850, 0, 0));
		Bodies.Add(Body);
	}
	return true;
}

bool FBenchChaos::Finish(FJsonObject& Report)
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

	// The P0 topology cut is fixed input. The old body is retired before the next physics step.
	UBenchCompoundBody* Parent = Bodies[0];
	const FTransform Pose = Parent->GetComponentTransform();
	// Supply a nonzero angular velocity so that the child COM test exercises omega cross r.
	const FVector Angular(0.15, -0.2, 0.25);
	Parent->SetPhysicsAngularVelocityInRadians(Angular);
	const FVector ParentCenter = Parent->GetCenterOfMass();
	const FVector ParentVelocity = Parent->GetPhysicsLinearVelocity();

	TArray<const FDesignPart*> Fragments[2];
	for (const FDesignPart& Part : *Fixture)
	{
		Fragments[Part.LocalTransform.GetLocation().Y < 0 ? 0 : 1].Add(&Part);
	}
	if (Fragments[0].IsEmpty() || Fragments[1].IsEmpty())
	{
		return false;
	}
	const double SplitStart = FPlatformTime::Seconds();
	TSet<FString> PublishedIds;
	int32 NewShapes = 0;
	bool bValid = true;
	for (const TArray<const FDesignPart*>& Fragment : Fragments)
	{
		UBenchCompoundBody* Child = SpawnBody(*Parent->GetWorld(), Fragment, Pose);
		const FVector ChildVelocity = ParentVelocity + FVector::CrossProduct(Angular, Child->GetCenterOfMass() - ParentCenter);
		Child->SetPhysicsLinearVelocity(ChildVelocity);
		Child->SetPhysicsAngularVelocityInRadians(Angular);
		bValid &= Child->BodyInstance.IsValidBodyInstance() && Child->GetComponentTransform().Equals(Pose, 0.01)
			&& Child->GetPhysicsLinearVelocity().Equals(ChildVelocity, 0.01)
			&& Child->GetPhysicsAngularVelocityInRadians().Equals(Angular, 0.01);

		const auto& Shapes = Child->GetBodySetup()->AggGeom.BoxElems;
		NewShapes += Shapes.Num();
		for (int32 Index = 0; Index < Fragment.Num(); ++Index)
		{
			const FDesignPart& Part = *Fragment[Index];
			const FTransform LocalShape(Shapes[Index].Rotation, Shapes[Index].Center);
			const FTransform Expected(Part.LocalTransform.GetRotation(), Part.LocalTransform.GetLocation());
			bValid &= !PublishedIds.Contains(Part.Id) && (LocalShape * Child->GetComponentTransform()).Equals(Expected * Pose, 0.01);
			PublishedIds.Add(Part.Id);
		}
	}
	bValid &= Parent->GetOwner()->Destroy();
	Report.SetNumberField(TEXT("splitGameThreadMs"), (FPlatformTime::Seconds() - SplitStart) * 1000);
	Report.SetNumberField(TEXT("splitUniqueIds"), PublishedIds.Num());
	Report.SetNumberField(TEXT("splitNewShapes"), NewShapes);
	Report.SetBoolField(TEXT("splitPoseAndVelocityPassed"), bValid);
	return bValid && PublishedIds.Num() == Fixture->Num() && NewShapes == Fixture->Num()
		&& (bExpectContact ? ContactEvents > 0 : ContactEvents == 0);
}
}
