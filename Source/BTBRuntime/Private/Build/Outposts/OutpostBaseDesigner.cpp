// Builds an editable platform around a saved enemy design, with the deployment in the same local frame.
#include "Build/BuildWorkshop.h"

namespace BTB::Build
{
namespace
{
constexpr int32 CentimetersPerMeter = 100;
constexpr int32 TileWidthM = 4;
constexpr int32 TileLengthM = 2;
constexpr int32 MaximumFoundationSizeM = 64;
constexpr double ServiceClearanceM = 8.0;

FBox PartBounds(const Design::FDesignPart& Part)
{
    const FTransform& Transform = Part.LocalTransform;
    const FVector Half = Transform.GetScale3D() * (CentimetersPerMeter * 0.5);
    return FBox(-Half, Half).TransformBy(FTransform(Transform.GetRotation(), Transform.GetLocation()));
}

const Design::FDesignPartDefinition* FindPrefab(const Design::FDesignCatalog& Catalog, const TCHAR* Resource)
{
    const FString Path = FString(TEXT("Assets/Resources/")) + Resource + TEXT(".prefab");
    return Catalog.FindByPredicate([&Path](const auto& Part) { return Part.UnityPath == Path; });
}

Design::FDesignPart& AddPart(Design::FDesignDocument& Base, const Design::FDesignPartDefinition& Definition,
    double ForwardM, double RightM, double UpM)
{
    auto& Part = Base.Parts.AddDefaulted_GetRef();
    Part.Id = FString::Printf(TEXT("base-%d"), Base.Parts.Num() - 1);
    Part.TypeId = Definition.Id;
    Part.LocalTransform = FTransform(FQuat::Identity,
        CentimetersPerMeter * FVector(ForwardM, RightM, UpM), FVector(Definition.GridSizeCells));
    return Part;
}
}

bool FBuildWorkshop::GenerateOutpostForEnemy(const FString& EnemyName, FString& OutError)
{
    constexpr auto Kind = EBuildTargetKind::BuildingDesign;
    if (GetTargetKind() != Kind || EnemyName.IsEmpty())
    {
        OutError = TEXT("Select an enemy design in the Building Designs panel.");
        return false;
    }
    Design::FDesignDocument Enemy;
    if (!LoadOutpostEnemy(EnemyName, Enemy, OutError))
    {
        return false;
    }
    int32 Cockpits = 0;
    FBox Bounds(ForceInit);
    TArray<FBox> EnemyParts;
    EnemyParts.Reserve(Enemy.Parts.Num());
    for (const auto& Part : Enemy.Parts)
    {
        const auto* Definition = FindPart(Part.TypeId);
        Cockpits += Definition && Definition->bCockpit ? 1 : 0;
        Bounds += EnemyParts.Add_GetRef(PartBounds(Part));
    }
    if (Cockpits != 1)
    {
        OutError = TEXT("The enemy design needs exactly one cockpit.");
        return false;
    }
    const FVector SizeM = Bounds.GetSize() / CentimetersPerMeter;
    if (SizeM.X + ServiceClearanceM > MaximumFoundationSizeM ||
        SizeM.Y + ServiceClearanceM > MaximumFoundationSizeM)
    {
        OutError = TEXT("Enemy plus service clearance exceeds the 64 m building limit.");
        return false;
    }
    const int32 WidthM = FMath::CeilToInt((SizeM.Y + ServiceClearanceM) / TileWidthM) * TileWidthM;
    const int32 LengthM = FMath::CeilToInt((SizeM.X + ServiceClearanceM) / TileLengthM) * TileLengthM;
    const auto* Tile = FindPrefab(Catalog, TEXT("Blocks/2x1x1"));
    const auto* Bollard = FindPrefab(Catalog, TEXT("Blocks/1x1x1"));
    const auto* Generator = FindPrefab(Catalog, TEXT("Blocks/PowerGeneratingUnit"));
    const auto* Relay = FindPrefab(Catalog, TEXT("Blocks/PowerTransmissionDevice"));
    const auto* CoinHold = FindPrefab(Catalog, TEXT("Blocks/CoinHold"));
    const auto* TechHold = FindPrefab(Catalog, TEXT("Blocks/TechnologyHold"));
    if (!Tile || !Bollard || !Generator || !Relay || !CoinHold || !TechHold)
    {
        OutError = TEXT("The catalog is missing a required outpost platform part.");
        return false;
    }

    const double SpineRightM = WidthM * 0.5 - 2.0;
    const FVector Deployment = FVector(LengthM * 0.5 - 2.0, SpineRightM, 1.15) * CentimetersPerMeter -
        FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z);
    for (FBox& EnemyPart : EnemyParts)
    {
        EnemyPart = EnemyPart.ShiftBy(Deployment);
    }
    Design::FDesignDocument Base;
    Base.Foundation = Design::FDesignFoundation{double(WidthM), double(LengthM)};
    TArray<FIntPoint> Tiles;
    TSet<FIntPoint> Occupied;
    for (int32 X = 0; X < LengthM; X += TileLengthM)
    {
        for (int32 Y = 0; Y < WidthM; Y += TileWidthM)
        {
            // The end rows and centre spine stay connected even for a narrow or split silhouette.
            const double ForwardM = X - 1.0;
            const bool bServiceOrSpine = X == 0 || X == LengthM - TileLengthM ||
                FMath::Abs(Y - SpineRightM) <= 2.0;
            const bool bUnderEnemy = EnemyParts.ContainsByPredicate([ForwardM, Y](const FBox& Part)
            {
                // Half the tile dimensions plus 2 m of working room around each module.
                return (ForwardM + 3.0) * CentimetersPerMeter >= Part.Min.X &&
                    (ForwardM - 3.0) * CentimetersPerMeter <= Part.Max.X &&
                    (Y + 4.0) * CentimetersPerMeter >= Part.Min.Y &&
                    (Y - 4.0) * CentimetersPerMeter <= Part.Max.Y;
            });
            if (bServiceOrSpine || bUnderEnemy)
            {
                // Preserve the 4 x 2 service footprint using two rows of two transverse bricks.
                for (double Offset : {-0.5, 0.5})
                {
                    AddPart(Base, *Tile, ForwardM + Offset, Y - 1.0, 0.5);
                    AddPart(Base, *Tile, ForwardM + Offset, Y + 1.0, 0.5);
                }
                Occupied.Add(Tiles.Add_GetRef(FIntPoint(X, Y)));
            }
        }
    }
    for (const FIntPoint& Cell : Tiles)
    {
        for (int32 Side : {-1, 1})
        {
            if (!Occupied.Contains(Cell + FIntPoint(0, Side * TileWidthM)))
            {
                AddPart(Base, *Bollard, Cell.X - 1.5, Cell.Y + Side * 1.5, 1.5);
            }
        }
    }
    AddPart(Base, *Generator, -1.0, 0.0, 2.0);
    AddPart(Base, *Relay, -1.5, 3.5, 1.5);
    AddPart(Base, *CoinHold, -1.5, WidthM - 4.5, 1.5).Cargo =
        TArray<Salvage::FCargoItem>{{Salvage::ECargoKind::Coins, FString(), 100}};
    AddPart(Base, *TechHold, -1.5, WidthM - 5.5, 1.5).Cargo =
        TArray<Salvage::FCargoItem>{{Salvage::ECargoKind::Technology, FString(), 20}};

    Base.bOutpost = true;
    auto& Guard = Base.Outpost.Emplace().Defenders.AddDefaulted_GetRef();
    Guard.Id = TEXT("resident-0");
    Guard.Name = EnemyName;
    Guard.DeploymentCm = Deployment;
    Guard.Parts = MoveTemp(Enemy.Parts);

    FString Name;
    FBuildSession Candidate(Catalog, GridSizeCm);
    return FindAvailableOutpostName(EnemyName + TEXT(" Outpost"), Name, OutError) &&
        Candidate.ImportDesign(Base, OutError) &&
        Library.Save(Kind, Name, Catalog, Base, OutError) &&
        SwitchTarget(Kind, Name, OutError);
}
}
