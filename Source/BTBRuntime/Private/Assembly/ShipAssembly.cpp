// Resolves part boxes into mass properties and keeps fracture planning independent of engine physics.
#include "Assembly/ShipAssembly.h"
#include "Assembly/ChunkConnectivity.h"
#include "Design/StructuralMaterials.h"

namespace BTB::Assembly
{
namespace
{
constexpr double MinimumMassKg = 1.0e-4;

bool IsFiniteVector(const FVector& Value)
{
    return !Value.ContainsNaN() && FMath::IsFinite(Value.X) && FMath::IsFinite(Value.Y) && FMath::IsFinite(Value.Z);
}

void AddBoxBounds(FBox& Bounds, const FPartBox& Box)
{
    const FVector Half = Box.SizeCm * 0.5;
    const FTransform BoxToUnit(Box.Rotation, Box.CenterCm);
    const FVector Corners[8] = {
        {-Half.X, -Half.Y, -Half.Z}, {Half.X, -Half.Y, -Half.Z}, {-Half.X, Half.Y, -Half.Z},
        {Half.X, Half.Y, -Half.Z}, {-Half.X, -Half.Y, Half.Z}, {Half.X, -Half.Y, Half.Z},
        {-Half.X, Half.Y, Half.Z}, {Half.X, Half.Y, Half.Z}};
    for (const FVector& Corner : Corners)
    {
        Bounds += BoxToUnit.TransformPosition(Corner);
    }
}

// Adds one uniform box to a tensor about the unit origin, then shifts it to the final center of mass.
void AddBoxInertia(FInertiaTensor& Tensor, const FPartPhysics& Part, const FVector& CenterOfMassCm)
{
    const double Mass = Part.MassKg;
    const double SizeX = Part.Box.SizeCm.X;
    const double SizeY = Part.Box.SizeCm.Y;
    const double SizeZ = Part.Box.SizeCm.Z;
    const double LocalX = Mass / 12.0 * (SizeY * SizeY + SizeZ * SizeZ);
    const double LocalY = Mass / 12.0 * (SizeX * SizeX + SizeZ * SizeZ);
    const double LocalZ = Mass / 12.0 * (SizeX * SizeX + SizeY * SizeY);

    const FMatrix Rotation = Part.Box.Rotation.ToMatrix();
    const FVector AxisX = Rotation.GetScaledAxis(EAxis::X);
    const FVector AxisY = Rotation.GetScaledAxis(EAxis::Y);
    const FVector AxisZ = Rotation.GetScaledAxis(EAxis::Z);
    Tensor.XX += LocalX * AxisX.X * AxisX.X + LocalY * AxisY.X * AxisY.X + LocalZ * AxisZ.X * AxisZ.X;
    Tensor.YY += LocalX * AxisX.Y * AxisX.Y + LocalY * AxisY.Y * AxisY.Y + LocalZ * AxisZ.Y * AxisZ.Y;
    Tensor.ZZ += LocalX * AxisX.Z * AxisX.Z + LocalY * AxisY.Z * AxisY.Z + LocalZ * AxisZ.Z * AxisZ.Z;
    Tensor.XY += LocalX * AxisX.X * AxisX.Y + LocalY * AxisY.X * AxisY.Y + LocalZ * AxisZ.X * AxisZ.Y;
    Tensor.XZ += LocalX * AxisX.X * AxisX.Z + LocalY * AxisY.X * AxisY.Z + LocalZ * AxisZ.X * AxisZ.Z;
    Tensor.YZ += LocalX * AxisX.Y * AxisX.Z + LocalY * AxisY.Y * AxisY.Z + LocalZ * AxisZ.Y * AxisZ.Z;

    const FVector Offset = Part.Box.CenterCm - CenterOfMassCm;
    Tensor.XX += Mass * (Offset.Y * Offset.Y + Offset.Z * Offset.Z);
    Tensor.YY += Mass * (Offset.X * Offset.X + Offset.Z * Offset.Z);
    Tensor.ZZ += Mass * (Offset.X * Offset.X + Offset.Y * Offset.Y);
    Tensor.XY -= Mass * Offset.X * Offset.Y;
    Tensor.XZ -= Mass * Offset.X * Offset.Z;
    Tensor.YZ -= Mass * Offset.Y * Offset.Z;
}

void AccumulateGroup(const FShipBody& Body, TConstArrayView<int32> PartIndices, float& OutMass,
    FVector& OutCenterCm)
{
    OutMass = 0.0f;
    OutCenterCm = FVector::ZeroVector;
    for (const int32 PartIndex : PartIndices)
    {
        const FPartPhysics& Part = Body.Parts[PartIndex];
        OutMass += Part.MassKg;
        OutCenterCm += Part.Box.CenterCm * Part.MassKg;
    }
    if (OutMass > MinimumMassKg)
    {
        OutCenterCm /= OutMass;
    }
}

// In a previously connected hull, every surviving component touches a removed part.
bool SurvivingBoundaryIsConnected(const Design::FBlockGraph& Graph, const TBitArray<>& Alive,
    TConstArrayView<int32> Destroyed)
{
    TBitArray<> Boundary(false, Alive.Num());
    int32 Remaining = 0;
    int32 Start = INDEX_NONE;
    for (const int32 Removed : Destroyed)
    {
        for (const int32 Neighbor : Graph.GetNeighbors(Removed))
        {
            if (Alive[Neighbor] && !Boundary[Neighbor])
            {
                Boundary[Neighbor] = true;
                ++Remaining;
                Start = Neighbor;
            }
        }
    }
    if (Remaining <= 1)
    {
        return true;
    }

    TBitArray<> Visited(false, Alive.Num());
    TArray<int32> Stack;
    Stack.Add(Start);
    Visited[Start] = true;
    --Remaining;
    while (!Stack.IsEmpty())
    {
        for (const int32 Neighbor : Graph.GetNeighbors(Stack.Pop(EAllowShrinking::No)))
        {
            if (!Alive[Neighbor] || Visited[Neighbor])
            {
                continue;
            }
            Visited[Neighbor] = true;
            if (Boundary[Neighbor] && --Remaining == 0)
            {
                return true;
            }
            Stack.Add(Neighbor);
        }
    }
    return false;
}

// Groups alive parts into connected components, ordered by their lowest part index.
void FindAliveComponents(const FShipBody& Body, const Design::FBlockGraph& Graph, const TBitArray<>& Alive,
    TArray<TArray<int32>>& OutComponents)
{
    TBitArray<> Visited(false, Body.Parts.Num());
    TArray<int32> Stack;
    for (int32 Root = 0; Root < Body.Parts.Num(); ++Root)
    {
        if (!Alive[Root] || Visited[Root])
        {
            continue;
        }
        TArray<int32>& Component = OutComponents.AddDefaulted_GetRef();
        Component.Add(Root);
        Visited[Root] = true;
        Stack.Reset();
        Stack.Add(Root);
        while (!Stack.IsEmpty())
        {
            const int32 Current = Stack.Pop(EAllowShrinking::No);
            for (const int32 Neighbor : Graph.GetNeighbors(Current))
            {
                if (Alive.IsValidIndex(Neighbor) && Alive[Neighbor] && !Visited[Neighbor])
                {
                    Visited[Neighbor] = true;
                    Component.Add(Neighbor);
                    Stack.Add(Neighbor);
                }
            }
        }
        Component.Sort();
    }
}
}

FVector VelocityAtPoint(const FVector& LinearVelocityCmPerSec, const FVector& AngularVelocityRadPerSec,
    const FVector& PointCm, const FVector& CenterOfMassCm)
{
    return LinearVelocityCmPerSec + FVector::CrossProduct(AngularVelocityRadPerSec, PointCm - CenterOfMassCm);
}

bool FShipBody::Build(const Design::FDesignDocument& Design, const Design::FDesignCatalog& Catalog,
    FShipBody& Out, FString& OutError)
{
    if (Design.Parts.IsEmpty())
    {
        OutError = TEXT("Cannot assemble an empty design");
        return false;
    }

    FShipBody Candidate;
    Candidate.Parts.Reserve(Design.Parts.Num());
    FVector WeightedCenter = FVector::ZeroVector;
    double TotalMass = 0.0;
    for (int32 PartIndex = 0; PartIndex < Design.Parts.Num(); ++PartIndex)
    {
        const Design::FDesignPart& Source = Design.Parts[PartIndex];
        const Design::FDesignPartDefinition* Definition = Catalog.FindByPredicate([&Source](const auto& Entry)
        {
            return Entry.Id.Equals(Source.TypeId, ESearchCase::CaseSensitive);
        });
        if (!Definition)
        {
            OutError = FString::Printf(TEXT("Unknown part type on instance %s (type %s)"), *Source.Id, *Source.TypeId);
            return false;
        }
        if (!Definition->Connection.IsSet())
        {
            OutError = FString::Printf(TEXT("Missing box proxy for instance %s (type %s)"), *Source.Id, *Source.TypeId);
            return false;
        }
        if (!FMath::IsFinite(Definition->MassKg) || Definition->MassKg <= 0.0f ||
            !FMath::IsFinite(Definition->MaxDurability) || Definition->MaxDurability <= 0.0f)
        {
            OutError = FString::Printf(TEXT("Invalid mass or durability on instance %s (type %s)"), *Source.Id,
                *Source.TypeId);
            return false;
        }

        FPartPhysics Part;
        Part.PartIndex = PartIndex;
        const auto Properties = Design::ResolveStructuralProperties(*Definition, Source.MaterialId,
            Source.LocalTransform.GetScale3D());
        Part.MassKg = Properties.MassKg;
        Part.MaxDurability = Properties.Durability;
        Part.CollisionSpeedThresholdCmPerSec = Definition->Collision.SpeedThresholdCmPerSec;
        Part.DamagePerJoule = Definition->Collision.DamagePerJoule;
        Part.Explosion = Definition->Explosion;
        Part.bCockpit = Definition->bCockpit;
        Part.Box.SizeCm = Definition->Collision.SizeCm;
        if (Design::SupportsStructuralMaterial(*Definition))
        {
            Part.BrickSizeCm = Source.LocalTransform.GetScale3D() * 100.0;
        }
        Part.Box.CenterCm = Source.LocalTransform.TransformPositionNoScale(Definition->Connection->ProbeCenterCm);
        Part.Box.Rotation = Source.LocalTransform.GetRotation();
        if (!IsFiniteVector(Part.Box.SizeCm) || Part.Box.SizeCm.GetMin() <= 0.0 ||
            !IsFiniteVector(Part.Box.CenterCm) || Part.Box.Rotation.ContainsNaN())
        {
            OutError = FString::Printf(TEXT("Invalid box proxy on instance %s (type %s)"), *Source.Id, *Source.TypeId);
            return false;
        }
        if (Part.bCockpit && Candidate.CockpitPartIndex != INDEX_NONE)
        {
            OutError = FString::Printf(TEXT("A unit may only contain one cockpit, found another on %s"), *Source.Id);
            return false;
        }
        if (Part.bCockpit)
        {
            Candidate.CockpitPartIndex = PartIndex;
        }
        if (Definition->Hover.IsSet() && Candidate.HoverControllerPartIndex == INDEX_NONE)
        {
            Candidate.HoverControllerPartIndex = PartIndex;
        }
        if (Definition->Power.IsSet())
        {
            ++Candidate.PowerNodeCount;
        }

        TotalMass += Part.MassKg;
        WeightedCenter += Part.Box.CenterCm * Part.MassKg;
        AddBoxBounds(Candidate.BoundsCm, Part.Box);
        Candidate.Parts.Add(Part);
    }

    Candidate.MassKg = static_cast<float>(TotalMass);
    Candidate.CenterOfMassCm = WeightedCenter / TotalMass;
    for (const FPartPhysics& Part : Candidate.Parts)
    {
        AddBoxInertia(Candidate.InertiaKgCm2, Part, Candidate.CenterOfMassCm);
    }
    Out = MoveTemp(Candidate);
    OutError.Reset();
    return true;
}

bool FShipBody::Subset(const FShipBody& Source, TConstArrayView<int32> PartIndices, FShipBody& Out,
    FString& OutError)
{
    if (PartIndices.IsEmpty())
    {
        OutError = TEXT("Cannot build a fragment from zero parts");
        return false;
    }

    FShipBody Candidate;
    Candidate.Parts.Reserve(PartIndices.Num());
    FVector WeightedCenter = FVector::ZeroVector;
    double TotalMass = 0.0;
    for (int32 NewIndex = 0; NewIndex < PartIndices.Num(); ++NewIndex)
    {
        const int32 SourceIndex = PartIndices[NewIndex];
        if (!Source.Parts.IsValidIndex(SourceIndex))
        {
            OutError = FString::Printf(TEXT("Subset part index %d is outside the source body"), SourceIndex);
            return false;
        }
        FPartPhysics Part = Source.Parts[SourceIndex];
        Part.PartIndex = NewIndex;
        if (Part.bCockpit)
        {
            Candidate.CockpitPartIndex = NewIndex;
        }
        if (Source.HoverControllerPartIndex == SourceIndex)
        {
            Candidate.HoverControllerPartIndex = NewIndex;
        }
        TotalMass += Part.MassKg;
        WeightedCenter += Part.Box.CenterCm * Part.MassKg;
        AddBoxBounds(Candidate.BoundsCm, Part.Box);
        Candidate.Parts.Add(Part);
    }

    if (TotalMass <= MinimumMassKg)
    {
        OutError = TEXT("A fragment must have positive mass");
        return false;
    }
    Candidate.MassKg = static_cast<float>(TotalMass);
    Candidate.CenterOfMassCm = WeightedCenter / TotalMass;
    for (const FPartPhysics& Part : Candidate.Parts)
    {
        AddBoxInertia(Candidate.InertiaKgCm2, Part, Candidate.CenterOfMassCm);
    }
    Out = MoveTemp(Candidate);
    OutError.Reset();
    return true;
}

bool FFracturePlan::Plan(const FShipBody& Body, const Design::FBlockGraph& Graph,
    TConstArrayView<int32> DestroyedPartIndices, FFracturePlan& Out, FString& OutError,
    const TBitArray<>* OwnedParts, bool bOwnedPartsWereConnected, FChunkConnectivity* Connectivity)
{
    if (Graph.GetPartCount() != Body.Parts.Num())
    {
        OutError = FString::Printf(TEXT("Graph covers %d parts but the body has %d"), Graph.GetPartCount(),
            Body.Parts.Num());
        return false;
    }

    if (OwnedParts && OwnedParts->Num() != Body.Parts.Num())
    {
        OutError = TEXT("The owned part mask does not cover the assembly");
        return false;
    }
    TBitArray<> Alive = OwnedParts ? *OwnedParts : TBitArray<>(true, Body.Parts.Num());
    for (const int32 PartIndex : DestroyedPartIndices)
    {
        if (!Alive.IsValidIndex(PartIndex) || (OwnedParts && !(*OwnedParts)[PartIndex]))
        {
            OutError = FString::Printf(TEXT("Destroyed part index %d is not owned by the body"), PartIndex);
            return false;
        }
        Alive[PartIndex] = false;
    }

    FFracturePlan Candidate;
    if (bOwnedPartsWereConnected && SurvivingBoundaryIsConnected(Graph, Alive, DestroyedPartIndices))
    {
        for (TConstSetBitIterator<> Part(Alive); Part; ++Part)
        {
            Candidate.RetainedPartIndices.Add(Part.GetIndex());
        }
        AccumulateGroup(Body, Candidate.RetainedPartIndices, Candidate.RetainedMassKg,
            Candidate.RetainedCenterOfMassCm);
        Out = MoveTemp(Candidate);
        OutError.Reset();
        return true;
    }

    TArray<TArray<int32>> Components;
    if (Connectivity)
    {
        Connectivity->Update([&](int32 I) { return bool(Alive[I]); },
            [&](int32 I, TFunctionRef<void(int32)> Emit)
            {
                for (int32 Other : Graph.GetNeighbors(I))
                {
                    Emit(Other);
                }
            }, [](int32) { return false; });
        Connectivity->Collect({}, true, Components);
    }
    else
    {
        FindAliveComponents(Body, Graph, Alive, Components);
    }
    if (Components.IsEmpty())
    {
        Out = MoveTemp(Candidate);
        OutError.Reset();
        return true;
    }

    int32 Retained = INDEX_NONE;
    if (Body.CockpitPartIndex != INDEX_NONE && Alive[Body.CockpitPartIndex])
    {
        Retained = Components.IndexOfByPredicate([&Body](const TArray<int32>& Component)
        {
            return Component.Contains(Body.CockpitPartIndex);
        });
    }
    if (Retained == INDEX_NONE)
    {
        // Without a cockpit the largest group keeps the unit's pose; ties fall to the earliest root.
        int32 LargestCount = 0;
        for (int32 Index = 0; Index < Components.Num(); ++Index)
        {
            if (Components[Index].Num() > LargestCount)
            {
                LargestCount = Components[Index].Num();
                Retained = Index;
            }
        }
    }

    Candidate.RetainedPartIndices = Components[Retained];
    AccumulateGroup(Body, Candidate.RetainedPartIndices, Candidate.RetainedMassKg,
        Candidate.RetainedCenterOfMassCm);
    for (int32 Index = 0; Index < Components.Num(); ++Index)
    {
        if (Index == Retained)
        {
            continue;
        }
        FFragmentPlan& Fragment = Candidate.Fragments.AddDefaulted_GetRef();
        Fragment.PartIndices = Components[Index];
        AccumulateGroup(Body, Fragment.PartIndices, Fragment.MassKg, Fragment.CenterOfMassCm);
    }

    Out = MoveTemp(Candidate);
    OutError.Reset();
    return true;
}
}
