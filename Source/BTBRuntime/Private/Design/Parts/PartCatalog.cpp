// Resolves and validates an entire snapshot before exposing it to gameplay.
#include "Design/Parts/PartCatalog.h"

#include "Design/Parts/PartCatalogAsset.h"

namespace BTB::Design
{
namespace
{
bool InRange(float Value, float Min = 0.0f, float Max = MAX_flt)
{
    return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
}

bool ValidatePart(const UBTBPartAsset& Part, const FBTBPartStatsRow& Row, FString& Reason)
{
    if (!StaticEnum<EBTBPartRole>()->IsValidEnumValue(static_cast<int64>(Part.Role)) ||
        Row.SortOrder < 0 || !InRange(Row.MassKg, UE_SMALL_NUMBER, 1.0e9f) ||
        !InRange(Row.MaxDurability, UE_SMALL_NUMBER, 1.0e9f) ||
        Row.GridSizeCells.GetMin() < 1 || Row.GridSizeCells.GetMax() > 64 ||
        Row.CollisionSizeCm.ContainsNaN() || Row.CollisionSizeCm.GetMin() <= 0 ||
        Row.CollisionSizeCm.GetMax() > 1.0e5 || !InRange(Row.CollisionSpeedThresholdCmPerSec) ||
        !InRange(Row.CollisionDamagePerJoule))
    {
        Reason = TEXT("invalid role, order, mass, durability, grid size or collision");
        return false;
    }
    if (Part.bHasConnections)
    {
        if (Part.Connection.ProbeCenterCm.ContainsNaN())
        {
            Reason = TEXT("invalid connection probe center");
            return false;
        }
        for (const FDesignConnector& Point : Part.Connection.Connectors)
        {
            if (Point.PositionCm.ContainsNaN() || Point.Normal.ContainsNaN() ||
                !FMath::IsNearlyEqual(Point.Normal.SizeSquared(), 1.0, 0.001))
            {
                Reason = TEXT("connection points need finite positions and unit normals");
                return false;
            }
        }
    }
    if (Part.bHasPower)
    {
        const auto& Power = Part.Power;
        if (Power.OffsetCm.ContainsNaN() || Power.Role == EBTBPartPowerRole::None ||
            !StaticEnum<EBTBPartPowerRole>()->IsValidEnumValue(static_cast<int64>(Power.Role)) ||
            !InRange(Power.OutputPower) || !InRange(Power.PowerRangeCm) || !InRange(Power.ConnectionRangeCm) ||
            !InRange(Power.MinWorkingPower) || !InRange(Power.StandardWorkingPower) ||
            Power.MinWorkingPower > Power.StandardWorkingPower)
        {
            Reason = TEXT("invalid power role, offset or value");
            return false;
        }
    }
    if (Part.bHasThrust && (!StaticEnum<EBTBPartThrustKind>()->IsValidEnumValue(static_cast<int64>(Part.Thrust.Kind)) ||
        !InRange(Part.Thrust.MaxThrustN, UE_SMALL_NUMBER) || !InRange(Part.Thrust.MaxThrustChangeRateNPerSec)))
    {
        Reason = TEXT("invalid thrust kind or limit");
        return false;
    }
    if (Part.bHasHoverController)
    {
        const auto& Hover = Part.HoverController;
        if (!InRange(Hover.TargetHeightCm) || !InRange(Hover.ToleranceCm, UE_SMALL_NUMBER) ||
            !InRange(Hover.HeightI) || !InRange(Hover.HeightD) || !InRange(Hover.GravityCompensation) ||
            !InRange(Hover.TiltP) || !InRange(Hover.TiltD) || !InRange(Hover.MaxTiltDeg, UE_SMALL_NUMBER, 90.0f) ||
            !InRange(Hover.RotationSmoothing) || !InRange(Hover.HeadingResponse))
        {
            Reason = TEXT("invalid hover controller gains or limits");
            return false;
        }
    }
    if (Part.bHasWing)
    {
        const auto& Wing = Part.Wing;
        if (!InRange(Wing.AreaM2, UE_SMALL_NUMBER, 1000.0f) ||
            !InRange(Wing.LiftSlopePerRadian, 0.01f, 10.0f) || !InRange(Wing.IncidenceDegrees, -10.0f, 20.0f) ||
            !InRange(Wing.MaximumLiftCoefficient, UE_SMALL_NUMBER, 2.0f) ||
            !InRange(Wing.DragCoefficient, 0.0f, 1.0f) ||
            !InRange(Wing.StallAngleDegrees, 1.0f, 60.0f) ||
            !InRange(Wing.MaximumDeflectionDegrees, 0.0f, 45.0f))
        {
            Reason = TEXT("invalid flight surface tuning");
            return false;
        }
    }
    if (Part.bHasWingController)
    {
        if (!InRange(Part.WingController.SurfaceResponseDegreesPerSecond, 1.0f, 180.0f) ||
            Part.bHasWing || !Part.bHasPower || Part.Power.StandardWorkingPower <= 0 || Part.Power.Role != EBTBPartPowerRole::Load)
        {
            Reason = TEXT("wing surface controller needs a load power role and valid response");
            return false;
        }
    }
    const auto& Explosion = Part.Explosion;
    if (!InRange(Explosion.ImpulseNs, 0, 1.0e9f) || !InRange(Explosion.TerrainEnergy, 0, 1.0e9f) ||
        !InRange(Explosion.RadiusCm, 0, 1.0e5f) || !InRange(Explosion.DisconnectProbability, 0, 1))
    {
        Reason = TEXT("invalid explosion values");
        return false;
    }
    return true;
}
}

bool ResolvePartCatalog(const UDataTable& Table, FDesignCatalog& OutCatalog, FString& OutError)
{
    if (Table.GetRowStruct() != FBTBPartStatsRow::StaticStruct() || Table.GetRowMap().IsEmpty())
    {
        OutError = FString::Printf(TEXT("%s needs at least one BTB Part Stats row"), *Table.GetPathName());
        return false;
    }

    TArray<FName> Names = Table.GetRowNames();
    Names.Sort([&Table](FName A, FName B)
    {
        const int32 Left = Table.FindRow<FBTBPartStatsRow>(A, TEXT("Part catalog"))->SortOrder;
        const int32 Right = Table.FindRow<FBTBPartStatsRow>(B, TEXT("Part catalog"))->SortOrder;
        return Left == Right ? A.LexicalLess(B) : Left < Right;
    });

    FDesignCatalog Candidate;
    Candidate.Reserve(Names.Num());
    TSet<FString> PartIds;
    TSet<FString> LegacyPaths;
    for (FName Name : Names)
    {
        const auto& Row = *Table.FindRow<FBTBPartStatsRow>(Name, TEXT("Part catalog"));
        const UBTBPartAsset* Part = Row.Part;
        FString Reason;
        if (!Part || Part->PartId.TrimStartAndEnd().IsEmpty() || Part->PartId != Part->PartId.TrimStartAndEnd() ||
            PartIds.Contains(Part->PartId) || (!Part->LegacyPrefabPath.IsEmpty() &&
                (Part->LegacyPrefabPath != Part->LegacyPrefabPath.TrimStartAndEnd() || LegacyPaths.Contains(Part->LegacyPrefabPath))))
        {
            Reason = TEXT("missing part asset, blank/duplicate ID or invalid/duplicate legacy path");
        }
        else
        {
            ValidatePart(*Part, Row, Reason);
        }
        if (!Reason.IsEmpty())
        {
            OutError = FString::Printf(TEXT("%s row %s: %s"), *Table.GetPathName(), *Name.ToString(), *Reason);
            return false;
        }

        PartIds.Add(Part->PartId);
        if (!Part->LegacyPrefabPath.IsEmpty())
        {
            LegacyPaths.Add(Part->LegacyPrefabPath);
        }
        auto& Definition = Candidate.AddDefaulted_GetRef();
        Definition.Id = Part->PartId;
        Definition.UnityPath = Part->LegacyPrefabPath;
        Definition.bTurret = Part->Role == EBTBPartRole::Turret;
        Definition.bCockpit = Part->Role == EBTBPartRole::Cockpit;
        Definition.bHangar = Part->Role == EBTBPartRole::Hangar;
        Definition.bBaseCore = Part->Role == EBTBPartRole::BaseCore;
        Definition.MassKg = Row.MassKg;
        Definition.MaxDurability = Row.MaxDurability;
        Definition.GridSizeCells = Row.GridSizeCells;
        Definition.Collision = {Row.CollisionSizeCm, Row.CollisionSpeedThresholdCmPerSec, Row.CollisionDamagePerJoule};
        Definition.Explosion = Part->Explosion;
        Definition.Mesh = Part->Mesh;
        Definition.ArticulatedMesh = Part->ArticulatedMesh;
        Definition.Icon = Part->Icon;
        if (Part->bHasConnections)
        {
            Definition.Connection = Part->Connection;
            // Keep disabled points editable on the asset, but exclude them from all resolved graphs.
            Definition.Connection->Connectors.RemoveAll([](const FDesignConnector& Point)
            {
                return !Point.bCanConnect;
            });
            for (auto& Connector : Definition.Connection->Connectors)
            {
                Connector.Normal.Normalize();
            }
        }
        if (Part->bHasPower)
        {
            Definition.Power = Part->Power;
        }
        if (Part->bHasThrust)
        {
            Definition.Thrust = Part->Thrust;
            if (Part->Thrust.FullThrustSeconds > UE_SMALL_NUMBER)
            {
                Definition.Thrust->MaxThrustChangeRateNPerSec =
                    Part->Thrust.MaxThrustN / Part->Thrust.FullThrustSeconds;
            }
        }
        if (Part->bHasHoverController)
        {
            Definition.Hover = Part->HoverController;
        }
        if (Part->bHasWing)
        {
            Definition.Wing = Part->Wing;
        }
        if (Part->bHasWingController)
        {
            Definition.WingController = Part->WingController;
        }
    }

    OutCatalog = MoveTemp(Candidate);
    OutError.Reset();
    return true;
}

bool LoadPartCatalog(FDesignCatalog& OutCatalog, FString& OutError)
{
    const auto* Table = LoadObject<UDataTable>(nullptr, PartStatsPath);
    if (!Table)
    {
        OutError = FString::Printf(TEXT("Missing part DataTable: %s"), PartStatsPath);
        return false;
    }
    return ResolvePartCatalog(*Table, OutCatalog, OutError);
}
}
