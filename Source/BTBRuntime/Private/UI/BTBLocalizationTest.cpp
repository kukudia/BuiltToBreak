// Validate the editable table against the actual UI call sites, including reordered parameters.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "UI/BTBLocalizationSubsystem.h"
#include "UI/BTBLanguage.h"
#include "HAL/FileManager.h"
#include "Internationalization/Regex.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
bool ReadParameters(const FString& Value, TArray<FString>& Tokens)
{
    if (Value.TrimStartAndEnd().IsEmpty())
    {
        return false;
    }
    for (int32 I = 0; I < Value.Len(); ++I)
    {
        if (Value[I] == '}')
        {
            return false;
        }
        if (Value[I] == '{')
        {
            const int32 Start = ++I;
            while (I < Value.Len() && FChar::IsDigit(Value[I]))
            {
                ++I;
            }
            if (I == Start || I >= Value.Len() || Value[I] != '}')
            {
                return false;
            }
            Tokens.Add(Value.Mid(Start, I - Start));
        }
    }
    Tokens.Sort();
    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBLocalizationTableTest, "BTB.Editor.LocalizationTable",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBLocalizationTableTest::RunTest(const FString&)
{
    // Exercise the first lookup before any explicit test-side load.
    TestNotNull(TEXT("Language names are available"), BTB::UI::FindLabel(TEXT("_name")));
    const auto* Table = LoadObject<UDataTable>(nullptr, UBTBLocalizationSubsystem::TablePath);
    if (!TestTrue(TEXT("Expected a bilingual DataTable"), Table && Table->GetRowStruct() == FBTBLocalizationRow::StaticStruct()))
    {
        return false;
    }
    Table->ForeachRow<FBTBLocalizationRow>(TEXT("Check UI translations"), [this](FName Key, const FBTBLocalizationRow& Row)
    {
        TArray<FString> English;
        TArray<FString> Chinese;
        if (!ReadParameters(Row.English, English) || !ReadParameters(Row.SimplifiedChinese, Chinese) || English != Chinese)
        {
            AddError(TEXT("Empty translation or invalid parameters in ") + Key.ToString());
        }
    });

    TArray<FString> Files;
    for (const auto* Extension : {TEXT("*.cpp"), TEXT("*.h")})
    {
        IFileManager::Get().FindFilesRecursive(Files, *FPaths::GameSourceDir(), Extension, true, false, false);
    }
    const FRegexPattern LabelPattern(TEXT("BTB_LABEL\\s*\\(\\s*\"([^\"]+)\""));
    int32 References = 0;
    for (const auto& File : Files)
    {
        FString Source;
        if (!FFileHelper::LoadFileToString(Source, *File))
        {
            AddError(TEXT("Cannot read ") + File);
            continue;
        }
        FRegexMatcher Matcher(LabelPattern, Source);
        while (Matcher.FindNext())
        {
            ++References;
            const FString Key = Matcher.GetCaptureGroup(1);
            if (!Table->GetRowMap().Contains(FName(*Key)))
            {
                AddError(File + TEXT(" references missing translation ") + Key);
            }
        }
    }
    AddInfo(FString::Printf(TEXT("Checked %d bilingual rows and %d references"), Table->GetRowMap().Num(), References));
    TestTrue(TEXT("Found UI call sites"), References > 0);
    FBTBLocalizationRow Partial;
    Partial.English = TEXT("Fallback");
    TestEqual(TEXT("Empty Chinese falls back to English"), Partial.Translation(TEXT("zh-Hans")), Partial.English);
    TestEqual(TEXT("Unknown language falls back to English"), BTB::UI::NormalizeLanguage(TEXT("unknown")), FString(TEXT("en")));
    TestEqual(TEXT("Missing label exposes key"), FString(BTB::UI::Label(TEXT("Missing.Test"))), FString(TEXT("Missing.Test")));
    return true;
}
#endif
