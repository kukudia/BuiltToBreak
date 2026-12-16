// Local, unattended entry for the shared generator. Reports never modify the Design schema.
#include "BTBGenerateDesignCommandlet.h"

#include "Build/BuildLibrary.h"
#include "Design/Parts/PartCatalog.h"
#include "DesignGeneration/VehicleGenerator.h"
#include "Dom/JsonObject.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogBTBDesignGeneration, Log, All);

UBTBGenerateDesignCommandlet::UBTBGenerateDesignCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBGenerateDesignCommandlet::Main(const FString& Params)
{
    using namespace BTB;
    DesignGeneration::FVehicleRequest Request;
    DesignGeneration::FGenerationReport Report;
    FString Kind = TEXT("Vehicle"), Class = TEXT("Medium"), Name, Output, Error, Seed, Turrets;
    FParse::Value(*Params, TEXT("Kind="), Kind);
    FParse::Value(*Params, TEXT("Class="), Class);
    FParse::Value(*Params, TEXT("Name="), Name);
    FParse::Value(*Params, TEXT("Output="), Output);
    Name.TrimStartAndEndInline();

    const bool bSeed = FParse::Value(*Params, TEXT("Seed="), Seed) && DesignGeneration::ParseGenerationInteger(Seed, Request.Seed);
    const bool bTurrets = FParse::Value(*Params, TEXT("TurretCount="), Turrets) && DesignGeneration::ParseGenerationInteger(Turrets, Request.TurretCount);
    bool bSuccess = false;
    if (!Kind.Equals(TEXT("Vehicle"), ESearchCase::IgnoreCase) || !DesignGeneration::ParseVehicleClass(Class, Request.Class) ||
        !bSeed || !bTurrets || Output.IsEmpty() || !Build::FBuildLibrary::IsValidName(Name, Error))
    {
        Report.Code = TEXT("invalid_request");
        Report.Detail = Error.IsEmpty() ? TEXT("Use -Kind=Vehicle -Class=<Light|Medium|Heavy> -Seed=<int32> -TurretCount=<0..4> -Name=<name> -Output=<path>.") : Error;
    }
    else
    {
        Design::FDesignCatalog Catalog;
        if (!Design::LoadPartCatalog(Catalog, Error))
        {
            Report.Code = TEXT("catalog_load_failed");
            Report.Detail = Error;
        }
        else
        {
            auto Result = DesignGeneration::GenerateVehicle(Request, Catalog);
            Report = MoveTemp(Result.Report);
            if (Result.Design.IsSet())
            {
                Result.Design->Id = Name;
                const FString Destination = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Output);
                bSuccess = Design::FDesignStore::SaveNew(Destination, Catalog, *Result.Design, Error);
                if (!bSuccess)
                {
                    Report.Code = TEXT("publish_failed");
                    Report.Detail = Error;
                }
            }
        }
    }

    auto Json = MakeShared<FJsonObject>();
    auto Input = MakeShared<FJsonObject>();
    Input->SetStringField(TEXT("kind"), Kind);
    Input->SetStringField(TEXT("class"), Class);
    Input->SetStringField(TEXT("name"), Name);
    if (bSeed) { Input->SetNumberField(TEXT("seed"), Request.Seed); }
    else { Input->SetStringField(TEXT("seedInput"), Seed); }
    if (bTurrets) { Input->SetNumberField(TEXT("turretCount"), Request.TurretCount); }
    else { Input->SetStringField(TEXT("turretCountInput"), Turrets); }
    Json->SetObjectField(TEXT("request"), Input);
    Json->SetBoolField(TEXT("success"), bSuccess);
    Json->SetStringField(TEXT("code"), Report.Code);
    Json->SetStringField(TEXT("detail"), Report.Detail);
    Json->SetNumberField(TEXT("reportVersion"), DesignGeneration::ReportVersion);
    Json->SetNumberField(TEXT("generatorVersion"), DesignGeneration::GeneratorVersion);
    Json->SetStringField(TEXT("catalogFingerprint"), Report.CatalogFingerprint);
    Json->SetNumberField(TEXT("attempts"), Report.Attempts);
    Json->SetNumberField(TEXT("partCount"), Report.PartCount);
    Json->SetNumberField(TEXT("turretCount"), Report.TurretCount);
    Json->SetNumberField(TEXT("structuralCells"), Report.StructuralCells);
    Json->SetNumberField(TEXT("connectedComponents"), Report.ConnectedComponents);
    Json->SetNumberField(TEXT("massKg"), Report.MassKg);
    Json->SetNumberField(TEXT("lengthCm"), Report.BoundsCm.X);
    Json->SetNumberField(TEXT("widthCm"), Report.BoundsCm.Y);
    Json->SetNumberField(TEXT("heightCm"), Report.BoundsCm.Z);
    Json->SetNumberField(TEXT("hoverNPerKg"), Report.MassKg > 0 ? Report.HoverCapacityN / Report.MassKg : 0);
    Json->SetNumberField(TEXT("hoverCenterOffsetCm"), Report.HoverCenterOffsetCm);
    Json->SetNumberField(TEXT("forwardCenterOffsetCm"), Report.ForwardCenterOffsetCm);
    Json->SetNumberField(TEXT("forwardNPerKg"), Report.MassKg > 0 ? Report.ForwardCapacityN / Report.MassKg : 0);
    Json->SetNumberField(TEXT("durability"), Report.Durability);
    Json->SetNumberField(TEXT("generatorCapacity"), Report.GeneratorCapacity);
    Json->SetNumberField(TEXT("requestedPower"), Report.RequestedPower);
    Json->SetNumberField(TEXT("deliveredPower"), Report.DeliveredPower);
    Json->SetNumberField(TEXT("worstSupplyFraction"), Report.WorstSupplyFraction);
    Json->SetNumberField(TEXT("hoverCapacityN"), Report.HoverCapacityN);
    Json->SetNumberField(TEXT("forwardCapacityN"), Report.ForwardCapacityN);
    FString Line;
    FJsonSerializer::Serialize(Json, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Line));
    UE_LOG(LogBTBDesignGeneration, Display, TEXT("BTB_DESIGN_GENERATION_REPORT %s"), *Line);
    if (!bSuccess)
    {
        UE_LOG(LogBTBDesignGeneration, Error, TEXT("%s: %s"), *Report.Code, *Report.Detail);
    }
    return bSuccess ? 0 : 1;
}
