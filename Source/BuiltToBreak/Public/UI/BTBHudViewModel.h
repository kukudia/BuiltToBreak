// Formats the HUD snapshot into stable text and normalized bar values; no engine world access.
#pragma once

#include "CoreMinimal.h"
#include "UI/BTBHudTypes.h"
#include "UI/BTBViewModel.h"
#include "BTBHudViewModel.generated.h"

UCLASS()
class BUILTTOBREAK_API UBTBHudViewModel : public UBTBViewModel
{
    GENERATED_BODY()

public:
    void Refresh(const FBTBHudSnapshot& InSnapshot);
    const FBTBHudSnapshot& GetSnapshot() const { return Snapshot; }

    float GetHullFraction() const;
    FText GetHullText() const;
    FText GetTargetsText() const;
    FText GetHoverText() const;
    FText GetTargetText() const;
    FText GetBannerText() const;
    FText GetPromptText() const;
    bool IsBannerVisible() const;

private:
    FBTBHudSnapshot Snapshot;
};
