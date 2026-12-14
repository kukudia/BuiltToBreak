// Share the saved language across game maps without changing the editor's culture.
#include "UI/BTBLanguage.h"

namespace BTB::UI
{
namespace
{
bool bChinese = false;
}

bool Chinese()
{
    return bChinese;
}

void ApplyLanguage(const FString& Language)
{
    bChinese = Language == TEXT("zh-Hans");
}
}
