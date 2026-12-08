#include "Input/InputFrame.h"

namespace BTB::Input
{
bool FInputFrame::HasButton(EInputButton Button) const
{
    return (Buttons & static_cast<uint16>(Button)) != 0;
}

void FInputFrame::SetButton(EInputButton Button, bool bPressed)
{
    if (bPressed)
    {
        Buttons |= static_cast<uint16>(Button);
    }
    else
    {
        Buttons &= ~static_cast<uint16>(Button);
    }
}

FVector2D FInputFrame::GetMoveAxis() const
{
    return FVector2D(Dequantize(MoveX), Dequantize(MoveY));
}

FVector2D FInputFrame::GetLookAxis() const
{
    return FVector2D(Dequantize(LookX), Dequantize(LookY));
}

float FInputFrame::GetThrottle01() const
{
    return static_cast<float>(Throttle) / 255.0f;
}

int8 FInputFrame::Quantize(float Value)
{
    const float Clamped = FMath::Clamp(Value, -1.0f, 1.0f);
    // 127 mirrors negatives; both ends stay symmetric and round trip exactly.
    return static_cast<int8>(FMath::RoundToInt(Clamped * 127.0f));
}

uint8 FInputFrame::QuantizeThrottle(float Value)
{
    return static_cast<uint8>(FMath::RoundToInt(FMath::Clamp(Value, 0.0f, 1.0f) * 255.0f));
}

float FInputFrame::Dequantize(int8 Value)
{
    return static_cast<float>(Value) / 127.0f;
}

FInputFrame FInputFrame::FromAnalog(float MoveX, float MoveY, float LookX, float LookY, float Throttle,
    uint16 Buttons, EInputMode Mode)
{
    FInputFrame Frame;
    Frame.MoveX = Quantize(MoveX);
    Frame.MoveY = Quantize(MoveY);
    Frame.LookX = Quantize(LookX);
    Frame.LookY = Quantize(LookY);
    Frame.Throttle = QuantizeThrottle(Throttle);
    Frame.Buttons = Buttons;
    Frame.Mode = static_cast<uint8>(Mode);
    return Frame;
}

void FInputRing::Reset()
{
    NewestIndex = 0;
    Count = 0;
    for (FInputFrame& Frame : Frames)
    {
        Frame = FInputFrame();
    }
}

void FInputRing::Push(const FInputFrame& Frame)
{
    NewestIndex = (NewestIndex + 1) % Depth;
    Frames[NewestIndex] = Frame;
    Count = FMath::Min(Count + 1, Depth);
}

bool FInputRing::GetDelayed(int32 FrameAge, FInputFrame& OutFrame) const
{
    if (FrameAge < 0 || FrameAge >= Depth || Count <= FrameAge)
    {
        return false;
    }
    const int32 Index = (NewestIndex - FrameAge + Depth) % Depth;
    OutFrame = Frames[Index];
    return true;
}
}
