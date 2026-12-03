#include "Sim/BTBFragment.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Sim/BTBHullBody.h"
#include "UObject/ConstructorHelpers.h"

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
    const FVector& LinearVelocityCmPerSec, const FVector& AngularVelocityRadPerSec, FString& OutError)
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
    Hull->SetPhysicsLinearVelocity(LinearVelocityCmPerSec);
    Hull->SetPhysicsAngularVelocityInRadians(AngularVelocityRadPerSec, false);

    VisualParts->ClearInstances();
    for (const BTB::Assembly::FPartPhysics& Part : Body.Parts)
    {
        const FTransform PartTransform(Part.Box.Rotation, Part.Box.CenterCm, Part.Box.SizeCm / 100.0);
        VisualParts->AddInstance(PartTransform, false);
    }
    return true;
}
