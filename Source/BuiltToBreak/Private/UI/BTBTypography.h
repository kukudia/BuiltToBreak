// Use the same packaged typefaces for Slate and UMG, including user-authored Chinese names.
#pragma once

#include "Fonts/SlateFontInfo.h"
#include "Misc/Paths.h"

namespace BTB::UI
{
inline const TSharedRef<FCompositeFont>& Family()
{
    static const auto Cached = []()
    {
        auto Result = MakeShared<FCompositeFont>();
        for (const FString& Weight : {FString(TEXT("Regular")), FString(TEXT("Bold"))})
        {
            auto& Entry = Result->DefaultTypeface.Fonts.AddDefaulted_GetRef();
            Entry.Name = FName(*Weight);
            Entry.Font = FFontData(FPaths::ProjectContentDir() / TEXT("Slate/Fonts") / (TEXT("NotoSansSC-") + Weight + TEXT(".ttf")),
                EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
        }
        return Result;
    }();
    return Cached;
}

inline FSlateFontInfo Font(FName Face, int32 Size)
{
    return FSlateFontInfo(BTB::UI::Family(), Size, Face);
}
}
