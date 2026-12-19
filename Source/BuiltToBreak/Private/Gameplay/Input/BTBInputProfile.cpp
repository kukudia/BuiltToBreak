// Installs IMC_Default without replacing other contexts. Mapping assets own keys and axis signs.
#include "Gameplay/Input/BTBInputProfile.h"

#include "EnhancedInputSubsystems.h"
#include "Gameplay/Input/BTBShortcuts.h"
#include "InputModifiers.h"
#include "EnhancedPlayerInput.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"

void UBTBInputProfile::Install(APlayerController& Controller)
{
    ULocalPlayer* Player = Controller.GetLocalPlayer();
    auto* Profile = Player ? Player->GetSubsystem<UBTBInputProfile>() : nullptr;
    auto* Input = Player ? Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
    if (!Profile || !Input)
    {
        return;
    }
    if (!Profile->Context)
    {
        Profile->Context = const_cast<UInputMappingContext*>(BTB::Keys::Context());
        if (!ensureMsgf(Profile->Context, TEXT("Missing baked BTB input profile")))
        {
            return;
        }
        for (const FEnhancedActionKeyMapping& Mapping : Profile->Context->GetMappings())
        {
            if (Mapping.Action)
            {
                Profile->Actions.Add(Mapping.Action->GetFName(), const_cast<UInputAction*>(Mapping.Action.Get()));
            }
        }
    }
    if (!Input->HasMappingContext(Profile->Context))
    {
        Input->AddMappingContext(Profile->Context, 0);
    }
}

float UBTBInputProfile::Read(const APlayerController& Controller, FName Action)
{
    const ULocalPlayer* Player = Controller.GetLocalPlayer();
    const auto* Profile = Player ? Player->GetSubsystem<UBTBInputProfile>() : nullptr;
    const auto* Input = Cast<UEnhancedPlayerInput>(Controller.PlayerInput);
    const auto* Found = Profile ? Profile->Actions.Find(Action) : nullptr;
    if (!Input || !Found)
    {
        return 0.0f;
    }
    return FMath::Clamp(Input->GetActionValue(*Found).Get<float>(), -1.0f, 1.0f);
}

FVector UBTBInputProfile::ReadMovement(const APlayerController& Controller)
{
    return FVector(Read(Controller, TEXT("IA_Forward")), Read(Controller, TEXT("IA_Right")),
        Read(Controller, TEXT("IA_Lift")));
}

namespace BTB::Keys
{
const UInputMappingContext* Context()
{
    static TWeakObjectPtr<UInputMappingContext> Cached;
    if (!Cached.IsValid())
    {
        Cached = LoadObject<UInputMappingContext>(nullptr, TEXT("/Game/BTB/Input/IMC_Default.IMC_Default"));
    }
    return Cached.Get();
}

const FEnhancedActionKeyMapping* Mapping(FName Action, bool bNegative)
{
    const auto* Asset = Context();
    if (!Asset)
    {
        return nullptr;
    }
    for (const auto& Entry : Asset->GetMappings())
    {
        if (Entry.Action && Entry.Action->GetFName() == Action && Entry.Key.IsValid() &&
            Entry.Modifiers.ContainsByPredicate([](const auto& Modifier)
            {
                return Cast<UInputModifierNegate>(Modifier.Get()) != nullptr;
            }) == bNegative)
        {
            return &Entry;
        }
    }
    return nullptr;
}

FKey Primary(FName Action, bool bNegative)
{
    const auto* Entry = Mapping(Action, bNegative);
    return Entry ? Entry->Key : FKey();
}

bool Held(const APlayerController& Controller, FName Action)
{
    const auto* Asset = Context();
    if (Asset)
    {
        for (const auto& Entry : Asset->GetMappings())
        {
            if (Entry.Action && Entry.Action->GetFName() == Action && Controller.IsInputKeyDown(Entry.Key))
            {
                return true;
            }
        }
    }
    return false;
}
}
