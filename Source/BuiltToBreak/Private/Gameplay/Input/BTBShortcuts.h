// Editable input mappings shared with the keyboard and mouse prompts.
#pragma once

#include "InputCoreTypes.h"

class UInputMappingContext;
class APlayerController;
struct FEnhancedActionKeyMapping;

namespace BTB::Keys
{
const UInputMappingContext* Context();
const FEnhancedActionKeyMapping* Mapping(FName Action, bool bNegative = false);
FKey Primary(FName Action, bool bNegative = false);
bool Held(const APlayerController& Controller, FName Action);
inline const FKey* const Slots[] = {&EKeys::One, &EKeys::Two, &EKeys::Three, &EKeys::Four,
    &EKeys::Five, &EKeys::Six, &EKeys::Seven, &EKeys::Eight};
}
