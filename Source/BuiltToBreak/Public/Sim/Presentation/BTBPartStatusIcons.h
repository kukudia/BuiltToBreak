// Defines the editable icon palette shared by diagnostic HUDs and widgets.
#pragma once

#include "Engine/DataAsset.h"
#include "Engine/Texture2D.h"
#include "BTBPartStatusIcons.generated.h"

UENUM(BlueprintType)
enum class EBTBPartStatus : uint8
{
    Broken,
    Damaged,
    NoConnection,
    NoPower,
    UnderPower
};

UCLASS(BlueprintType)
class UBTBPartStatusIcons : public UDataAsset
{
    GENERATED_BODY()

public:
    static constexpr const TCHAR* PackagePath = TEXT("/Game/BTB/UI/Status/DA_PartStatusIcons");

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Diagnostics")
    TMap<EBTBPartStatus, TObjectPtr<UTexture2D>> Icons;
};
