// Validates saved building geometry and derives the footprint needed by world generation.
#include "World/WorldBuildingLibrary.h"

#include "Assembly/ShipAssembly.h"
#include "HAL/FileManager.h"

namespace BTB::World
{
namespace
{
constexpr int64 MaximumFileBytes = 4 * 1024 * 1024;
constexpr double MaximumRadiusCm = 12800.0;

bool PrepareTemplate(FWorldBuildingTemplate& Entry, const Design::FDesignCatalog& Catalog, FString& Error)
{
    Assembly::FShipBody Body;
    if (!Assembly::FShipBody::Build(Entry.Design, Catalog, Body, Error))
    {
        return false;
    }
    if (Body.CockpitPartIndex != INDEX_NONE)
    {
        Error = TEXT("A building cannot contain a cockpit.");
        return false;
    }

    FBox Bounds(ForceInit);
    for (const auto& Part : Entry.Design.Parts)
    {
        // Unity derives the foundation from grid dimensions, including each module's rotation.
        const FTransform& Pose = Part.LocalTransform;
        const FVector HalfSize = Pose.GetScale3D() * 50.0;
        if (HalfSize.GetMin() < 50.0 || HalfSize.GetMax() > 3200.0 ||
            Pose.GetLocation().SizeSquared() > FMath::Square(100000.0))
        {
            Error = FString::Printf(TEXT("Invalid building dimensions or pose on module %s."), *Part.Id);
            return false;
        }
        Bounds += FBox(-HalfSize, HalfSize).TransformBy(FTransform(Pose.GetRotation(), Pose.GetLocation()));
    }
    const FVector Minimum((FMath::FloorToDouble((Bounds.Min.X + 0.1) / 100.0) - 1.0) * 100.0,
        (FMath::FloorToDouble((Bounds.Min.Y + 0.1) / 100.0) - 1.0) * 100.0, 0.0);
    const FVector Maximum((FMath::CeilToDouble((Bounds.Max.X - 0.1) / 100.0) + 1.0) * 100.0,
        (FMath::CeilToDouble((Bounds.Max.Y - 0.1) / 100.0) + 1.0) * 100.0, 0.0);
    const FVector Center = (Minimum + Maximum) * 0.5;
    const FVector HalfFootprint = (Maximum - Center).GetAbs();
    if (Bounds.Min.Z < -1.0 || FMath::Max(HalfFootprint.X, HalfFootprint.Y) > MaximumRadiusCm + 200.0)
    {
        Error = TEXT("Building extends below the floor or beyond the 128 m footprint radius.");
        return false;
    }
    Entry.FootprintCm = FBox(Minimum, Maximum);
    return true;
}
}

void FWorldBuildingLibrary::Load(const Build::FBuildLibrary& Workshop, const Design::FDesignCatalog& Catalog)
{
    Templates.Reset();
    Errors.Reset();
    constexpr auto Kind = Build::EBuildTargetKind::BuildingDesign;
    TArray<FString> Names;
    FString Error;
    if (!Workshop.List(Kind, Names, Error))
    {
        Errors.Add(MoveTemp(Error));
        return;
    }
    for (const FString& Name : Names)
    {
        const int64 Size = IFileManager::Get().FileSize(*Workshop.GetPath(Kind, Name));
        FWorldBuildingTemplate Entry;
        if (Size > MaximumFileBytes)
        {
            Errors.Add(FString::Printf(TEXT("%s: building exceeds 4 MB."), *Name));
        }
        else if (!Workshop.Load(Kind, Name, Catalog, Entry.Design, Error) || !PrepareTemplate(Entry, Catalog, Error))
        {
            Errors.Add(FString::Printf(TEXT("%s: %s"), *Name, *Error));
        }
        else
        {
            Templates.Add(MoveTemp(Entry));
        }
    }
}
}
