// Creates a detached rigid body and transfers motion from the original hull's center of mass.
#include "Sim/BTBFragment.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Sim/BTBHullBody.h"
#include "UObject/ConstructorHelpers.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

ABTBFragment::ABTBFragment()
{
    PrimaryActorTick.bCanEverTick = false;
    Hull = CreateDefaultSubobject<UBTBHullBody>(TEXT("Hull"));
    SetRootComponent(Hull);
    VisualParts = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("VisualParts"));
    VisualParts->SetupAttachment(Hull);
    VisualParts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    VisualParts->SetCastShadow(true);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    VisualParts->SetStaticMesh(Cube.Object);
}

bool ABTBFragment::InitializeFragment(const BTB::Assembly::FShipBody& InBody, const FTransform& SourcePose,
    const FVector& LinearVelocityCmPerSec, const FVector& AngularVelocityRadPerSec,
    const FVector& SourceCenterOfMass, FString& OutError)
{
    if (InBody.Parts.IsEmpty() || InBody.MassKg <= 0.0f)
    {
        OutError = TEXT("A fragment needs a non-empty, positive-mass body");
        return false;
    }
    Body = InBody;
    SetActorTransform(SourcePose);

    TArray<int32> PartIndices;
    PartIndices.Reserve(Body.Parts.Num());
    for (const BTB::Assembly::FPartPhysics& Part : Body.Parts)
    {
        PartIndices.Add(Part.PartIndex);
    }
    if (!Hull->InitializeSubset(Body, PartIndices, OutError))
    {
        return false;
    }
    Hull->SetLinearDamping(LinearDamping);
    Hull->SetAngularDamping(AngularDamping);
    Hull->SetSimulatePhysics(true);
    Hull->SetPhysicsLinearVelocity(BTB::Assembly::VelocityAtPoint(
        LinearVelocityCmPerSec, AngularVelocityRadPerSec, Hull->GetCenterOfMass(), SourceCenterOfMass));
    Hull->SetPhysicsAngularVelocityInRadians(AngularVelocityRadPerSec, false);

    {
        TRACE_CPUPROFILER_EVENT_SCOPE(BTB_FractureFragmentVisuals);
        TArray<FTransform> Transforms;
        Transforms.Reserve(Body.Parts.Num());
        for (const BTB::Assembly::FPartPhysics& Part : Body.Parts)
        {
            Transforms.Emplace(Part.Box.Rotation, Part.Box.CenterCm, Part.Box.SizeCm / 100.0);
        }
        VisualParts->AddInstances(Transforms, false, false, false);
    }
    return true;
}
