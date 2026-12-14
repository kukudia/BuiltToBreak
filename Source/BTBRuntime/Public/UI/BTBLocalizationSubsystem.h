// The table owns both translations. Row names are the stable UI keys.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Subsystems/EngineSubsystem.h"
#include "BTBLocalizationSubsystem.generated.h"

USTRUCT(BlueprintType)
struct BTBRUNTIME_API FBTBLocalizationRow : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Translation", meta=(MultiLine=true))
    FString English;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Translation", meta=(MultiLine=true))
    FString SimplifiedChinese;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Translation", meta=(MultiLine=true))
    FString Notes;

    const FString& Translation(const FString& Code) const;
};

// The game has one display language across map changes, independent of editor culture.
UCLASS()
class BTBRUNTIME_API UBTBLocalizationSubsystem : public UEngineSubsystem
{
    GENERATED_BODY()

public:
    static constexpr const TCHAR* TablePath = TEXT("/Game/BTB/Data/UI/DT_Localization.DT_Localization");
    const FBTBLocalizationRow* FindRow(FName Key);
    const FString& Language() const { return CurrentLanguage; }
    void SetLanguage(const FString& Code);

private:
    UPROPERTY(Transient)
    TObjectPtr<UDataTable> Table;

    FString CurrentLanguage = TEXT("en");
    bool bLoadAttempted = false;
};
