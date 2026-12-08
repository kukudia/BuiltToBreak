// Reads the original v1 catalog exclusively for the editor migration commandlet.
#include "LegacyPartCatalog.h"

#if WITH_EDITOR
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace BTB::Design
{
namespace
{
TSharedPtr<FJsonObject> ParseObject(const FString& Text)
{
    TSharedPtr<FJsonObject> Object;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Object);
    return Object;
}

bool ReadString(const FJsonObject& Object, const TCHAR* Key, FString& Result)
{
    const auto Value = Object.TryGetField(Key);
    return Value && Value->Type == EJson::String && Value->TryGetString(Result) && !Result.TrimStartAndEnd().IsEmpty();
}

bool ReadNumber(const FJsonObject& Object, const TCHAR* Key, double& Result)
{
    const auto Value = Object.TryGetField(Key);
    return Value && Value->Type == EJson::Number && Value->TryGetNumber(Result) && FMath::IsFinite(Result);
}

bool ReadVector(const FJsonObject& Object, const TCHAR* Key, FVector& Result)
{
    const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
    if (!Object.TryGetArrayField(Key, Values) || Values->Num() != 3)
    {
        return false;
    }
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        const auto& Value = (*Values)[Axis];
        if (Value->Type != EJson::Number || !Value->TryGetNumber(Result[Axis]) || !FMath::IsFinite(Result[Axis]))
        {
            return false;
        }
    }
    return true;
}

bool ReadConnection(const FJsonObject& Row, TOptional<FDesignConnectionDefinition>& Out)
{
    if (!Row.HasField(TEXT("connection")))
    {
        return true;
    }
    const TSharedPtr<FJsonObject>* Object = nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
    FDesignConnectionDefinition Definition;
    if (!Row.TryGetObjectField(TEXT("connection"), Object) || !*Object ||
        !ReadVector(**Object, TEXT("probeCenterCm"), Definition.ProbeCenterCm) ||
        !(*Object)->TryGetArrayField(TEXT("connectors"), Values))
    {
        return false;
    }
    for (const auto& Value : *Values)
    {
        const TSharedPtr<FJsonObject>* Point = nullptr;
        FDesignConnector Connector;
        if (!Value->TryGetObject(Point) || !*Point ||
            !ReadVector(**Point, TEXT("positionCm"), Connector.PositionCm) ||
            !ReadVector(**Point, TEXT("normal"), Connector.Normal) ||
            !FMath::IsNearlyEqual(Connector.Normal.SizeSquared(), 1.0, 0.001))
        {
            return false;
        }
        Connector.Normal.Normalize();
        Definition.Connectors.Add(Connector);
    }
    if ((*Object)->HasField(TEXT("autoOrient")) &&
        !(*Object)->TryGetBoolField(TEXT("autoOrient"), Definition.bAutoOrient))
    {
        return false;
    }
    Out.Emplace(MoveTemp(Definition));
    return true;
}

bool ReadPowerValue(const FJsonObject& Object, const TCHAR* Key, float& Result)
{
    double Value = 0;
    if (!ReadNumber(Object, Key, Value) || Value < 0)
    {
        return false;
    }
    Result = static_cast<float>(Value);
    return FMath::IsFinite(Result);
}

bool ReadPower(const FJsonObject& Row, TOptional<Power::FPowerPartDefinition>& Out)
{
    if (!Row.HasField(TEXT("power")))
    {
        return true;
    }
    const TSharedPtr<FJsonObject>* Object = nullptr;
    FString Role;
    Power::FPowerPartDefinition Definition;
    if (!Row.TryGetObjectField(TEXT("power"), Object) || !*Object || !ReadString(**Object, TEXT("role"), Role) ||
        !ReadVector(**Object, TEXT("offsetCm"), Definition.OffsetCm))
    {
        return false;
    }
    if (Role == TEXT("generator"))
    {
        Definition.Role = Power::EPowerRole::Generator;
        if (!ReadPowerValue(**Object, TEXT("outputPower"), Definition.OutputPower))
        {
            return false;
        }
    }
    else if (Role == TEXT("relay"))
    {
        Definition.Role = Power::EPowerRole::Relay;
        if (!ReadPowerValue(**Object, TEXT("powerRangeCm"), Definition.PowerRangeCm) ||
            !ReadPowerValue(**Object, TEXT("connectionRangeCm"), Definition.ConnectionRangeCm))
        {
            return false;
        }
    }
    else if (Role == TEXT("load"))
    {
        Definition.Role = Power::EPowerRole::Load;
        if (!ReadPowerValue(**Object, TEXT("minWorkingPower"), Definition.MinWorkingPower) ||
            !ReadPowerValue(**Object, TEXT("standardWorkingPower"), Definition.StandardWorkingPower))
        {
            return false;
        }
    }
    else
    {
        return false;
    }
    Out.Emplace(Definition);
    return true;
}

bool ReadCollision(const FJsonObject& Row, FDesignCollisionDefinition& Out)
{
    if (!Row.HasField(TEXT("collision")))
    {
        return true;
    }
    const TSharedPtr<FJsonObject>* Object = nullptr;
    FVector SizeCm = FVector::ZeroVector;
    double ThresholdCmPerSec = 0;
    double DamagePerJoule = 0;
    if (!Row.TryGetObjectField(TEXT("collision"), Object) || !*Object ||
        !ReadVector(**Object, TEXT("sizeCm"), SizeCm) || SizeCm.X <= 0 || SizeCm.Y <= 0 || SizeCm.Z <= 0 ||
        SizeCm.GetMax() > 1.0e5 ||
        !ReadNumber(**Object, TEXT("speedThresholdCmPerSec"), ThresholdCmPerSec) || ThresholdCmPerSec < 0 ||
        !ReadNumber(**Object, TEXT("damagePerJoule"), DamagePerJoule) || DamagePerJoule < 0)
    {
        return false;
    }
    Out.SizeCm = SizeCm;
    Out.SpeedThresholdCmPerSec = static_cast<float>(ThresholdCmPerSec);
    Out.DamagePerJoule = static_cast<float>(DamagePerJoule);
    return true;
}

bool ReadExplosion(const FJsonObject& Row, FDesignExplosionDefinition& Out)
{
    if (!Row.HasField(TEXT("explosion")))
    {
        return true;
    }
    const TSharedPtr<FJsonObject>* Object = nullptr;
    bool bEnabled = false;
    double ImpulseNs = 0.0;
    double TerrainEnergy = 0.0;
    double RadiusCm = 0.0;
    double Probability = 0.0;
    if (!Row.TryGetObjectField(TEXT("explosion"), Object) || !*Object ||
        !(*Object)->TryGetBoolField(TEXT("enabled"), bEnabled) ||
        !ReadNumber(**Object, TEXT("impulseNs"), ImpulseNs) || ImpulseNs < 0 || ImpulseNs > 1.0e9 ||
        !ReadNumber(**Object, TEXT("terrainEnergy"), TerrainEnergy) || TerrainEnergy < 0 || TerrainEnergy > 1.0e9 ||
        !ReadNumber(**Object, TEXT("radiusCm"), RadiusCm) || RadiusCm < 0 || RadiusCm > 1.0e5 ||
        !ReadNumber(**Object, TEXT("disconnectProbability"), Probability) || Probability < 0 || Probability > 1)
    {
        return false;
    }
    Out = {bEnabled, static_cast<float>(ImpulseNs), static_cast<float>(TerrainEnergy),
        static_cast<float>(RadiusCm), static_cast<float>(Probability)};
    return true;
}

bool ReadThrust(const FJsonObject& Row, TOptional<FDesignThrustDefinition>& Out)
{
    if (!Row.HasField(TEXT("thrust")))
    {
        return true;
    }
    const TSharedPtr<FJsonObject>* Object = nullptr;
    FString Kind;
    double MaxThrustN = 0;
    double MaxChangeNPerSec = 0;
    if (!Row.TryGetObjectField(TEXT("thrust"), Object) || !*Object ||
        !ReadString(**Object, TEXT("kind"), Kind) ||
        !ReadNumber(**Object, TEXT("maxThrustN"), MaxThrustN) || MaxThrustN <= 0 ||
        !ReadNumber(**Object, TEXT("maxThrustChangeRateNPerSec"), MaxChangeNPerSec) || MaxChangeNPerSec < 0)
    {
        return false;
    }
    FDesignThrustDefinition Definition;
    if (Kind == TEXT("hover"))
    {
        Definition.Kind = Flight::EThrusterKind::Hover;
    }
    else if (Kind == TEXT("main"))
    {
        Definition.Kind = Flight::EThrusterKind::Main;
    }
    else if (Kind == TEXT("universal"))
    {
        Definition.Kind = Flight::EThrusterKind::Universal;
    }
    else
    {
        return false;
    }
    Definition.MaxThrustN = static_cast<float>(MaxThrustN);
    Definition.MaxThrustChangeRateNPerSec = static_cast<float>(MaxChangeNPerSec);
    Out.Emplace(Definition);
    return true;
}

bool ReadHover(const FJsonObject& Row, TOptional<FDesignHoverDefinition>& Out)
{
    if (!Row.HasField(TEXT("hover")))
    {
        return true;
    }
    const TSharedPtr<FJsonObject>* Object = nullptr;
    double Values[10];
    const TCHAR* Fields[] = {TEXT("targetHeightCm"), TEXT("toleranceCm"), TEXT("heightI"), TEXT("heightD"),
        TEXT("gravityCompensation"), TEXT("tiltP"), TEXT("tiltD"), TEXT("maxTiltDeg"), TEXT("rotationSmoothing"),
        TEXT("headingResponse")};
    if (!Row.TryGetObjectField(TEXT("hover"), Object) || !*Object)
    {
        return false;
    }
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Fields); ++Index)
    {
        if (!ReadNumber(**Object, Fields[Index], Values[Index]))
        {
            return false;
        }
    }
    // Reject gains that would publish NaN forces or impossible tilt limits before the unit ever flies.
    if (Values[0] < 0 || Values[1] <= 0 || Values[2] < 0 || Values[3] < 0 || Values[4] < 0 || Values[5] < 0 ||
        Values[6] < 0 || Values[7] <= 0 || Values[7] > 90 || Values[8] < 0 || Values[9] < 0)
    {
        return false;
    }
    FDesignHoverDefinition Definition;
    Definition.TargetHeightCm = static_cast<float>(Values[0]);
    Definition.ToleranceCm = static_cast<float>(Values[1]);
    Definition.HeightI = static_cast<float>(Values[2]);
    Definition.HeightD = static_cast<float>(Values[3]);
    Definition.GravityCompensation = static_cast<float>(Values[4]);
    Definition.TiltP = static_cast<float>(Values[5]);
    Definition.TiltD = static_cast<float>(Values[6]);
    Definition.MaxTiltDeg = static_cast<float>(Values[7]);
    Definition.RotationSmoothing = static_cast<float>(Values[8]);
    Definition.HeadingResponse = static_cast<float>(Values[9]);
    Out.Emplace(Definition);
    return true;
}

bool IsGridDimension(double Value)
{
    return Value > 0 && Value <= MAX_int32 && FMath::FloorToDouble(Value) == Value;
}

bool ReadGridSize(const FJsonObject& Row, FIntVector& Out)
{
    const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
    if (!Row.TryGetArrayField(TEXT("gridSizeCells"), Values) || Values->Num() != 3)
    {
        return false;
    }
    int32 Cells[3];
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        double Value = 0;
        if ((*Values)[Axis]->Type != EJson::Number || !(*Values)[Axis]->TryGetNumber(Value) ||
            !IsGridDimension(Value) || Value > 64)
        {
            return false;
        }
        Cells[Axis] = static_cast<int32>(Value);
    }
    Out = FIntVector(Cells[0], Cells[1], Cells[2]);
    return true;
}

}

bool ReadLegacyPartCatalog(const FString& Path, FDesignCatalog& OutCatalog, FString& OutError)
{
    FString Text;
    const auto Root = FFileHelper::LoadFileToString(Text, *Path) ? ParseObject(Text) : nullptr;
    double Version = 0;
    const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
    if (!Root || !ReadNumber(*Root, TEXT("schemaVersion"), Version) || Version != 1 ||
        !Root->TryGetArrayField(TEXT("parts"), Rows) || Rows->IsEmpty())
    {
        OutError = FString::Printf(TEXT("Invalid v1 part catalog: %s"), *Path);
        return false;
    }

    FDesignCatalog Candidate;
    TSet<FString> Ids;
    TSet<FString> Paths;
    for (const auto& Value : *Rows)
    {
        const TSharedPtr<FJsonObject>* Row = nullptr;
        FDesignPartDefinition Part;
        FString Role;
        double MassKg = 0;
        double Durability = 0;
        FIntVector GridSizeCells = FIntVector::ZeroValue;
        if (!Value->TryGetObject(Row) || !*Row || !ReadString(**Row, TEXT("partId"), Part.Id) ||
            !ReadString(**Row, TEXT("resourcePath"), Part.UnityPath) || !ReadString(**Row, TEXT("role"), Role) ||
            (Role != TEXT("block") && Role != TEXT("turret") && Role != TEXT("cockpit") && Role != TEXT("hangar")) ||
            Ids.Contains(Part.Id) || Paths.Contains(Part.UnityPath) ||
            !ReadNumber(**Row, TEXT("massKg"), MassKg) || MassKg <= 0 || MassKg > 1.0e9 ||
            !ReadNumber(**Row, TEXT("durability"), Durability) || Durability <= 0 || Durability > 1.0e9 ||
            !ReadGridSize(**Row, GridSizeCells))
        {
            OutError = FString::Printf(TEXT("Invalid or duplicate catalog entry at index %d"), Candidate.Num());
            return false;
        }
        Part.MassKg = static_cast<float>(MassKg);
        Part.MaxDurability = static_cast<float>(Durability);
        Part.GridSizeCells = GridSizeCells;
        if (!ReadConnection(**Row, Part.Connection))
        {
            OutError = FString::Printf(TEXT("Invalid connection geometry for catalog part %s"), *Part.Id);
            return false;
        }
        if (!ReadPower(**Row, Part.Power))
        {
            OutError = FString::Printf(TEXT("Invalid power definition for catalog part %s"), *Part.Id);
            return false;
        }
        if (!ReadCollision(**Row, Part.Collision) || !ReadExplosion(**Row, Part.Explosion) ||
            !ReadThrust(**Row, Part.Thrust) || !ReadHover(**Row, Part.Hover))
        {
            OutError = FString::Printf(TEXT("Invalid physics or flight definition for catalog part %s"), *Part.Id);
            return false;
        }
        Part.bTurret = Role == TEXT("turret");
        Part.bCockpit = Role == TEXT("cockpit");
        Part.bHangar = Role == TEXT("hangar");
        Ids.Add(Part.Id);
        Paths.Add(Part.UnityPath);
        Candidate.Add(MoveTemp(Part));
    }
    OutCatalog = MoveTemp(Candidate);
    OutError.Reset();
    return true;
}

}
#endif
