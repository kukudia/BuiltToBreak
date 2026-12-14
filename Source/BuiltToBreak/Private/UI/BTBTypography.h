// Use the same packaged typefaces for Slate and UMG, including user-authored Chinese names.
#pragma once

#include "Fonts/SlateFontInfo.h"
#include "Misc/Paths.h"

namespace BTB::UI
{
inline FSlateFontInfo Font(FName Face, int32 Size)
{
    static const auto Family = []()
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
    return FSlateFontInfo(Family, Size, Face);
}
}
