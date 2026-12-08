// Cargo capacity, reservations, power-gated storage and the JSON codec shared with design saves.
#include "Salvage/Cargo.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

namespace BTB::Salvage
{
namespace
{
bool ReadJsonNumber(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, double& OutValue)
{
    const TSharedPtr<FJsonValue>* Value = Object->Values.Find(Key);
    return Value && (*Value)->Type == EJson::Number && (*Value)->TryGetNumber(OutValue) && FMath::IsFinite(OutValue);
}
}

bool FCargoItem::IsValid() const
{
    return Amount > 0 && (Kind != ECargoKind::SpecialPart || !ResourcePath.TrimStartAndEnd().IsEmpty());
}

FCargoItem FCargoItem::Copy(int32 Count) const
{
    FCargoItem Result = *this;
    Result.Amount = Count < 0 ? Amount : Count;
    return Result;
}

FString FCargoItem::KindToString(ECargoKind Kind)
{
    switch (Kind)
    {
    case ECargoKind::SpecialPart:
        return TEXT("SpecialPart");
    case ECargoKind::Coins:
        return TEXT("Coins");
    case ECargoKind::Technology:
        return TEXT("Technology");
    default:
        return TEXT("Coins");
    }
}

bool FCargoItem::KindFromString(const FString& Text, ECargoKind& OutKind)
{
    if (Text.Equals(TEXT("SpecialPart"), ESearchCase::CaseSensitive))
    {
        OutKind = ECargoKind::SpecialPart;
        return true;
    }
    if (Text.Equals(TEXT("Coins"), ESearchCase::CaseSensitive))
    {
        OutKind = ECargoKind::Coins;
        return true;
    }
    if (Text.Equals(TEXT("Technology"), ESearchCase::CaseSensitive))
    {
        OutKind = ECargoKind::Technology;
        return true;
    }
    return false;
}

FCargoHold::FCargoHold(ECargoKind InKind, int32 InCapacity, bool bInRequiresPower)
    : Kind(InKind)
    , Capacity(FMath::Max(1, InCapacity))
    , bRequiresPower(bInRequiresPower)
{
}

int32 FCargoHold::GetUsed() const
{
    int32 Total = 0;
    for (const FCargoItem& Item : Contents)
    {
        Total += FMath::Max(0, Item.Amount);
    }
    return Total;
}

bool FCargoHold::CanReceive(const FCargoItem& Item, const FString& ReservationId) const
{
    int32 Reserved = 0;
    for (const FString& Existing : Reservations)
    {
        if (ReservationId.IsEmpty() || !Existing.Equals(ReservationId, ESearchCase::CaseSensitive))
        {
            ++Reserved;
        }
    }

    // Reservation deliberately precedes power: an unpowered free hold must still be discoverable so a bot can
    // claim a drop and only fail at Store.
    return Item.IsValid() && Item.Kind == Kind && !bReleased && GetFree() > Reserved;
}

bool FCargoHold::Reserve(const FCargoItem& Item, const FString& DropId)
{
    if (DropId.IsEmpty() || !CanReceive(Item, DropId))
    {
        return false;
    }

    Reservations.Add(DropId);
    return true;
}

void FCargoHold::ReleaseReservation(const FString& DropId)
{
    Reservations.Remove(DropId);
}

void FCargoHold::AddChecked(const FCargoItem& Item, int32 Count)
{
    if (Count <= 0)
    {
        return;
    }

    if (Kind == ECargoKind::SpecialPart)
    {
        for (int32 Index = 0; Index < Count; ++Index)
        {
            Contents.Add(Item.Copy(1));
        }
        return;
    }

    if (Contents.Num() > 0)
    {
        Contents[0].Amount += Count;
    }
    else
    {
        Contents.Add(Item.Copy(Count));
    }
}

int32 FCargoHold::Store(const FCargoItem& Item, const FString& ReservationId)
{
    if (!CanReceive(Item, ReservationId) || !IsOperational())
    {
        return 0;
    }

    const int32 Count = FMath::Min(GetFree(), Item.Amount);
    if (Count <= 0)
    {
        return 0;
    }

    AddChecked(Item, Count);
    ++Revision;
    return Count;
}

TArray<FCargoItem> FCargoHold::Capture() const
{
    TArray<FCargoItem> Result;
    Result.Reserve(Contents.Num());
    for (const FCargoItem& Item : Contents)
    {
        if (Item.IsValid())
        {
            Result.Add(Item.Copy());
        }
    }
    return Result;
}

void FCargoHold::Restore(const TArray<FCargoItem>& Items)
{
    Contents.Reset();
    bReleased = false;
    for (const FCargoItem& Item : Items)
    {
        if (!Item.IsValid() || Item.Kind != Kind || GetFree() <= 0)
        {
            continue;
        }

        AddChecked(Item, FMath::Min(GetFree(), Item.Amount));
    }
    ++Revision;
}

void FCargoHold::ReleaseContents(TFunctionRef<void(const FCargoItem&)> SpawnLoot)
{
    if (bReleased)
    {
        return;
    }

    bReleased = true;
    for (const FCargoItem& Item : Contents)
    {
        if (Item.IsValid())
        {
            SpawnLoot(Item.Copy());
        }
    }
    Contents.Reset();
    Reservations.Reset();
    ++Revision;
}

bool CargoItemFromJson(const TSharedPtr<FJsonObject>& Object, FCargoItem& OutItem, FString& OutError)
{
    if (!Object)
    {
        OutError = TEXT("Cargo entry is not an object");
        return false;
    }

    FCargoItem Item;
    const TSharedPtr<FJsonValue>* KindValue = Object->Values.Find(TEXT("kind"));
    if (!KindValue)
    {
        OutError = TEXT("Cargo entry has no kind");
        return false;
    }

    if ((*KindValue)->Type == EJson::Number)
    {
        double KindNumber = 0;
        if (!(*KindValue)->TryGetNumber(KindNumber) || !FMath::IsFinite(KindNumber) ||
            KindNumber < 0 || KindNumber > 2 || FMath::FloorToDouble(KindNumber) != KindNumber)
        {
            OutError = TEXT("Cargo kind must be 0..2");
            return false;
        }
        Item.Kind = static_cast<ECargoKind>(static_cast<uint8>(KindNumber));
    }
    else if ((*KindValue)->Type == EJson::String)
    {
        FString KindText;
        if (!(*KindValue)->TryGetString(KindText) || !FCargoItem::KindFromString(KindText, Item.Kind))
        {
            OutError = TEXT("Unknown cargo kind name");
            return false;
        }
    }
    else
    {
        OutError = TEXT("Cargo kind must be a number or name");
        return false;
    }

    const TSharedPtr<FJsonValue>* PathValue = Object->Values.Find(TEXT("resourcePath"));
    if (PathValue && (*PathValue)->Type != EJson::Null && !(*PathValue)->TryGetString(Item.ResourcePath))
    {
        OutError = TEXT("Cargo resourcePath must be a string");
        return false;
    }

    double Amount = 0;
    if (!ReadJsonNumber(Object, TEXT("amount"), Amount) || Amount < 1 || Amount > MAX_int32 ||
        FMath::FloorToDouble(Amount) != Amount)
    {
        OutError = TEXT("Cargo amount must be a positive integer");
        return false;
    }
    Item.Amount = static_cast<int32>(Amount);

    if (!Item.IsValid())
    {
        OutError = TEXT("Cargo entry is invalid for its kind");
        return false;
    }

    OutItem = MoveTemp(Item);
    OutError.Reset();
    return true;
}

TSharedPtr<FJsonValue> CargoItemToJson(const FCargoItem& Item)
{
    auto Object = MakeShared<FJsonObject>();
    Object->SetNumberField(TEXT("kind"), static_cast<double>(static_cast<uint8>(Item.Kind)));
    Object->SetStringField(TEXT("resourcePath"), Item.ResourcePath);
    Object->SetNumberField(TEXT("amount"), Item.Amount);
    return MakeShared<FJsonValueObject>(Object);
}

bool CargoArrayFromJson(const TArray<TSharedPtr<FJsonValue>>& Values, TArray<FCargoItem>& OutItems,
    FString& OutError)
{
    if (Values.Num() > MaximumCargoEntries)
    {
        OutError = TEXT("Cargo list exceeds the 4096 entry limit");
        return false;
    }

    TArray<FCargoItem> Items;
    Items.Reserve(Values.Num());
    for (int32 Index = 0; Index < Values.Num(); ++Index)
    {
        const TSharedPtr<FJsonObject>* Object = nullptr;
        FCargoItem Item;
        if (!Values[Index]->TryGetObject(Object) || !CargoItemFromJson(*Object, Item, OutError))
        {
            OutError = FString::Printf(TEXT("Cargo entry %d: %s"), Index, *OutError);
            return false;
        }
        Items.Add(MoveTemp(Item));
    }

    OutItems = MoveTemp(Items);
    OutError.Reset();
    return true;
}

TArray<TSharedPtr<FJsonValue>> CargoArrayToJson(const TArray<FCargoItem>& Items)
{
    TArray<TSharedPtr<FJsonValue>> Values;
    Values.Reserve(Items.Num());
    for (const FCargoItem& Item : Items)
    {
        if (Item.IsValid())
        {
            Values.Add(CargoItemToJson(Item));
        }
    }
    return Values;
}
}
