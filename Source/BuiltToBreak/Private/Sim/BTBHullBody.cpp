// Builds the production compound body from resolved part boxes and applies hover output to Chaos.
#include "Sim/BTBHullBody.h"

#include "PhysicsEngine/BodySetup.h"
#include "Build/BrickPacking.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

UBTBHullBody::UBTBHullBody()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetCollisionProfileName(TEXT("PhysicsActor"));
    SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    SetGenerateOverlapEvents(false);
    SetNotifyRigidBodyCollision(true);
    SetLinearDamping(0.0f);
    SetAngularDamping(0.0f);
    BodyInstance.bStartAwake = true;
}

bool UBTBHullBody::Initialize(const BTB::Assembly::FShipBody& Body, FString& OutError)
{
    TArray<int32> AllParts;
    AllParts.Reserve(Body.Parts.Num());
    for (const BTB::Assembly::FPartPhysics& Part : Body.Parts)
    {
        AllParts.Add(Part.PartIndex);
    }
    return InitializeSubset(Body, AllParts, OutError);
}

bool UBTBHullBody::InitializeDebris(const BTB::Assembly::FShipBody& Body, FString& OutError)
{
    bDebris = true;
    SetNotifyRigidBodyCollision(false);
    return Initialize(Body, OutError);
}

bool UBTBHullBody::InitializeSubset(const BTB::Assembly::FShipBody& Body, TConstArrayView<int32> PartIndices,
    FString& OutError)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_BuildChaosHull);
    if (Body.Parts.IsEmpty() || PartIndices.IsEmpty())
    {
        OutError = TEXT("Cannot build a hull body from an empty part set");
        return false;
    }
    float SubsetMass = 0.0f;
    for (const int32 PartIndex : PartIndices)
    {
        if (!Body.Parts.IsValidIndex(PartIndex))
        {
            OutError = FString::Printf(TEXT("Hull part index %d is outside the assembly"), PartIndex);
            return false;
        }
        if (Body.Parts[PartIndex].PartIndex != PartIndex)
        {
            OutError = FString::Printf(TEXT("Hull part %d carries a different stable index"), PartIndex);
            return false;
        }
        SubsetMass += Body.Parts[PartIndex].MassKg;
    }
    if (SubsetMass <= 0.0f)
    {
        OutError = TEXT("A hull body needs positive mass");
        return false;
    }

    const bool bWasSimulating = IsSimulatingPhysics();
    const FVector PreviousLinearVelocity = bWasSimulating ? GetPhysicsLinearVelocity() : FVector::ZeroVector;
    const FVector PreviousAngularVelocity = bWasSimulating ? GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector;
    if (bWasSimulating)
    {
        SetSimulatePhysics(false);
    }

    Assembly = Body;
    ActivePartIndices = TArray<int32>(PartIndices.GetData(), PartIndices.Num());
    BuildShapeSetup(Assembly, ActivePartIndices);
    // A spawned component can register before its design is loaded, with no geometry yet.
    if (IsRegistered())
    {
        RecreatePhysicsState();
        UpdateBounds();
    }
    SetMassOverrideInKg(NAME_None, SubsetMass, true);
    if (bWasSimulating)
    {
        SetSimulatePhysics(true);
        SetPhysicsLinearVelocity(PreviousLinearVelocity);
        SetPhysicsAngularVelocityInRadians(PreviousAngularVelocity);
    }
    OutError.Reset();
    return true;
}

void UBTBHullBody::BuildShapeSetup(const BTB::Assembly::FShipBody& Body, TConstArrayView<int32> PartIndices)
{
    // A generic primitive supports the whole aggregate; UBoxComponent asserts that it owns one box only.
    if (!RuntimeBodySetup)
    {
        RuntimeBodySetup = NewObject<UBodySetup>(this);
    }
    RuntimeBodySetup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
    RuntimeBodySetup->bNeverNeedsCookedCollisionData = true;
    RuntimeBodySetup->AggGeom.EmptyElements();
    TArray<BTB::Bricks::FBrickRun> Runs;
    RuntimeBodySetup->AggGeom.BoxElems.Reserve(PartIndices.Num());
    for (const int32 PartIndex : PartIndices)
    {
        const BTB::Assembly::FPartBox& Box = Body.Parts[PartIndex].Box;
        if (bDebris)
        {
            const FVector Size = Body.Parts[PartIndex].BrickSizeCm;
            const FVector Gap = Size - Box.SizeCm;
            if (Size.GetMin() > 0 && Gap.GetMin() >= 0 && Gap.GetMax() <= 4 &&
                BTB::Bricks::AddCube(Runs, FTransform(Box.Rotation, Box.CenterCm, Size / 100.), PartIndex))
            {
                continue;
            }
        }
        FKBoxElem& Elem = RuntimeBodySetup->AggGeom.BoxElems.AddDefaulted_GetRef();
        Elem.X = static_cast<float>(Box.SizeCm.X);
        Elem.Y = static_cast<float>(Box.SizeCm.Y);
        Elem.Z = static_cast<float>(Box.SizeCm.Z);
        Elem.Center = Box.CenterCm;
        Elem.Rotation = Box.Rotation.Rotator();
    }
    BTB::Bricks::Pack(Runs);
    for (const auto& Run : Runs)
    {
        // Keep the exterior inset of the first proxy. Only full face neighbors are joined.
        const auto& First = Body.Parts[Run.Members[0]].Box;
        const FVector Half = First.SizeCm * 0.5;
        const FVector ProxySize = FBox(-Half, Half).TransformBy(FTransform(First.Rotation)).GetSize();
        const FVector Size = Run.Bounds.GetSize() - Run.TileCm + ProxySize;
        FKBoxElem& Elem = RuntimeBodySetup->AggGeom.BoxElems.AddDefaulted_GetRef();
        Elem.Center = Run.Bounds.GetCenter();
        Elem.X = Size.X;
        Elem.Y = Size.Y;
        Elem.Z = Size.Z;
    }
    // BodySetup caches no bounds here; CalcBounds reads the aggregates directly.
    RuntimeBodySetup->AggGeom.BoxElems.Shrink();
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
    return RuntimeBodySetup ? RuntimeBodySetup.Get() : Super::GetBodySetup();
}
FBoxSphereBounds UBTBHullBody::CalcBounds(const FTransform& LocalToWorld) const
{
    return RuntimeBodySetup
        ? FBoxSphereBounds(RuntimeBodySetup->AggGeom.CalcAABB(LocalToWorld))
        : Super::CalcBounds(LocalToWorld);
}
