// Persisted player settings for the production pause overlay.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "BTBGameSettings.generated.h"

UCLASS()
class BUILTTOBREAK_API UBTBGameSettings : public USaveGame
{
    GENERATED_BODY()

public:
    // 1.0 is the authored mix; the audio device accepts a transient primary volume.
    UPROPERTY(BlueprintReadWrite, Category = "Settings")
    float MasterVolume = 1.0f;

    // Multiplier on the exploration camera's mouse-to-yaw gain.
    UPROPERTY(BlueprintReadWrite, Category = "Settings")
    float MouseSensitivity = 1.0f;

    static const TCHAR* DefaultSlot();
    static UBTBGameSettings* LoadOrCreate(const FString& Slot = DefaultSlot());
    bool Save(const FString& Slot = DefaultSlot()) const;
    // Uses the audio subsystem's master bus when the world owns one, else the audio device volume.
    void Apply(UWorld* World) const;
};
