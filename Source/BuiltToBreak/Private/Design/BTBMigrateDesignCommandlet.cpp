// Migrates a design through the production part assets and optionally saves an editable preview.
#include "BTBMigrateDesignCommandlet.h"

#include "Design/Parts/PartCatalog.h"

#include "Design/DesignStore.h"
#include "Design/DesignTopology.h"
#include "Misc/Paths.h"
#include "Siege/BaseDesign.h"

#if WITH_EDITOR
#include "Components/StaticMeshComponent.h"
#include "Design/BTBDesignPreview.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogBTBDesign, Log, All);

#if WITH_EDITOR
namespace
{
bool SavePreviewMap(const FString& MapPath, const FString& Input, FString& Error)
{
    FString Filename;
    if (!MapPath.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(MapPath) ||
        !FPackageName::TryConvertLongPackageNameToFilename(MapPath, Filename, FPackageName::GetMapPackageExtension()) ||
        FindPackage(nullptr, *MapPath) || FPackageName::DoesPackageExist(MapPath))
    {
        Error = FString::Printf(TEXT("PreviewMap must name a new /Game package: %s"), *MapPath);
        return false;
    }

    UPackage* Package = CreatePackage(*MapPath);
    UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false,
        FName(*FPackageName::GetShortName(MapPath)), Package);
    auto* Preview = World->SpawnActor<ABTBDesignPreview>();
    Preview->SetActorLabel(TEXT("Design Preview"));
    Preview->DesignFile.FilePath = FPaths::ConvertRelativePathToFull(Input);
    bool bSaved = Preview->TryRebuildPreview(Error);
    if (bSaved)
    {
        // Persist portable paths for project files and absolute paths for files outside the project.
        const FString ProjectDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
        FString Relative = Preview->DesignFile.FilePath;
        if (FPaths::MakePathRelativeTo(Relative, *ProjectDir) && !Relative.StartsWith(TEXT("../")))
        {
            Preview->DesignFile.FilePath = MoveTemp(Relative);
        }

        World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-45, -40, 0));
        World->SetFlags(RF_Public | RF_Standalone);
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        Args.SaveFlags = SAVE_NoError;
        bSaved = IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true) &&
            UPackage::SavePackage(Package, World, *Filename, Args);
        if (!bSaved)
        {
            Error = FString::Printf(TEXT("Could not save preview map: %s"), *Filename);
        }
    }
    World->DestroyWorld(false);
    return bSaved;
}
}
#endif

UBTBMigrateDesignCommandlet::UBTBMigrateDesignCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBMigrateDesignCommandlet::Main(const FString& Params)
{
    using namespace BTB::Design;
    FString Input;
    FString Output;
    if (!FParse::Value(*Params, TEXT("Input="), Input) || Input.IsEmpty())
    {
        UE_LOG(LogBTBDesign, Error, TEXT("Usage: -run=BTBMigrateDesign -Input=<path> [-Output=<path>] [-Base] [-Topology] [-PreviewMap=/Game/<new map>]"));
        return 1;
    }
    FParse::Value(*Params, TEXT("Output="), Output);

    FDesignCatalog Catalog;
    FDesignDocument Design;
    FBlockGraph Graph;
    TArray<BTB::Siege::FHangarPlacement> Hangars;
    FString Error;
    const bool bReportTopology = FParse::Param(*Params, TEXT("Topology"));
    const bool bBase = FParse::Param(*Params, TEXT("Base"));
    if (!LoadPartCatalog(Catalog, Error) || !FDesignStore::Load(Input, Catalog, Design, Error) ||
        (bBase && !BTB::Siege::ValidateBaseDesign(Design, Catalog, Hangars, Error)) ||
        (bReportTopology && !FBlockGraph::Build(Design, Catalog, Graph, Error)) ||
        (!Output.IsEmpty() && !FDesignStore::Save(Output, Catalog, Design, Error)))
    {
        UE_LOG(LogBTBDesign, Error, TEXT("%s"), *Error);
        return 1;
    }

#if WITH_EDITOR
    FString PreviewMap;
    if (FParse::Value(*Params, TEXT("PreviewMap="), PreviewMap) && !SavePreviewMap(PreviewMap, Input, Error))
    {
        UE_LOG(LogBTBDesign, Error, TEXT("%s"), *Error);
        return 1;
    }
#endif

    TSet<FString> Types;
    int32 Turrets = 0;
    for (const FDesignPart& Part : Design.Parts)
    {
        Types.Add(Part.TypeId);
        Turrets += Part.bTurret ? 1 : 0;
    }
    UE_LOG(LogBTBDesign, Display, TEXT("Design %s: %d parts, %d types, %d turrets"),
        *Design.Id, Design.Parts.Num(), Types.Num(), Turrets);
    if (bBase)
    {
        UE_LOG(LogBTBDesign, Display, TEXT("Base core %s; %d authored hangars"), *Design.CorePartId, Hangars.Num());
    }
    if (bReportTopology)
    {
        const TArray<TArray<int32>> Components = Graph.FindComponents();
        UE_LOG(LogBTBDesign, Display, TEXT("Static topology: %d edges, %d components"), Graph.GetEdgeCount(), Components.Num());
        for (const TArray<int32>& Component : Components)
        {
            UE_LOG(LogBTBDesign, Display, TEXT("Component rooted at %s: %d parts"),
                *Design.Parts[Component[0]].Id, Component.Num());
        }
    }
    return 0;
}
