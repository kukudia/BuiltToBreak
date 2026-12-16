// Implements the workshop file library. Every mutation validates before touching disk and reports a
// player-readable reason; no partial document replaces a valid one.
#include "Build/BuildLibrary.h"

#include "GenericPlatform/GenericPlatformFile.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace BTB::Build
{
namespace
{
const TCHAR* const DesignExtension = TEXT(".design.json");


}

FBuildLibrary::FBuildLibrary(FString InRootDirectory)
{
    SetRootDirectory(InRootDirectory.IsEmpty() ? GetDefaultRootDirectory() : InRootDirectory);
}

FString FBuildLibrary::GetDefaultRootDirectory()
{
    return FPaths::ProjectSavedDir() / TEXT("BTB/Workshop");
}

void FBuildLibrary::SetRootDirectory(const FString& InRootDirectory)
{
    RootDirectory = FPaths::ConvertRelativePathToFull(InRootDirectory);
}

FString FBuildLibrary::GetDirectory(EBuildTargetKind Kind) const
{
    return FPaths::Combine(RootDirectory, FBuildTargetContext(Kind, TEXT("")).GetFolderName());
}

FString FBuildLibrary::GetPath(EBuildTargetKind Kind, const FString& Name) const
{
    return FPaths::Combine(GetDirectory(Kind), Name + DesignExtension);
}

bool FBuildLibrary::EnsureDirectory(EBuildTargetKind Kind, FString& OutError) const
{
    if (Kind == EBuildTargetKind::Count)
    {
        OutError = TEXT("Unknown build target kind");
        return false;
    }
    const FString Directory = GetDirectory(Kind);
    if (!IFileManager::Get().DirectoryExists(*Directory) && !IFileManager::Get().MakeDirectory(*Directory, true))
    {
        OutError = FString::Printf(TEXT("Cannot create design directory: %s"), *Directory);
        return false;
    }
    return true;
}

bool FBuildLibrary::IsValidName(const FString& Name, FString& OutError)
{
    const FString Trimmed = Name.TrimStartAndEnd();
    if (Trimmed.IsEmpty())
    {
        OutError = TEXT("Name cannot be empty.");
        return false;
    }
    if (Trimmed.Len() > 120)
    {
        OutError = TEXT("Name cannot be longer than 120 characters.");
        return false;
    }
    if (Trimmed.EndsWith(TEXT(" ")) || Trimmed.EndsWith(TEXT(".")))
    {
        OutError = TEXT("Name cannot end with a space or a period.");
        return false;
    }
    static const FString Invalid = TEXT("<>:\"/\\|?*");
    for (const TCHAR Character : Trimmed)
    {
        if (Character < 32 || Invalid.Contains(FString::Chr(Character), ESearchCase::CaseSensitive))
        {
            OutError = FString::Printf(TEXT("Invalid file name: %s"), *Trimmed);
            return false;
        }
    }
    OutError.Reset();
    return true;
}

bool FBuildLibrary::List(EBuildTargetKind Kind, TArray<FString>& OutNames, FString& OutError) const
{
    OutNames.Reset();
    if (!EnsureDirectory(Kind, OutError))
    {
        return false;
    }
    TArray<FString> Found;
    IFileManager::Get().FindFiles(Found, *(GetDirectory(Kind) / TEXT("*.design.json")), true, false);
    for (const FString& File : Found)
    {
        // FindFiles also accepts the bare wildcard suffix on some platforms; strip only the exact suffix.
        if (File.EndsWith(DesignExtension, ESearchCase::IgnoreCase))
        {
            FString Name = File;
            Name.RemoveFromEnd(DesignExtension, ESearchCase::IgnoreCase);
            if (!Name.IsEmpty())
            {
                OutNames.AddUnique(Name);
            }
        }
    }
    OutNames.Sort([](const FString& A, const FString& B)
    {
        return A.Compare(B, ESearchCase::IgnoreCase) < 0;
    });
    OutError.Reset();
    return true;
}

bool FBuildLibrary::Exists(EBuildTargetKind Kind, const FString& Name) const
{
    return Kind != EBuildTargetKind::Count && !Name.IsEmpty() && IFileManager::Get().FileExists(*GetPath(Kind, Name));
}

bool FBuildLibrary::Create(EBuildTargetKind Kind, const FString& Name, bool bOverwrite, FString& OutError)
{
    FString NameError;
    if (!IsValidName(Name, NameError) || !EnsureDirectory(Kind, OutError))
    {
        OutError = NameError.IsEmpty() ? OutError : NameError;
        return false;
    }
    const FString Path = GetPath(Kind, Name);
    if (!bOverwrite && IFileManager::Get().FileExists(*Path))
    {
        OutError = FString::Printf(TEXT("%s already exists."), *Name);
        return false;
    }
    Design::FDesignDocument Empty;
    Empty.Id = Name;
    return Design::FDesignStore::Save(Path, Design::FDesignCatalog(), Empty, OutError, true);
}

bool FBuildLibrary::Load(EBuildTargetKind Kind, const FString& Name, const Design::FDesignCatalog& Catalog,
    Design::FDesignDocument& OutDesign, FString& OutError) const
{
    FString NameError;
    if (!IsValidName(Name, NameError))
    {
        OutError = NameError;
        return false;
    }
    Design::FDesignDocument Loaded;
    if (!Design::FDesignStore::Load(GetPath(Kind, Name), Catalog, Loaded, OutError, true) ||
        (Kind != EBuildTargetKind::BaseDesign && !Design::ValidateNonBaseParts(Loaded, Catalog, OutError)))
    {
        return false;
    }
    // A legacy document may carry a file-derived id; the library owns the name shown to the player.
    Loaded.Id = Name;
    OutDesign = MoveTemp(Loaded);
    return true;
}

bool FBuildLibrary::Save(EBuildTargetKind Kind, const FString& Name, const Design::FDesignCatalog& Catalog,
    const Design::FDesignDocument& Design, FString& OutError) const
{
    FString NameError;
    if (!IsValidName(Name, NameError) || !EnsureDirectory(Kind, OutError))
    {
        OutError = NameError.IsEmpty() ? OutError : NameError;
        return false;
    }
    if (Kind != EBuildTargetKind::BaseDesign && !Design::ValidateNonBaseParts(Design, Catalog, OutError))
    {
        return false;
    }
    Design::FDesignDocument Named = Design;
    Named.Id = Name;
    return Design::FDesignStore::Save(GetPath(Kind, Name), Catalog, Named, OutError, true);
}

bool FBuildLibrary::CreateVehicle(EBuildTargetKind Kind, const FString& Name, const Design::FDesignCatalog& Catalog,
    const Design::FDesignDocument& Document, FString& OutError) const
{
    if (Kind != EBuildTargetKind::PlayerDesign && Kind != EBuildTargetKind::EnemyDesign)
    {
        OutError = BTB_LABEL("Build.Generation.Unavailable");
        return false;
    }
    const FString Trimmed = Name.TrimStartAndEnd();
    if (!IsValidName(Trimmed, OutError) || !EnsureDirectory(Kind, OutError) ||
        !Design::ValidateNonBaseParts(Document, Catalog, OutError))
    {
        return false;
    }
    Design::FDesignDocument Named = Document;
    Named.Id = Trimmed;
    return Design::FDesignStore::SaveNew(GetPath(Kind, Trimmed), Catalog, Named, OutError);
}

bool FBuildLibrary::Rename(EBuildTargetKind Kind, const FString& OldName, const FString& NewName,
    FString& OutError) const
{
    FString NameError;
    if (!IsValidName(NewName, NameError))
    {
        OutError = NameError;
        return false;
    }
    if (OldName.Equals(NewName, ESearchCase::CaseSensitive))
    {
        OutError.Reset();
        return true;
    }
    const FString OldPath = GetPath(Kind, OldName);
    const FString NewPath = GetPath(Kind, NewName);
    if (!IFileManager::Get().FileExists(*OldPath))
    {
        OutError = FString::Printf(TEXT("Design not found: %s"), *OldName);
        return false;
    }
    if (IFileManager::Get().FileExists(*NewPath))
    {
        OutError = FString::Printf(TEXT("Design already exists: %s"), *NewName);
        return false;
    }
    if (!IFileManager::Get().Move(*NewPath, *OldPath, false, false, false, true))
    {
        OutError = FString::Printf(TEXT("Cannot rename %s to %s."), *OldName, *NewName);
        return false;
    }
    OutError.Reset();
    return true;
}

bool FBuildLibrary::Duplicate(EBuildTargetKind Kind, const FString& Name, FString& OutDuplicateName,
    FString& OutError) const
{
    OutDuplicateName.Reset();
    FString NameError;
    if (!IsValidName(Name, NameError))
    {
        OutError = NameError;
        return false;
    }
    const FString Source = GetPath(Kind, Name);
    if (!IFileManager::Get().FileExists(*Source))
    {
        OutError = FString::Printf(TEXT("Design not found: %s"), *Name);
        return false;
    }

    const FString BaseName = Name + TEXT(" Copy");
    FString Candidate = BaseName;
    for (int32 Suffix = 2; IFileManager::Get().FileExists(*GetPath(Kind, Candidate)); ++Suffix)
    {
        if (Suffix > 999)
        {
            OutError = TEXT("Too many copies of this design.");
            return false;
        }
        Candidate = FString::Printf(TEXT("%s %d"), *BaseName, Suffix);
    }
    // ECopyResult::COPY_OK is zero, so this call must be compared rather than treated as a boolean.
    if (IFileManager::Get().Copy(*GetPath(Kind, Candidate), *Source) != COPY_OK)
    {
        OutError = FString::Printf(TEXT("Cannot duplicate %s."), *Name);
        return false;
    }
    OutDuplicateName = Candidate;
    OutError.Reset();
    return true;
}

bool FBuildLibrary::Delete(EBuildTargetKind Kind, const FString& Name, FString& OutError) const
{
    const FString Path = GetPath(Kind, Name);
    if (!IFileManager::Get().FileExists(*Path))
    {
        OutError = FString::Printf(TEXT("Design not found: %s"), *Name);
        return false;
    }
    if (!IFileManager::Get().Delete(*Path, false, true, true))
    {
        OutError = FString::Printf(TEXT("Cannot delete %s."), *Name);
        return false;
    }
    OutError.Reset();
    return true;
}

bool FBuildLibrary::ImportUnityDesign(EBuildTargetKind Kind, const FString& SourcePath,
    const Design::FDesignCatalog& Catalog, FString& OutError) const
{
    return ImportUnityDesignAs(Kind, SourcePath, FPaths::GetBaseFilename(SourcePath), Catalog, OutError);
}

bool FBuildLibrary::ImportUnityDesignAs(EBuildTargetKind Kind, const FString& SourcePath, const FString& Name,
    const Design::FDesignCatalog& Catalog, FString& OutError) const
{
    if (!IsValidName(Name, OutError) || !EnsureDirectory(Kind, OutError))
    {
        return false;
    }
    Design::FDesignDocument Document;
    if (!Design::FDesignStore::Load(SourcePath, Catalog, Document, OutError, true))
    {
        return false;
    }
    // Preserve the original JSON including metadata that this port does not yet interpret.
    // Copy refuses replacement if a file with this name already exists.
    if (IFileManager::Get().Copy(*GetPath(Kind, Name), *SourcePath, false) != COPY_OK)
    {
        OutError = TEXT("The design already exists or its copy could not be written.");
        return false;
    }
    OutError.Reset();
    return true;
}

int64 FBuildLibrary::GetSizeBytes(EBuildTargetKind Kind, const FString& Name) const
{
    return IFileManager::Get().FileSize(*GetPath(Kind, Name));
}

FString FBuildLibrary::FormatSize(int64 Bytes)
{
    if (Bytes < 0)
    {
        return TEXT("missing");
    }
    if (Bytes < 1024)
    {
        return FString::Printf(TEXT("%lld B"), Bytes);
    }
    if (Bytes < 1024 * 1024)
    {
        return FString::Printf(TEXT("%.1f KB"), Bytes / 1024.0);
    }
    return FString::Printf(TEXT("%.1f MB"), Bytes / (1024.0 * 1024.0));
}

int32 ArchiveLegacySortieDesigns(const FString& LibraryRoot, FString& OutError)
{
    OutError.Reset();
    const FString SourceDirectory = FPaths::Combine(LibraryRoot, FBuildTargetContext(
        EBuildTargetKind::PlayerDesign, TEXT("")).GetFolderName());
    if (!IFileManager::Get().DirectoryExists(*SourceDirectory))
    {
        return 0;
    }

    TArray<FString> Found;
    IFileManager::Get().FindFiles(Found, *(SourceDirectory / TEXT("*.design.json")), true, false);
    const FString ArchiveDirectory = FPaths::Combine(LibraryRoot, TEXT("Archive/Sorties"));
    int32 Archived = 0;
    for (const FString& File : Found)
    {
        FString Name = File;
        Name.RemoveFromEnd(DesignExtension, ESearchCase::IgnoreCase);
        int32 Space = INDEX_NONE;
        if (!Name.FindLastChar(TEXT(' '), Space) || Space == INDEX_NONE)
        {
            continue;
        }
        FString Suffix = Name.Mid(Space + 1);
        Suffix.RemoveFromStart(TEXT("-"));
        // EGuidFormats::Short is 22 base64 characters, but the encoder can emit 21 when the final
        // group carries no significant bits.
        if (Suffix.Len() < 21 || Suffix.Len() > 22)
        {
            continue;
        }
        bool bGuidAlphabet = true;
        for (const TCHAR Character : Suffix)
        {
            if (!FChar::IsAlnum(Character) && Character != TEXT('-') && Character != TEXT('_'))
            {
                bGuidAlphabet = false;
                break;
            }
        }
        const FString Prefix = Name.Left(Space);
        if (!bGuidAlphabet || (!Prefix.EndsWith(TEXT(" Siege")) && !Prefix.EndsWith(TEXT(" Exploration"))))
        {
            continue;
        }

        if (!IFileManager::Get().DirectoryExists(*ArchiveDirectory) &&
            !IFileManager::Get().MakeDirectory(*ArchiveDirectory, true))
        {
            OutError = FString::Printf(TEXT("Cannot create the sortie archive: %s"), *ArchiveDirectory);
            return Archived;
        }
        FString Destination = FPaths::Combine(ArchiveDirectory, File);
        for (int32 Copy = 2; IFileManager::Get().FileExists(*Destination); ++Copy)
        {
            Destination = FPaths::Combine(ArchiveDirectory,
                FString::Printf(TEXT("%s (%d).design.json"), *Name, Copy));
        }
        const FString SourcePath = FPaths::Combine(SourceDirectory, File);
        if (!IFileManager::Get().Move(*Destination, *SourcePath, true, true, true, false))
        {
            UE_LOG(LogTemp, Warning, TEXT("Could not archive the legacy sortie design %s"), *SourcePath);
            continue;
        }
        const FString CargoSidecar = SourcePath + TEXT(".cargo.bak");
        if (IFileManager::Get().FileExists(*CargoSidecar))
        {
            IFileManager::Get().Move(*(Destination + TEXT(".cargo.bak")), *CargoSidecar, true, true, true, false);
        }
        ++Archived;
    }
    if (Archived > 0)
    {
        UE_LOG(LogTemp, Display, TEXT("Archived %d legacy per-sortie design copies into %s."), Archived,
            *ArchiveDirectory);
    }
    return Archived;
}
}
