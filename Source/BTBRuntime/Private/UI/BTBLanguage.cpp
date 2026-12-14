// Share the saved language across game maps without changing the editor's culture.
#include "UI/BTBLanguage.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace BTB::UI
{
namespace
{
// Resident immutable dictionaries keep label pointers valid across settings changes.
struct FLanguageCatalog
{
    TMap<FString, TMap<FString, FString>> Tables;
    TArray<FString> Codes;
    FString Current = TEXT("en");

    FLanguageCatalog()
    {
        const FString Root = FPaths::ProjectContentDir() / TEXT("BTBText");
        TArray<FString> Files;
        IFileManager::Get().FindFiles(Files, *(Root / TEXT("*.json")), true, false);
        Files.Sort();
        for (const FString& File : Files)
        {
            FString Data;
            TSharedPtr<FJsonObject> Json;
            if (!FFileHelper::LoadFileToString(Data, *(Root / File)) ||
                !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data), Json) ||
                !Json.IsValid() || !Json->HasTypedField<EJson::String>(TEXT("_name")))
            {
                UE_LOG(LogTemp, Error, TEXT("Invalid language table: %s"), *File);
                continue;
            }
            const FString Code = FPaths::GetBaseFilename(File);
            Codes.Add(Code);
            auto& Table = Tables.Add(Code);
            for (const auto& Pair : Json->Values)
            {
                if (Pair.Value->Type == EJson::String)
                {
                    Table.Add(FString(Pair.Key), Pair.Value->AsString());
                }
            }
        }
        if (!Tables.Contains(Current))
        {
            UE_LOG(LogTemp, Error, TEXT("Missing English language table in %s"), *Root);
            Codes.Add(Current);
            Tables.Add(Current).Add(TEXT("_name"), Current);
        }
    }
};

FLanguageCatalog& Catalog()
{
    static FLanguageCatalog Instance;
    return Instance;
}
}

const TArray<FString>& Languages()
{
    return Catalog().Codes;
}

const FString& Language()
{
    return Catalog().Current;
}

FString NormalizeLanguage(const FString& Code)
{
    return Languages().Contains(Code) ? Code : FString(TEXT("en"));
}

FString NativeName(const FString& Code)
{
    return Catalog().Tables.FindChecked(NormalizeLanguage(Code)).FindChecked(TEXT("_name"));
}

void ApplyLanguage(const FString& Code)
{
    Catalog().Current = NormalizeLanguage(Code);
}

const TCHAR* FindLabel(const FString& Key)
{
    const auto& Tables = Catalog().Tables;
    const FString* Value = Tables.FindChecked(Language()).Find(Key);
    if (!Value)
    {
        Value = Tables.FindChecked(TEXT("en")).Find(Key);
    }
    return Value ? **Value : nullptr;
}

const TCHAR* Label(const TCHAR* Key)
{
    const auto* Value = FindLabel(Key);
    return Value ? Value : Key;
}
}
