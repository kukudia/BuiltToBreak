#include "UI/BTBUIStyle.h"

UBTBUISettings::UBTBUISettings()
{
    CategoryName = TEXT("Game");
    SectionName = TEXT("BTB UI");
}

const UBTBUISettings& UBTBUISettings::Get()
{
    return *GetDefault<UBTBUISettings>();
}
