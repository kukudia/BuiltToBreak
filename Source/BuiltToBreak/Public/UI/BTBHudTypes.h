// One frame of data the HUD needs. Built by the player controller from the mission and fed to the view model.
#pragma once

#include "CoreMinimal.h"
#include "BTBHudTypes.generated.h"

USTRUCT(BlueprintType)
struct BUILTTOBREAK_API FBTBHudSnapshot
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) float HullCurrent = 0.0f;
    UPROPERTY(BlueprintReadOnly) float HullMax = 0.0f;
    UPROPERTY(BlueprintReadOnly) int32 TargetsDestroyed = 0;
    UPROPERTY(BlueprintReadOnly) int32 TargetsToWin = 3;
    UPROPERTY(BlueprintReadOnly) float TargetDistanceM = 0.0f;
    UPROPERTY(BlueprintReadOnly) float TargetHullFraction = 0.0f;
    UPROPERTY(BlueprintReadOnly) bool bHasTarget = false;
    UPROPERTY(BlueprintReadOnly) bool bTargetLocked = false;
    UPROPERTY(BlueprintReadOnly) bool bHoverPowered = false;
    UPROPERTY(BlueprintReadOnly) bool bCockpitDestroyed = false;
    UPROPERTY(BlueprintReadOnly) bool bMissionComplete = false;
    UPROPERTY(BlueprintReadOnly) bool bPaused = false;
};
