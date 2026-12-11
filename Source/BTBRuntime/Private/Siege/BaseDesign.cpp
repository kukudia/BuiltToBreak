// Validates the modules, objective and bays of a deployable base design.
#include "Siege/BaseDesign.h"

namespace BTB::Siege
{
bool ValidateBaseDesign(const Design::FDesignDocument& Document, const Design::FDesignCatalog& Catalog,
    TArray<FHangarPlacement>& OutHangars, FString& OutReason)
{
    if (Document.bOutpost || Document.CorePartId.TrimStartAndEnd().IsEmpty())
    {
        OutReason = TEXT("Choose a base with one designated core.");
        return false;
    }
    const auto& Foundation = Document.Foundation;
    if (!Foundation.IsSet() || !FMath::IsFinite(Foundation->WidthM) || !FMath::IsFinite(Foundation->LengthM) ||
        !FMath::IsFinite(Foundation->OffsetXM) || !FMath::IsFinite(Foundation->OffsetZM) ||
        Foundation->WidthM <= 0.0 || Foundation->LengthM <= 0.0)
    {
        OutReason = TEXT("A base needs a positive foundation footprint and finite offsets.");
        return false;
    }

    int32 CoreCount = 0;
    int32 DedicatedCoreCount = 0;
    TArray<FHangarPlacement> Hangars;
    for (const Design::FDesignPart& Part : Document.Parts)
    {
        const auto* Definition = Catalog.FindByPredicate(
            [&Part](const Design::FDesignPartDefinition& Entry) { return Entry.Id == Part.TypeId; });
        if (!Definition || Definition->bCockpit)
        {
            OutReason = FString::Printf(TEXT("Unsupported building module: %s"), *Part.Id);
            return false;
        }
        if (Definition->bBaseCore)
        {
            ++DedicatedCoreCount;
            if (DedicatedCoreCount != 1 || Part.Id != Document.CorePartId)
            {
                OutReason = TEXT("A dedicated Base Core must be the only base objective.");
                return false;
            }
        }
        if (Part.Id.Equals(Document.CorePartId, ESearchCase::CaseSensitive))
        {
            if (Definition->bHangar || Definition->MaxDurability <= 0.0f)
            {
                OutReason = TEXT("The core must be a destructible building module.");
                return false;
            }
            ++CoreCount;
        }
        if (Definition->bHangar)
        {
            const FVector Size = Part.LocalTransform.GetScale3D();
            if (Size.ContainsNaN() || Size.GetMin() < 1.0 || Size.GetMax() > 64.0 ||
                Size != FVector(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y), FMath::RoundToInt(Size.Z)))
            {
                OutReason = FString::Printf(TEXT("Invalid hangar dimensions: %s"), *Part.Id);
                return false;
            }
            Hangars.Add({Part.Id, FHangarSize::FromDesignGrid(FIntVector(Size.X, Size.Y, Size.Z)),
                Part.LocalTransform.GetRotation(), Part.HangarEntrance.Get(Siege::EHangarEntrance::Front)});
        }
    }
    if (CoreCount != 1)
    {
        OutReason = TEXT("The designated base core must identify exactly one part.");
        return false;
    }
    if (Hangars.IsEmpty())
    {
        OutReason = TEXT("A base needs at least one hangar.");
        return false;
    }
    if (!ValidateHangars(Hangars, {}, OutReason))
    {
        return false;
    }
    OutHangars = MoveTemp(Hangars);
    return true;
}
}
