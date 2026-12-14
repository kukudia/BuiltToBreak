// Keep presentation culture separate from Unreal Editor and persistent Design identifiers.
#include "UI/BTBLanguage.h"

#include "Engine/Engine.h"
#include "UI/BTBLocalizationSubsystem.h"

const FString& FBTBLocalizationRow::Translation(const FString& Code) const
{
    return Code == TEXT("zh-Hans") && !SimplifiedChinese.IsEmpty() ? SimplifiedChinese : English;
}

void UBTBLocalizationSubsystem::SetLanguage(const FString& Code)
{
    CurrentLanguage = BTB::UI::NormalizeLanguage(Code);
}

const FBTBLocalizationRow* UBTBLocalizationSubsystem::FindRow(FName Key)
{
    // Keep the asset resident, but consult its current row map after editor changes.
    if (!bLoadAttempted)
    {
        bLoadAttempted = true;
        Table = LoadObject<UDataTable>(nullptr, TablePath);
        if (!Table || Table->GetRowStruct() != FBTBLocalizationRow::StaticStruct())
        {
            Table = nullptr;
            UE_LOG(LogTemp, Error, TEXT("Missing or incompatible translation table: %s"), TablePath);
        }
    }
    return Table ? Table->FindRow<FBTBLocalizationRow>(Key, TEXT("BTB UI"), false) : nullptr;
}

namespace BTB::UI
{
namespace
{
UBTBLocalizationSubsystem* Localization()
{
    return GEngine ? GEngine->GetEngineSubsystem<UBTBLocalizationSubsystem>() : nullptr;
}
}

const TArray<FString>& Languages()
{
    static const TArray<FString> Codes{TEXT("en"), TEXT("zh-Hans")};
    return Codes;
}

const FString& Language()
{
    auto* Subsystem = Localization();
    return Subsystem ? Subsystem->Language() : Languages()[0];
}

FString NormalizeLanguage(const FString& Code)
{
    return Languages().Contains(Code) ? Code : Languages()[0];
}

FString NativeName(const FString& Code)
{
    auto* Subsystem = Localization();
    const auto* Row = Subsystem ? Subsystem->FindRow(TEXT("_name")) : nullptr;
    const FString Normalized = NormalizeLanguage(Code);
    return Row ? Row->Translation(Normalized) : Normalized;
}

void ApplyLanguage(const FString& Code)
{
    if (auto* Subsystem = Localization())
    {
        Subsystem->SetLanguage(Code);
    }
}

const TCHAR* FindLabel(const FString& Key)
{
    auto* Subsystem = Localization();
    const auto* Row = Subsystem ? Subsystem->FindRow(FName(*Key)) : nullptr;
    if (!Row)
    {
        return nullptr;
    }
    const FString& Value = Row->Translation(Subsystem->Language());
    return Value.IsEmpty() ? nullptr : *Value;
}

const TCHAR* Label(const TCHAR* Key)
{
    const auto* Value = FindLabel(Key);
    return Value ? Value : Key;
}
}
