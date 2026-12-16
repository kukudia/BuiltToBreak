// Ports Unity's SaveManager/BlueprintFileStore: one directory per build target kind, sorted name lists,
// validated rename/duplicate/delete and design load/save with empty-document support.
#pragma once

#include "Build/BuildTypes.h"
#include "CoreMinimal.h"
#include "Design/DesignStore.h"

namespace BTB::Build
{
// Maps a name to a file in the target kind's directory. The library never invents a name for an existing
// target; callers choose names and receive a reason when the file system rejects one.
class BTBRUNTIME_API FBuildLibrary
{
public:
    explicit FBuildLibrary(FString InRootDirectory = FString());

    static FString GetDefaultRootDirectory();
    static FString GetBundledBuildingDirectory();
    const FString& GetRootDirectory() const { return RootDirectory; }
    void SetRootDirectory(const FString& InRootDirectory);
    FString GetDirectory(EBuildTargetKind Kind) const;
    FString GetPath(EBuildTargetKind Kind, const FString& Name) const;

    // Sorted case-insensitively, matching SaveManager.GetAll*BlueprintNames.
    bool List(EBuildTargetKind Kind, TArray<FString>& OutNames, FString& OutError) const;
    bool Exists(EBuildTargetKind Kind, const FString& Name) const;

    // Writes an empty v1 document. Unity's create paths allowed empty blueprints; FDesignStore requires a
    // nonempty blocks array, so the empty placeholder is written here.
    bool Create(EBuildTargetKind Kind, const FString& Name, bool bOverwrite, FString& OutError);

    // Missing or empty documents load as an empty design, which is how the source opens a fresh save.
    bool Load(EBuildTargetKind Kind, const FString& Name, const Design::FDesignCatalog& Catalog,
        Design::FDesignDocument& OutDesign, FString& OutError) const;
    bool Save(EBuildTargetKind Kind, const FString& Name, const Design::FDesignCatalog& Catalog,
        const Design::FDesignDocument& Design, FString& OutError) const;

    // Creates a validated, nonempty vehicle file without ever replacing a library entry.
    bool CreateVehicle(EBuildTargetKind Kind, const FString& Name, const Design::FDesignCatalog& Catalog,
        const Design::FDesignDocument& Document, FString& OutError) const;

    bool Rename(EBuildTargetKind Kind, const FString& OldName, const FString& NewName, FString& OutError) const;
    // Copies to "<name> Copy" then "<name> Copy 2"; never overwrites an existing target.
    bool Duplicate(EBuildTargetKind Kind, const FString& Name, FString& OutDuplicateName, FString& OutError) const;
    bool Delete(EBuildTargetKind Kind, const FString& Name, FString& OutError) const;
    bool ImportUnityDesign(EBuildTargetKind Kind, const FString& SourcePath, const Design::FDesignCatalog& Catalog,
        FString& OutError) const;
    bool ImportUnityDesignAs(EBuildTargetKind Kind, const FString& SourcePath, const FString& Name,
        const Design::FDesignCatalog& Catalog, FString& OutError) const;

    int64 GetSizeBytes(EBuildTargetKind Kind, const FString& Name) const;
    static FString FormatSize(int64 Bytes);
    static bool IsValidName(const FString& Name, FString& OutError);

private:
    bool EnsureDirectory(EBuildTargetKind Kind, FString& OutError) const;

    FString RootDirectory;
};

// Early builds created a fresh "<design> <mission> <21-22 char id>" copy for every sortie. Those per-run
// copies are mission artifacts, not player designs; move them out of the visible library once.
BTBRUNTIME_API int32 ArchiveLegacySortieDesigns(const FString& LibraryRoot, FString& OutError);
}
