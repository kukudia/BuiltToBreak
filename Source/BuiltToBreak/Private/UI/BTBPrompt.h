// Resolve localized action tokens into keycaps for UMG and Canvas.
#pragma once

#include "CoreMinimal.h"

class AHUD;
class UFont;
class UWidget;
class UTextBlock;

namespace BTB::Prompt
{
UWidget* Wrap(UTextBlock* Source);
void Set(UTextBlock* Source, const FString& Text);
FString Plain(const FString& Text);
void Draw(AHUD& Hud, const FString& Text, FLinearColor Color, float X, float Y, UFont* Font,
    float Scale = 1.f, float MaxWidth = 0.f);
}
