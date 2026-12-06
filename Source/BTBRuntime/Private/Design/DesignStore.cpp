// Loads and saves exchange designs. Only validated documents replace the caller's current design.
#include "Design/DesignStore.h"
#include "Design/StructuralMaterials.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace BTB::Design
{
namespace
{
struct FExactStringKeys : BaseKeyFuncs<FString, FString>
{
    static const FString& GetSetKey(const FString& Key) { return Key; }
    static bool Matches(const FString& A, const FString& B) { return A.Equals(B, ESearchCase::CaseSensitive); }
    static uint32 GetKeyHash(const FString& Key) { return FCrc::StrCrc32(*Key); }
};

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

bool ReadTransform(const FJsonObject& Block, FTransform& Result)
{
    const TCHAR* Fields[] = {TEXT("z"), TEXT("x"), TEXT("y"), TEXT("posZ"), TEXT("posX"), TEXT("posY"),
        TEXT("rotZ"), TEXT("rotX"), TEXT("rotY"), TEXT("rotW")};
    double Values[UE_ARRAY_COUNT(Fields)];
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Fields); ++Index)
    {
        if (!ReadNumber(Block, Fields[Index], Values[Index]) || (Index < 3 && !IsGridDimension(Values[Index])))
        {
            return false;
        }
    }

    const FQuat Rotation(Values[6], Values[7], Values[8], Values[9]);
    const FVector PositionCm = 100.0 * FVector(Values[3], Values[4], Values[5]);
    if (PositionCm.ContainsNaN() || !FMath::IsNearlyEqual(Rotation.SizeSquared(), 1.0, 0.002))
    {
        return false;
    }
    // The cyclic permutation preserves handedness, so quaternion components can be reordered directly.
    Result = FTransform(Rotation.GetNormalized(), PositionCm, FVector(Values[0], Values[1], Values[2]));
    return true;
}

bool ResolvePart(FDesignPart& Part, const FDesignCatalog* Catalog, bool bLegacy, FString& Error)
{
    if (!Catalog)
    {
        return true;
    }

    FString ResourcePath = Part.ResourcePath;
    if (bLegacy && !ResourcePath.StartsWith(TEXT("Assets/Resources/"), ESearchCase::CaseSensitive))
    {
        // Unity saves Resources-relative aliases, whereas the catalog records prefab asset paths.
        ResourcePath = TEXT("Assets/Resources/") + ResourcePath;
        if (!ResourcePath.EndsWith(TEXT(".prefab"), ESearchCase::CaseSensitive))
        {
            ResourcePath += TEXT(".prefab");
        }
    }
    const FDesignPartDefinition* Definition = Catalog->FindByPredicate([&Part, &ResourcePath, bLegacy](const auto& Entry)
    {
        return bLegacy ? Entry.UnityPath.Equals(ResourcePath, ESearchCase::CaseSensitive)
                       : Entry.Id.Equals(Part.TypeId, ESearchCase::CaseSensitive);
    });
    if (!Definition || (!ResourcePath.IsEmpty() && !Definition->UnityPath.Equals(ResourcePath, ESearchCase::CaseSensitive)))
    {
        Error = FString::Printf(TEXT("Unknown or conflicting part on instance %s (partId=%s, resourcePath=%s)"),
            *Part.Id, *Part.TypeId, *Part.ResourcePath);
        return false;
    }
    if (!Part.MaterialId.IsEmpty() && !SupportsStructuralMaterial(*Definition))
    {
        Error = FString::Printf(TEXT("Structural material is unsupported on instance %s"), *Part.Id);
        return false;
    }
    Part.TypeId = Definition->Id;
    Part.ResourcePath = Definition->UnityPath;
    Part.bTurret = Definition->bTurret;
    return true;
}

bool Decode(const TSharedPtr<FJsonObject>& Root, const FDesignCatalog* Catalog,
    const FString& LegacyId, FDesignDocument& Out, FString& Error, bool bAllowEmpty = false,
    bool bAllowOutpost = true);

bool DecodeOutpost(const FJsonObject& Object, const FDesignCatalog& Catalog, FOutpostDefinition& Result, FString& Error)
{
    double RangeM = 0;
    const TArray<TSharedPtr<FJsonValue>>* Guards = nullptr;
    if (!ReadNumber(Object, TEXT("activationDistance"), RangeM) || RangeM < 20 || RangeM > 200 ||
        !Object.TryGetArrayField(TEXT("garrison"), Guards) || Guards->Num() < 1 || Guards->Num() > 8)
    {
        Error = TEXT("Outpost requires 1–8 defenders and an activation range of 20–200 m.");
        return false;
    }
    Result.ActivationDistanceCm = RangeM * 100.0;
    TSet<FString, FExactStringKeys> Ids;
    for (const auto& Value : *Guards)
    {
        FOutpostDefender Guard;
        const TSharedPtr<FJsonObject>* Row = nullptr;
        const TSharedPtr<FJsonObject>* Position = nullptr;
        const TSharedPtr<FJsonObject>* Blueprint = nullptr;
        const TArray<TSharedPtr<FJsonValue>>* Blocks = nullptr;
        FVector LocationM;
        if (!Value->TryGetObject(Row) || !*Row || !ReadString(**Row, TEXT("id"), Guard.Id) || Ids.Contains(Guard.Id) ||
            !(*Row)->TryGetObjectField(TEXT("position"), Position) || !*Position ||
            !ReadNumber(**Position, TEXT("x"), LocationM.Y) || !ReadNumber(**Position, TEXT("y"), LocationM.Z) ||
            !ReadNumber(**Position, TEXT("z"), LocationM.X) || LocationM.Z < 1 || LocationM.SizeSquared() > 128.0 * 128.0 ||
            !ReadNumber(**Row, TEXT("yaw"), Guard.YawDegrees) ||
            !(*Row)->TryGetObjectField(TEXT("blueprint"), Blueprint) || !*Blueprint ||
            !(*Blueprint)->TryGetArrayField(TEXT("blocks"), Blocks) || Blocks->Num() < 1 || Blocks->Num() > 256)
        {
            Error = TEXT("Invalid outpost defender identity, deployment point or module count.");
            return false;
        }
        (*Row)->TryGetStringField(TEXT("name"), Guard.Name);
        Guard.DeploymentCm = LocationM * 100.0;
        FDesignDocument Ship;
        if (!Decode(*Blueprint, &Catalog, Guard.Id, Ship, Error, false, false))
        {
            Error = FString::Printf(TEXT("Outpost defender %s: %s"), *Guard.Id, *Error);
            return false;
        }
        int32 Cockpits = 0;
        for (const auto& Part : Ship.Parts)
        {
            if (Part.LocalTransform.GetScale3D().GetMax() > 64)
            {
                Error = FString::Printf(TEXT("Outpost defender %s has a module larger than 64 cells."), *Guard.Id);
                return false;
            }
            const auto* Definition = Catalog.FindByPredicate([&Part](const auto& Entry) { return Entry.Id == Part.TypeId; });
            Cockpits += Definition && Definition->bCockpit ? 1 : 0;
        }
        if (Cockpits != 1)
        {
            Error = FString::Printf(TEXT("Outpost defender %s requires exactly one cockpit."), *Guard.Id);
            return false;
        }
        Guard.SourceFields = *Row;
        Guard.BlueprintSourceFields = *Blueprint;
        Guard.Parts = MoveTemp(Ship.Parts);
        Ids.Add(Guard.Id);
        Result.Defenders.Add(MoveTemp(Guard));
    }
    return true;
}

bool Decode(const TSharedPtr<FJsonObject>& Root, const FDesignCatalog* Catalog,
    const FString& LegacyId, FDesignDocument& Out, FString& Error, bool bAllowEmpty, bool bAllowOutpost)
{
    if (!Root)
    {
        Error = TEXT("Invalid design JSON");
        return false;
    }

    FDesignDocument Candidate;
    double Version = 0;
    const bool bLegacy = !Root->HasField(TEXT("schemaVersion"));
    const TArray<TSharedPtr<FJsonValue>>* Blocks = nullptr;
    if ((bLegacy && !Catalog) || (!bLegacy && (!ReadNumber(*Root, TEXT("schemaVersion"), Version) || Version != 1)) ||
        !Root->TryGetArrayField(TEXT("blocks"), Blocks) || (!bAllowEmpty && Blocks->IsEmpty()))
    {
        Error = TEXT("Expected a supported schema and a nonempty blocks array");
        return false;
    }
    if (!bLegacy && !ReadString(*Root, TEXT("designId"), Candidate.Id))
    {
        Error = TEXT("Missing designId");
        return false;
    }
    if (bLegacy)
    {
        Candidate.Id = LegacyId;
    }

    // An unset core is legal in workshop drafts. The deployment validator requires a resolvable ID.
    if (const auto Core = Root->TryGetField(TEXT("siegeCoreId")); Core && Core->Type != EJson::Null &&
        (Core->Type != EJson::String || !Core->TryGetString(Candidate.CorePartId)))
    {
        Error = TEXT("Invalid siege core ID");
        return false;
    }
    const TSharedPtr<FJsonObject>* Foundation = nullptr;
    if (Root->TryGetObjectField(TEXT("foundation"), Foundation) && *Foundation)
    {
        FDesignFoundation Footprint;
        // Keep incomplete legacy metadata editable. Deployment requires a complete typed footprint.
        if (ReadNumber(**Foundation, TEXT("width"), Footprint.WidthM) &&
            ReadNumber(**Foundation, TEXT("length"), Footprint.LengthM) &&
            ReadNumber(**Foundation, TEXT("offsetX"), Footprint.OffsetXM) &&
            ReadNumber(**Foundation, TEXT("offsetZ"), Footprint.OffsetZM))
        {
            Candidate.Foundation = Footprint;
        }
    }
    const TSharedPtr<FJsonObject>* Outpost = nullptr;
    if (Root->TryGetObjectField(TEXT("outpost"), Outpost) && *Outpost)
    {
        (*Outpost)->TryGetBoolField(TEXT("enabled"), Candidate.bOutpost);
        if (!bAllowOutpost)
        {
            Error = TEXT("Outpost defender designs cannot contain an outpost.");
            return false;
        }
        if (Catalog)
        {
            FOutpostDefinition Definition;
            FString OutpostError;
            if (DecodeOutpost(**Outpost, *Catalog, Definition, OutpostError))
            {
                Candidate.Outpost = MoveTemp(Definition);
            }
            else if (Candidate.bOutpost)
            {
                Error = MoveTemp(OutpostError);
                return false;
            }
        }
    }

    if (Catalog)
    {
        Candidate.SourceFields = Root;
    }
    Candidate.Parts.Reserve(Blocks->Num());
    TSet<FString, FExactStringKeys> InstanceIds;
    for (const auto& Value : *Blocks)
    {
        const TSharedPtr<FJsonObject>* Block = nullptr;
        FDesignPart Part;
        if (!Value->TryGetObject(Block) || !*Block || !ReadString(**Block, TEXT("id"), Part.Id) || InstanceIds.Contains(Part.Id))
        {
            Error = FString::Printf(TEXT("Invalid or duplicate instance at index %d (%s)"), Candidate.Parts.Num(), *Part.Id);
            return false;
        }
        const bool bHasAlias = (*Block)->HasField(TEXT("resourcePath"));
        if ((!bLegacy && !ReadString(**Block, TEXT("partId"), Part.TypeId)) ||
            ((bLegacy || bHasAlias) && !ReadString(**Block, TEXT("resourcePath"), Part.ResourcePath)) ||
            !ReadTransform(**Block, Part.LocalTransform))
        {
            Error = FString::Printf(TEXT("Invalid part data on instance %s"), *Part.Id);
            return false;
        }
        // Cargo is optional and Unity-authored. Opaque arrays (entries without a kind) are preserved verbatim
        // so legacy saves survive the v1 upgrade; a cargo-like array must be fully valid or the design is refused.
        if ((*Block)->HasField(TEXT("cargo")))
        {
            const TArray<TSharedPtr<FJsonValue>>* CargoValues = nullptr;
            bool bTypedCargo = false;
            if ((*Block)->TryGetArrayField(TEXT("cargo"), CargoValues) && CargoValues)
            {
                if (CargoValues->IsEmpty())
                {
                    // An explicitly empty array stays typed so a return that clears cargo writes [] instead of
                    // dropping the field (which would make a lost-run reset indistinguishable from legacy data).
                    Part.Cargo = TArray<Salvage::FCargoItem>();
                }
                for (const auto& Row : *CargoValues)
                {
                    const TSharedPtr<FJsonObject>* RowObject = nullptr;
                    if (Row->TryGetObject(RowObject) && *RowObject && (*RowObject)->HasField(TEXT("kind")))
                    {
                        bTypedCargo = true;
                        break;
                    }
                }
                TArray<Salvage::FCargoItem> CargoItems;
                FString CargoError;
                if (bTypedCargo)
                {
                    if (!Salvage::CargoArrayFromJson(*CargoValues, CargoItems, CargoError))
                    {
                        Error = FString::Printf(TEXT("Invalid cargo on instance %s: %s"), *Part.Id, *CargoError);
                        return false;
                    }
                    Part.Cargo = MoveTemp(CargoItems);
                }
            }
        }
        const auto Material = (*Block)->TryGetField(TEXT("materialId"));
        if (Material && !Material->IsNull() && (!Material->TryGetString(Part.MaterialId) ||
            (!Part.MaterialId.IsEmpty() && !FindStructuralMaterial(Part.MaterialId))))
        {
            Error = FString::Printf(TEXT("Invalid structural material on instance %s"), *Part.Id);
            return false;
        }
        if (!ResolvePart(Part, Catalog, bLegacy, Error))
        {
            return false;
        }
        const auto Entrance = (*Block)->TryGetField(TEXT("hangarEntrance"));
        if (Entrance)
        {
            double EntranceCode = 0;
            if (!ReadNumber(**Block, TEXT("hangarEntrance"), EntranceCode) || (EntranceCode != 0 && EntranceCode != 1))
            {
                Error = FString::Printf(TEXT("Invalid hangar entrance on instance %s"), *Part.Id);
                return false;
            }
            Part.HangarEntrance = static_cast<Siege::EHangarEntrance>(static_cast<uint8>(EntranceCode));
        }
        if (Catalog)
        {
            Part.SourceFields = *Block;
        }
        InstanceIds.Add(Part.Id);
        Candidate.Parts.Add(MoveTemp(Part));
    }

    Out = MoveTemp(Candidate);
    Error.Reset();
    return true;
}

TSharedRef<FJsonObject> CopyFields(const TSharedPtr<const FJsonObject>& Original)
{
    auto Result = MakeShared<FJsonObject>();
    if (Original)
    {
        Result->Values = Original->Values;
    }
    return Result;
}

TSharedRef<FJsonObject> Encode(const FDesignDocument& Design)
{
    auto Root = CopyFields(Design.SourceFields);
    Root->SetNumberField(TEXT("schemaVersion"), 1);
    Root->SetStringField(TEXT("designId"), Design.Id);
    if (Design.Outpost.IsSet() || Design.bOutpost)
    {
        const TSharedPtr<FJsonObject>* Previous = nullptr;
        Root->TryGetObjectField(TEXT("outpost"), Previous);
        auto Outpost = CopyFields(Previous ? *Previous : nullptr);
        Outpost->SetBoolField(TEXT("enabled"), Design.bOutpost);
        if (Design.Outpost.IsSet())
        {
            Outpost->SetNumberField(TEXT("activationDistance"), Design.Outpost->ActivationDistanceCm / 100.0);
            TArray<TSharedPtr<FJsonValue>> Guards;
            for (const FOutpostDefender& Guard : Design.Outpost->Defenders)
            {
                auto Row = CopyFields(Guard.SourceFields);
                Row->SetStringField(TEXT("id"), Guard.Id);
                Row->SetStringField(TEXT("name"), Guard.Name);
                auto Position = MakeShared<FJsonObject>();
                Position->SetNumberField(TEXT("x"), Guard.DeploymentCm.Y / 100.0);
                Position->SetNumberField(TEXT("y"), Guard.DeploymentCm.Z / 100.0);
                Position->SetNumberField(TEXT("z"), Guard.DeploymentCm.X / 100.0);
                Row->SetObjectField(TEXT("position"), Position);
                Row->SetNumberField(TEXT("yaw"), Guard.YawDegrees);
                FDesignDocument Ship;
                Ship.Id = Guard.Id;
                Ship.Parts = Guard.Parts;
                Ship.SourceFields = Guard.BlueprintSourceFields;
                Row->SetObjectField(TEXT("blueprint"), Encode(Ship));
                Guards.Add(MakeShared<FJsonValueObject>(Row));
            }
            Outpost->SetArrayField(TEXT("garrison"), MoveTemp(Guards));
        }
        Root->SetObjectField(TEXT("outpost"), Outpost);
    }
    if (!Design.CorePartId.IsEmpty())
    {
        Root->SetStringField(TEXT("siegeCoreId"), Design.CorePartId);
    }
    else
    {
        Root->RemoveField(TEXT("siegeCoreId"));
    }
    if (Design.Foundation.IsSet())
    {
        const FDesignFoundation& Footprint = Design.Foundation.GetValue();
        auto Foundation = MakeShared<FJsonObject>();
        const TSharedPtr<FJsonObject>* Previous = nullptr;
        if (Root->TryGetObjectField(TEXT("foundation"), Previous) && *Previous)
        {
            Foundation->Values = (*Previous)->Values;
        }
        Foundation->SetNumberField(TEXT("width"), Footprint.WidthM);
        Foundation->SetNumberField(TEXT("length"), Footprint.LengthM);
        Foundation->SetNumberField(TEXT("offsetX"), Footprint.OffsetXM);
        Foundation->SetNumberField(TEXT("offsetZ"), Footprint.OffsetZM);
        Root->SetObjectField(TEXT("foundation"), Foundation);
    }
    TArray<TSharedPtr<FJsonValue>> Blocks;
    Blocks.Reserve(Design.Parts.Num());
    for (const FDesignPart& Part : Design.Parts)
    {
        auto Block = CopyFields(Part.SourceFields);
        Block->SetStringField(TEXT("id"), Part.Id);
        Block->SetStringField(TEXT("partId"), Part.TypeId);
        if (!Part.MaterialId.IsEmpty())
        {
            Block->SetStringField(TEXT("materialId"), Part.MaterialId);
        }
        else
        {
            Block->RemoveField(TEXT("materialId"));
        }
        if (Part.ResourcePath.IsEmpty())
        {
            Block->RemoveField(TEXT("resourcePath"));
        }
        else
        {
            Block->SetStringField(TEXT("resourcePath"), Part.ResourcePath);
        }

        const FVector Size = Part.LocalTransform.GetScale3D();
        const FVector PositionM = Part.LocalTransform.GetLocation() / 100.0;
        const FQuat Rotation = Part.LocalTransform.GetRotation();
        Block->SetNumberField(TEXT("x"), Size.Y);
        Block->SetNumberField(TEXT("y"), Size.Z);
        Block->SetNumberField(TEXT("z"), Size.X);
        Block->SetNumberField(TEXT("posX"), PositionM.Y);
        Block->SetNumberField(TEXT("posY"), PositionM.Z);
        Block->SetNumberField(TEXT("posZ"), PositionM.X);
        Block->SetNumberField(TEXT("rotX"), Rotation.Y);
        Block->SetNumberField(TEXT("rotY"), Rotation.Z);
        Block->SetNumberField(TEXT("rotZ"), Rotation.X);
        Block->SetNumberField(TEXT("rotW"), Rotation.W);
        if (Part.Cargo.IsSet())
        {
            Block->SetArrayField(TEXT("cargo"), Salvage::CargoArrayToJson(Part.Cargo.GetValue()));
        }
        if (Part.HangarEntrance.IsSet())
        {
            Block->SetNumberField(TEXT("hangarEntrance"), static_cast<int32>(Part.HangarEntrance.GetValue()));
        }
        Blocks.Add(MakeShared<FJsonValueObject>(Block));
    }
    Root->SetArrayField(TEXT("blocks"), MoveTemp(Blocks));
    return Root;
}

bool PublishFile(const FString& Path, const FString& Text)
{
    const FString Destination = FPaths::ConvertRelativePathToFull(Path);
    const FString Temp = Destination + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
    auto& Files = IFileManager::Get();
    if (!Files.MakeDirectory(*FPaths::GetPath(Destination), true))
    {
        return false;
    }
    if (FFileHelper::SaveStringToFile(Text, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
#if PLATFORM_WINDOWS
        // IFileManager::Move deletes an existing destination before moving. Replace within the same directory instead.
        if (::MoveFileExW(*Temp, *Destination, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
#else
        if (Files.Move(*Destination, *Temp, false, false, false, true))
#endif
        {
            return true;
        }
    }
    Files.Delete(*Temp, false, false, true);
    return false;
}
}

bool FDesignStore::LoadCatalog(const FString& Path, FDesignCatalog& OutCatalog, FString& OutError)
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
    TSet<FString, FExactStringKeys> Ids;
    TSet<FString, FExactStringKeys> Paths;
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

bool FDesignStore::Load(const FString& Path, const FDesignCatalog& Catalog, FDesignDocument& InOutDesign,
    FString& OutError, bool bAllowEmpty)
{
    FString Source;
    if (!FFileHelper::LoadFileToString(Source, *Path))
    {
        OutError = FString::Printf(TEXT("Cannot read design: %s"), *Path);
        return false;
    }
    FString LegacyId = FPaths::GetBaseFilename(Path);
    LegacyId.RemoveFromEnd(TEXT(".design"));
    return Decode(ParseObject(Source), &Catalog, LegacyId, InOutDesign, OutError, bAllowEmpty);
}

bool FDesignStore::Save(const FString& Path, const FDesignCatalog& Catalog, const FDesignDocument& Design,
    FString& OutError, bool bAllowEmpty)
{
    const auto Root = Encode(Design);
    FDesignDocument Validated;
    if (!Decode(Root, &Catalog, FString(), Validated, OutError, bAllowEmpty))
    {
        return false;
    }
    // Disabled legacy metadata is allowed to remain opaque. Fresh edits still have to validate
    // while disabled, so enabling a saved garrison never reveals an invalid deployment.
    if (Design.Outpost.IsSet() &&
        (!Design.Outpost->Defenders.IsEmpty() || Design.bOutpost) && !Validated.Outpost.IsSet())
    {
        FOutpostDefinition Unused;
        return DecodeOutpost(*Root->GetObjectField(TEXT("outpost")), Catalog, Unused, OutError);
    }
    // Re-encode the validated data to write canonical paths in the building and every embedded ship.
    FString Text;
    if (!FJsonSerializer::Serialize(Encode(Validated), TJsonWriterFactory<>::Create(&Text)) ||
        !PublishFile(Path, Text))
    {
        OutError = FString::Printf(TEXT("Cannot save design: %s"), *Path);
        return false;
    }
    return true;
}

bool FDesignStore::DecodeFixture(const FString& Json, FDesignDocument& OutDesign, FString& OutError)
{
    return Decode(ParseObject(Json), nullptr, FString(), OutDesign, OutError);
}
}
