// Player language for presentation strings only. File keys and input payloads stay invariant.
#pragma once

#include "CoreMinimal.h"

namespace BTB::UI
{
    BTBRUNTIME_API const TArray<FString>& Languages();
    BTBRUNTIME_API const FString& Language();
    BTBRUNTIME_API FString NormalizeLanguage(const FString& Code);
    BTBRUNTIME_API FString NativeName(const FString& Code);
    BTBRUNTIME_API void ApplyLanguage(const FString& Code);
    BTBRUNTIME_API const TCHAR* FindLabel(const FString& Key);
    BTBRUNTIME_API const TCHAR* Label(const TCHAR* Key);
}

#define BTB_LABEL(Key) BTB::UI::Label(TEXT(Key))
