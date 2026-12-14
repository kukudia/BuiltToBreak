// Player language for presentation strings only. File keys and input payloads stay invariant.
#pragma once

#include "CoreMinimal.h"

namespace BTB::UI
{
    BTBRUNTIME_API bool Chinese();
    BTBRUNTIME_API void ApplyLanguage(const FString& Language);
}

// Keep literal formats in both branches so UE validates the arguments in both languages.
#define BTB_TEXT(English, ChineseText) (BTB::UI::Chinese() ? TEXT(ChineseText) : TEXT(English))
#define BTB_FORMAT(English, ChineseText, ...) \
    (BTB::UI::Chinese() ? FString::Printf(TEXT(ChineseText), __VA_ARGS__) : FString::Printf(TEXT(English), __VA_ARGS__))
