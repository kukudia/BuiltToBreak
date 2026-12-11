// Provides read-only bundled templates and explicitly creates editable copies in the Workshop.
#include "Build/BuildWorkshop.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace BTB::Build
{
namespace
{
struct FOutpostEnemyExample
{
    const TCHAR* Name;
    const TCHAR* File;
};

constexpr FOutpostEnemyExample Enemies[] = {
    {TEXT("CODEX_E01_Finch"), TEXT("Finch.json")},
    {TEXT("CODEX_E02_Pike"), TEXT("Pike.json")},
    {TEXT("CODEX_E03_Manta"), TEXT("Manta.json")}
};

FString EnemyExamplePath(const TCHAR* File)
{
    return FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/SiegeAttackers") / File;
}
}

FString FBuildLibrary::GetBundledBuildingDirectory()
{
    return FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/ExplorationBuildings");
}

TArray<FString> FBuildWorkshop::ListOutpostBuildingExamples() const
{
    TArray<FString> Names;
    IFileManager::Get().FindFiles(Names, *(FBuildLibrary::GetBundledBuildingDirectory() / TEXT("*.json")), true, false);
    for (FString& Name : Names)
    {
        Name.RemoveFromEnd(TEXT(".json"));
    }
    Names.Sort();
    return Names;
}

TArray<FString> FBuildWorkshop::ListOutpostEnemies() const
{
    TArray<FString> Names = ListTargets(EBuildTargetKind::EnemyDesign);
    for (const FOutpostEnemyExample& Enemy : Enemies)
    {
        if (IFileManager::Get().FileExists(*EnemyExamplePath(Enemy.File)) &&
            !Names.ContainsByPredicate([&Enemy](const FString& Name) { return Name.Equals(Enemy.Name); }))
        {
            Names.Add(Enemy.Name);
        }
    }
    Names.Sort();
    return Names;
}

bool FBuildWorkshop::CopyOutpostBuildingExample(const FString& Name, FString& OutError)
{
    constexpr auto Kind = EBuildTargetKind::BuildingDesign;
    if (GetTargetKind() != Kind || !ListOutpostBuildingExamples().Contains(Name))
    {
        OutError = TEXT("Select a bundled example in the Building Designs panel.");
        return false;
    }
    const FString Source = FBuildLibrary::GetBundledBuildingDirectory() / (Name + TEXT(".json"));
    // Validate the grid and embedded garrison before creating a copy.
    Design::FDesignDocument Sample;
    FBuildSession Candidate(Catalog, GridSizeCm);
    if (!Design::FDesignStore::Load(Source, Catalog, Sample, OutError) ||
        !Candidate.ImportDesign(Sample, OutError))
    {
        return false;
    }
    FString CopyName;
    return FindAvailableOutpostName(Name, CopyName, OutError) &&
        Library.ImportUnityDesignAs(Kind, Source, CopyName, Catalog, OutError) &&
        SwitchTarget(Kind, CopyName, OutError);
}

bool FBuildWorkshop::FindAvailableOutpostName(const FString& Name, FString& OutName, FString& OutError) const
{
    OutName = Name;
    for (int32 Suffix = 1; Library.Exists(EBuildTargetKind::BuildingDesign, OutName) ||
        OutName.Equals(GetCurrentName()); ++Suffix)
    {
        if (Suffix > 999)
        {
            OutError = TEXT("Too many buildings share this name.");
            return false;
        }
        OutName = FString::Printf(TEXT("%s (%d)"), *Name, Suffix);
    }
    return FBuildLibrary::IsValidName(OutName, OutError);
}

bool FBuildWorkshop::LoadOutpostEnemy(const FString& Name, Design::FDesignDocument& OutEnemy,
    FString& OutError) const
{
    if (Library.Exists(EBuildTargetKind::EnemyDesign, Name))
    {
        return Library.Load(EBuildTargetKind::EnemyDesign, Name, Catalog, OutEnemy, OutError);
    }
    for (const FOutpostEnemyExample& Enemy : Enemies)
    {
        if (Name.Equals(Enemy.Name))
        {
            return Design::FDesignStore::Load(EnemyExamplePath(Enemy.File), Catalog, OutEnemy, OutError);
        }
    }
    OutError = TEXT("The selected defender design is no longer available.");
    return false;
}
}
