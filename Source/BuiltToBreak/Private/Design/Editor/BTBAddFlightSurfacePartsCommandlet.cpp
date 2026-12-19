// Bakes editable wing and powered surface-controller parts from the standard connected block template.
#include "Design/Editor/BTBAddFlightSurfacePartsCommandlet.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Design/Parts/PartCatalog.h"
#include "Design/Parts/PartCatalogAsset.h"
#include "Misc/PackageName.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Build/Editor/BoxRecipe.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "UI/BTBLocalizationSubsystem.h"
#include "UObject/SavePackage.h"

namespace
{
bool SaveFlightPart(UObject& Asset)
{
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(Asset.GetPackage()->GetName(),
        FPackageName::GetAssetPackageExtension());
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
    return UPackage::SavePackage(Asset.GetPackage(), &Asset, *Filename, Args);
}

UStaticMesh* MakeFlightMesh(bool bWing)
{
    const FString Name = bWing ? TEXT("SM_Wing") : TEXT("SM_WingSurfaceController");
    const FString Path = TEXT("/Game/BTB/Art/FlightControl/") + Name;
    if (FPackageName::DoesPackageExist(Path))
    {
        return LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + Name));
    }
    auto* Frame = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BTB/Art/Cargo/M_CargoFrame.M_CargoFrame"));
    auto* Accent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BTB/Art/Cargo/M_TechnologyMarkings.M_TechnologyMarkings"));
    if (!Frame || !Accent)
    {
        return nullptr;
    }
    FMeshDescription Data;
    FStaticMeshAttributes Attributes(Data);
    Attributes.Register();
    Attributes.GetVertexInstanceUVs().SetNumChannels(1);
    auto* Mesh = NewObject<UStaticMesh>(CreatePackage(*Path), *Name, RF_Public | RF_Standalone);
    for (auto* Finish : {Frame, Accent})
    {
        const auto Group = Data.CreatePolygonGroup();
        const FName Slot = Finish->GetFName();
        Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
        Mesh->GetStaticMaterials().Add(FStaticMaterial(Finish, Slot, Slot));
    }
    const auto Box = [&](int32 Slot, FVector3f Center, FVector3f Size)
    {
        BTB::MeshRecipe::AddBox(Data, Attributes, FPolygonGroupID(Slot), Center, Size);
    };
    if (bWing)
    {
        Box(0, {8,0,0}, {148,200,26});
        Box(1, {91,0,0}, {18,198,16});
        Box(0, {-84,0,0}, {32,194,12});
        for (float Y : {-85.f,85.f})
        {
            Box(1, {8,Y,13}, {136,9,3});
            Box(0, {0,Y,0}, {36,16,42});
        }
    }
    else
    {
        Box(0, {0,0,0}, {172,172,200});
        for (float Z : {-80.f,0.f,80.f})
        {
            Box(1, {0,0,Z}, {188,188,10});
        }
        for (float X : {-90.f,90.f})
        {
            for (float Y : {-90.f,90.f})
            {
                Box(0, {X,Y,0}, {20,20,200});
            }
        }
    }
    const TArray<const FMeshDescription*> Lods{&Data};
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    if (!Mesh->BuildFromMeshDescriptions(Lods, Build))
    {
        return nullptr;
    }
    Mesh->PostEditChange();
    FAssetRegistryModule::AssetCreated(Mesh);
    return SaveFlightPart(*Mesh) ? Mesh : nullptr;
}
}
#endif

int32 UBTBAddFlightSurfacePartsCommandlet::Main(const FString&)
{
#if WITH_EDITOR
    UDataTable* Table = LoadObject<UDataTable>(nullptr, BTB::Design::PartStatsPath);
    UDataTable* Localization = LoadObject<UDataTable>(nullptr, UBTBLocalizationSubsystem::TablePath);
    if (!Table || !Localization)
    {
        UE_LOG(LogTemp, Error, TEXT("Flight part bake requires production part and localization tables."));
        return 1;
    }

    const FBTBPartStatsRow* WingTemplate = Table->FindRow<FBTBPartStatsRow>(TEXT("2x2x1"), TEXT("Flight part bake"), false);
    const FBTBPartStatsRow* ControllerTemplate = Table->FindRow<FBTBPartStatsRow>(TEXT("2x2x2"), TEXT("Flight part bake"), false);
    if (!WingTemplate || !WingTemplate->Part || !ControllerTemplate || !ControllerTemplate->Part)
    {
        UE_LOG(LogTemp, Error, TEXT("Could not find the 2x2x1 wing and 2x2x2 controller templates."));
        return 1;
    }

    const auto Save = [](UObject& Asset)
    {
        FAssetRegistryModule::AssetCreated(&Asset);
        return SaveFlightPart(Asset);
    };
    const auto AddPart = [&](const FName RowName, const TCHAR* AssetName, const TCHAR* PartId,
        const TCHAR* LegacyPath, const FText& English, const FText& Chinese, bool bWing) -> bool
    {
        const FBTBPartStatsRow* Template = bWing ? WingTemplate : ControllerTemplate;
        const FString PackagePath = FString(TEXT("/Game/BTB/Data/Parts/Definitions/")) + AssetName;
        const FBTBPartStatsRow* ExistingRow = Table->FindRow<FBTBPartStatsRow>(RowName, TEXT("Flight part bake"), false);
        UBTBPartAsset* Part = ExistingRow && ExistingRow->Part
            ? ExistingRow->Part.Get() : NewObject<UBTBPartAsset>(CreatePackage(*PackagePath), AssetName,
                RF_Public | RF_Standalone);
        Part->PartId = PartId;
        Part->LegacyPrefabPath = LegacyPath;
        Part->Role = EBTBPartRole::Block;
        Part->Mesh = MakeFlightMesh(bWing);
        if (Part->Mesh.IsNull())
        {
            return false;
        }
        Part->bHasConnections = Template->Part->bHasConnections;
        Part->Connection = Template->Part->Connection;
        FBTBPartStatsRow Row = *Template;
        Row.Part = Part;
        Row.SortOrder = bWing ? 5000 : 5010;
        Row.GridSizeCells = FIntVector(2, 2, bWing ? 1 : 2);
        Row.CollisionSizeCm = FVector(Row.GridSizeCells) * 100.;
        // Imported brick names may refer to a different up axis. Generate face centers in UE coordinates.
        Part->Connection = {};
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            const int32 U = (Axis + 1) % 3;
            const int32 V = (Axis + 2) % 3;
            for (int32 I = 0; I < Row.GridSizeCells[U]; ++I)
            {
                for (int32 J = 0; J < Row.GridSizeCells[V]; ++J)
                {
                    for (double Sign : {-1., 1.})
                    {
                        auto& Point = Part->Connection.Connectors.AddDefaulted_GetRef();
                        Point.Normal[Axis] = Sign;
                        Point.PositionCm[Axis] = Sign * Row.CollisionSizeCm[Axis] * 0.5;
                        Point.PositionCm[U] = 100. * I + 50. - Row.CollisionSizeCm[U] * 0.5;
                        Point.PositionCm[V] = 100. * J + 50. - Row.CollisionSizeCm[V] * 0.5;
                    }
                }
            }
        }
        Row.MassKg = bWing ? 85.0f : 35.0f;
        Row.MaxDurability = bWing ? 180.0f : 140.0f;
        if (bWing)
        {
            Part->bHasWing = true;
            Part->Wing.AreaM2 = 4.0f;
            Part->Wing.IncidenceDegrees = 4.0f;
            Part->Wing.MaximumDeflectionDegrees = 14.0f;
        }
        else
        {
            Part->bHasPower = true;
            Part->Power.Role = EBTBPartPowerRole::Load;
            Part->Power.MinWorkingPower = 2.0f;
            Part->Power.StandardWorkingPower = 5.0f;
            Part->bHasWingController = true;
        }
        Table->AddRow(RowName, Row);
        FBTBLocalizationRow Label;
        Label.English = English.ToString();
        Label.SimplifiedChinese = Chinese.ToString();
        Label.Notes = TEXT("Flight surface parts");
        Localization->AddRow(FName(*(FString(TEXT("Parts.")) + LegacyPath)), Label);
        return Save(*Part);
    };

    if (!AddPart(TEXT("Wing"), TEXT("DA_Part_Wing"), TEXT("btb.flight-wing"), TEXT("Wing"),
            FText::FromString(TEXT("Wing")), FText::FromString(TEXT("机翼")), true) ||
        !AddPart(TEXT("WingSurfaceController"), TEXT("DA_Part_WingSurfaceController"),
            TEXT("btb.wing-surface-controller"), TEXT("WingSurfaceController"),
            FText::FromString(TEXT("Wing Surface Controller")), FText::FromString(TEXT("翼面控制器")), false))
    {
        return 1;
    }

    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!BTB::Design::ResolvePartCatalog(*Table, Catalog, Error))
    {
        UE_LOG(LogTemp, Error, TEXT("Flight part catalog validation failed: %s"), *Error);
        return 1;
    }
    return SaveFlightPart(*Table) && SaveFlightPart(*Localization) ? 0 : 1;
#else
    return 1;
#endif
}
