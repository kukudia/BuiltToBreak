// Owns the editable default Enhanced Input context for one local player.
// Install is called by gameplay controllers; values are read after EnhancedPlayerInput processes the frame.
#pragma once

#include "Subsystems/LocalPlayerSubsystem.h"
#include "BTBInputProfile.generated.h"

class APlayerController;
class UInputMappingContext;
class UInputAction;

UCLASS()
class BUILTTOBREAK_API UBTBInputProfile : public ULocalPlayerSubsystem
{
    GENERATED_BODY()

public:
    static void Install(APlayerController& Controller);
    static float Read(const APlayerController& Controller, FName Action);
    static FVector ReadMovement(const APlayerController& Controller);

private:
    UPROPERTY(Transient)
    TObjectPtr<UInputMappingContext> Context;

    UPROPERTY(Transient)
    TMap<FName, TObjectPtr<UInputAction>> Actions;
};
