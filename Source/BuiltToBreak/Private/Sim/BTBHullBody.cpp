// Builds the production compound body from resolved part boxes and applies hover output to Chaos.
#include "Sim/BTBHullBody.h"

#include "PhysicsEngine/BodySetup.h"

UBTBHullBody::UBTBHullBody()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetCollisionProfileName(TEXT("PhysicsActor"));
    SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    SetGenerateOverlapEvents(false);
    SetNotifyRigidBodyCollision(true);
    SetLinearDamping(0.0f);
    SetAngularDamping(0.0f);
    BodyInstance.bStartAwake = true;
}

bool UBTBHullBody::Initialize(const BTB::Assembly::FShipBody& Body, FString& OutError)
{
    if (Body.Parts.IsEmpty() || Body.MassKg <= 0.0f)
    {
        OutError = TEXT("Cannot build a hull body from an empty or massless assembly");
        return false;
    }
    TArray<int32> AllParts;
    AllParts.Reserve(Body.Parts.Num());
    for (const BTB::Assembly::FPartPhysics& Part : Body.Parts)
    {
        AllParts.Add(Part.PartIndex);
    }
    Assembly = Body;
    BuildShapeSetup(Assembly, AllParts);
    SetMassOverrideInKg(NAME_None, Assembly.MassKg, true);
    OutError.Reset();
    return true;
}

void UBTBHullBody::BuildShapeSetup(const BTB::Assembly::FShipBody& Body, TConstArrayView<int32> PartIndices)
{
    // UShapeComponent already owns ShapeBodySetup; rebuild the aggregate in place.
    if (!ShapeBodySetup)
    {
        ShapeBodySetup = NewObject<UBodySetup>(this);
    }
    ShapeBodySetup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
    ShapeBodySetup->bNeverNeedsCookedCollisionData = true;
    ShapeBodySetup->AggGeom.EmptyElements();
    ShapeBodySetup->AggGeom.BoxElems.Reserve(PartIndices.Num());
    for (const int32 PartIndex : PartIndices)
    {
        const BTB::Assembly::FPartBox& Box = Body.Parts[PartIndex].Box;
        FKBoxElem& Elem = ShapeBodySetup->AggGeom.BoxElems.AddDefaulted_GetRef();
        Elem.X = static_cast<float>(Box.SizeCm.X);
        Elem.Y = static_cast<float>(Box.SizeCm.Y);
        Elem.Z = static_cast<float>(Box.SizeCm.Z);
        Elem.Center = Box.CenterCm;
        Elem.Rotation = Box.Rotation.Rotator();
    }
    // BodySetup caches no bounds here; CalcBounds reads the aggregates directly.
    ShapeBodySetup->AggGeom.BoxElems.Shrink();
}

void UBTBHullBody::ApplyHoverThrust(int32 ThrusterIndex, const FVector& LocalPositionCm, float ForceKgCmPerSec2)
{
    if (!IsSimulatingPhysics() || FMath::IsNearlyZero(ForceKgCmPerSec2))
    {
        return;
    }
    const FVector WorldLocation = GetComponentTransform().TransformPositionNoScale(LocalPositionCm);
    // HoverFlightController always pushes along world up, whatever the hull's attitude.
    AddForceAtLocation(FVector(0.0, 0.0, ForceKgCmPerSec2), WorldLocation);
    ++ThrustApplications;
}

void UBTBHullBody::SetWorldAngularVelocity(const FVector& RadPerSec)
{
    if (IsSimulatingPhysics())
    {
        SetPhysicsAngularVelocityInRadians(RadPerSec, false);
    }
}

UBodySetup* UBTBHullBody::GetBodySetup()
{
    return ShapeBodySetup ? ShapeBodySetup.Get() : Super::GetBodySetup();
}
FBoxSphereBounds UBTBHullBody::CalcBounds(const FTransform& LocalToWorld) const
{
    return ShapeBodySetup
        ? FBoxSphereBounds(ShapeBodySetup->AggGeom.CalcAABB(LocalToWorld))
        : Super::CalcBounds(LocalToWorld);
}
