// Atomic cargo return: validate, replace per-part cargo, back up the original and swap the new design in.
#include "Salvage/CargoPersistence.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace BTB::Salvage
{
namespace
{
const TCHAR* MissingReason = TEXT("The selected save is missing. Restore it, then retry Return.");
const TCHAR* DamagedReason = TEXT("The selected save is damaged. Restore a valid copy, then retry Return.");
const TCHAR* WriteReason = TEXT("The save could not be written. Check available space, file access or locks, then retry Return.");

bool ReplaceFile(const FString& Source, const FString& Destination)
{
#if PLATFORM_WINDOWS
    // IFileManager::Move deletes the destination first; a return payload must never expose that window.
    return ::MoveFileExW(*Source, *Destination, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return IFileManager::Get().Move(*Destination, *Source, true, true, false, true);
#endif
}
}

FCargoContentsByPart CapturePlayerContents(const TArray<FCargoOwnerRecord>& Holds, bool bSurvived)
{
    FCargoContentsByPart Contents;
    if (!bSurvived)
    {
        return Contents;
    }

    for (const FCargoOwnerRecord& Record : Holds)
    {
        if (!Record.bPlayerOwned || !Record.bHasCockpit || !Record.Hold || Record.PartId.IsEmpty())
        {
            continue;
        }
        Contents.Add(Record.PartId, Record.Hold->Capture());
    }
    return Contents;
}

bool SaveReturnCargo(const FString& DesignPath, const Design::FDesignCatalog& Catalog, bool bSurvived,
    const TArray<FCargoOwnerRecord>& Holds, FString& OutFailureReason, FString& OutDetail)
{
    OutFailureReason.Reset();
    OutDetail.Reset();

    // A session with no named save keeps its contents in memory; there is nothing to persist.
    if (DesignPath.IsEmpty())
    {
        return true;
    }

    const FString Destination = FPaths::ConvertRelativePathToFull(DesignPath);
    auto& Files = IFileManager::Get();
    if (!Files.FileExists(*Destination))
    {
        OutFailureReason = MissingReason;
        OutDetail = FString::Printf(TEXT("Player blueprint is missing: %s"), *Destination);
        return false;
    }

    FString Source;
    if (!FFileHelper::LoadFileToString(Source, *Destination))
    {
        OutFailureReason = WriteReason;
        OutDetail = FString::Printf(TEXT("Cannot read the player blueprint: %s"), *Destination);
        return false;
    }

    Design::FDesignDocument Design;
    FString Error;
    if (!Design::FDesignStore::Load(Destination, Catalog, Design, Error))
    {
        OutFailureReason = DamagedReason;
        OutDetail = Error;
        return false;
    }

    const FCargoContentsByPart Contents = CapturePlayerContents(Holds, bSurvived);
    for (Design::FDesignPart& Part : Design.Parts)
    {
        if (const TArray<FCargoItem>* Found = Contents.Find(Part.Id))
        {
            Part.Cargo = *Found;
        }
        else
        {
            Part.Cargo = TArray<FCargoItem>();
        }
    }

    const FString Temporary = Destination + TEXT(".cargo.tmp");
    const FString Backup = Destination + TEXT(".cargo.bak");
    Files.Delete(*Temporary, false, true, true);

    if (!Design::FDesignStore::Save(Temporary, Catalog, Design, Error))
    {
        Files.Delete(*Temporary, false, true, true);
        OutFailureReason = WriteReason;
        OutDetail = Error;
        return false;
    }

    // File.Replace semantics: the backup is part of the atomic publish. If it cannot be written, keep the
    // original design and remove the temporary payload.
#if PLATFORM_WINDOWS
    const bool bBackedUp = ::CopyFileW(*Destination, *Backup, 0) != 0;
#else
    const bool bBackedUp = Files.Copy(*Backup, *Destination, true, true, false, nullptr,
        EFileRead::EFR_None, EFileWrite::EFW_None) != COPY_OK;
#endif
    if (!bBackedUp)
    {
        Files.Delete(*Temporary, false, true, true);
        OutFailureReason = WriteReason;
        OutDetail = FString::Printf(TEXT("Cannot back up the player blueprint: %s"), *Backup);
        return false;
    }

    if (!ReplaceFile(Temporary, Destination))
    {
        Files.Delete(*Temporary, false, true, true);
        OutFailureReason = WriteReason;
        OutDetail = FString::Printf(TEXT("Cannot replace the player blueprint: %s"), *Destination);
        return false;
    }

    Files.Delete(*Temporary, false, true, true);
    return true;
}
}
