// Ports Unity's CargoItem/CargoHold: typed cargo capacity, loot reservations and power-gated storage.
// The hold owns no actors and no power network; the world layer sets IsOperational from its unit.
#pragma once

#include "CoreMinimal.h"

class FJsonObject;
class FJsonValue;

namespace BTB::Salvage
{
// Unity serializes CargoKind as an integer (SpecialPart 0, Coins 1, Technology 2). Keep the same values so
// designs written by the Unity build stay readable; the new names are only a code-level convenience.
enum class ECargoKind : uint8
{
    SpecialPart = 0,
    Coins = 1,
    Technology = 2
};

struct BTBRUNTIME_API FCargoItem
{
    ECargoKind Kind = ECargoKind::Coins;
    FString ResourcePath;
    int32 Amount = 1;

    // Special parts are useless without their source path; every kind needs a positive amount.
    bool IsValid() const;
    FCargoItem Copy(int32 Count = INDEX_NONE) const;

    static FString KindToString(ECargoKind Kind);
    static bool KindFromString(const FString& Text, ECargoKind& OutKind);
};

// A single hold mirrors CargoHold.cs. Reservations are identified by loot-drop id instead of a UObject so the
// core stays independent of the world actor that owns the drop.
class BTBRUNTIME_API FCargoHold
{
public:
    FCargoHold() = default;
    FCargoHold(ECargoKind InKind, int32 InCapacity, bool bInRequiresPower = true);

    ECargoKind GetKind() const { return Kind; }
    int32 GetCapacity() const { return FMath::Max(1, Capacity); }
    int32 GetUsed() const;
    int32 GetFree() const { return FMath::Max(0, GetCapacity() - GetUsed()); }
    int32 GetRevision() const { return Revision; }
    const TArray<FCargoItem>& GetContents() const { return Contents; }
    bool RequiresPower() const { return bRequiresPower; }
    bool IsReleased() const { return bReleased; }

    // The owner refreshes this every tick from its unit's simulation and power state.
    void SetOperational(bool bInOperational) { bOperational = bInOperational; }
    bool IsOperational() const { return bOperational && !bReleased; }

    // Reservation deliberately ignores power, matching the source: an idle hold must still be discoverable and
    // the actual Store call enforces power. A reservation occupies one slot regardless of packet amount.
    bool CanReceive(const FCargoItem& Item, const FString& ReservationId = FString()) const;
    bool Reserve(const FCargoItem& Item, const FString& DropId);
    void ReleaseReservation(const FString& DropId);
    bool IsReservedBy(const FString& DropId) const { return Reservations.Contains(DropId); }
    int32 GetReservedCount() const { return Reservations.Num(); }

    // Transfers at most Free items and returns the stored count. Zero means the hold rejected the packet.
    int32 Store(const FCargoItem& Item, const FString& ReservationId = FString());

    TArray<FCargoItem> Capture() const;
    // Replaces contents, dropping items of the wrong kind or beyond capacity. Clears the released latch.
    void Restore(const TArray<FCargoItem>& Items);

    // Explicit destruction only. Scene unload and blueprint reload must never spawn loot.
    void ReleaseContents(TFunctionRef<void(const FCargoItem&)> SpawnLoot);
    void MarkReleased() { bReleased = true; }

private:
    void AddChecked(const FCargoItem& Item, int32 Count);

    ECargoKind Kind = ECargoKind::Coins;
    int32 Capacity = 8;
    bool bRequiresPower = true;
    bool bOperational = true;
    bool bReleased = false;
    int32 Revision = 0;
    TArray<FCargoItem> Contents;
    TSet<FString> Reservations;
};

// Cargo arrays share the Unity field names inside every BlockData row. Decoding accepts both numeric kinds
// (Unity JsonUtility output) and the enum names used by hand-authored fixtures.
BTBRUNTIME_API bool CargoItemFromJson(const TSharedPtr<FJsonObject>& Object, FCargoItem& OutItem, FString& OutError);
BTBRUNTIME_API TSharedPtr<FJsonValue> CargoItemToJson(const FCargoItem& Item);
// Rejects malformed arrays as a whole so a damaged save never partially replaces a hold.
BTBRUNTIME_API bool CargoArrayFromJson(const TArray<TSharedPtr<FJsonValue>>& Values,
    TArray<FCargoItem>& OutItems, FString& OutError);
BTBRUNTIME_API TArray<TSharedPtr<FJsonValue>> CargoArrayToJson(const TArray<FCargoItem>& Items);

// Unity's BlueprintStructureValidation rejects cargo lists above 4096 entries.
inline constexpr int32 MaximumCargoEntries = 4096;
}
