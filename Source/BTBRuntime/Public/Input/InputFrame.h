// Quantized per-unit input frame shared by the player, AI and replay paths (Q10/Q11).
#pragma once

#include "CoreMinimal.h"

namespace BTB::Input
{
// Input frame layout is a replay and telemetry contract; fields are fixed-width and 8 bytes total.
enum class EInputMode : uint8
{
    Gameplay = 0,
    Build = 1,
};

enum class EInputButton : uint16
{
    None = 0,
    Hover = 1 << 0,
    LiftUp = 1 << 1,
    LiftDown = 1 << 2,
    Fire = 1 << 3,
    Brake = 1 << 4,
    Boost = 1 << 5,
    Interact = 1 << 6,
    RollLeft = 1 << 7,
    RollRight = 1 << 8,
};

// One unit's command for one simulation step. The player, AI and replay producers all fill this struct;
// consumers must not accept a second, richer command path.
struct BTBRUNTIME_API FInputFrame
{
    int8 MoveX = 0;
    int8 MoveY = 0;
    int8 LookX = 0;
    int8 LookY = 0;
    uint8 Throttle = 0;
    uint8 Mode = static_cast<uint8>(EInputMode::Gameplay);
    uint16 Buttons = 0;

    bool HasButton(EInputButton Button) const;
    void SetButton(EInputButton Button, bool bPressed);
    // -1..1 in each axis; the analog value survives the byte quantization.
    FVector2D GetMoveAxis() const;
    FVector2D GetLookAxis() const;
    float GetThrottle01() const;
    float GetRollAxis() const { return (HasButton(EInputButton::RollRight) ? 1.0f : 0.0f) -
        (HasButton(EInputButton::RollLeft) ? 1.0f : 0.0f); }
    EInputMode GetMode() const { return static_cast<EInputMode>(Mode); }

    // Quantization is round-half-away-from-zero so +1/-1 stay symmetric at 127/-127.
    static int8 Quantize(float Value);
    static uint8 QuantizeThrottle(float Value);
    static float Dequantize(int8 Value);

    static FInputFrame FromAnalog(float MoveX, float MoveY, float LookX, float LookY, float Throttle,
        uint16 Buttons, EInputMode Mode);
};

static_assert(sizeof(FInputFrame) == 8, "FInputFrame is a replay contract and must stay 8 bytes");

// Depth-four per-unit ring used for input delay and replay capture. Index 0 is the newest frame.
class BTBRUNTIME_API FInputRing
{
public:
    static constexpr int32 Depth = 4;

    void Reset();
    void Push(const FInputFrame& Frame);
    // FrameAge 0 returns the newest frame. Returns false when the ring has not filled that age yet.
    bool GetDelayed(int32 FrameAge, FInputFrame& OutFrame) const;
    int32 Num() const { return Count; }
    const FInputFrame& GetNewest() const { return Frames[NewestIndex]; }

private:
    FInputFrame Frames[Depth];
    int32 NewestIndex = 0;
    int32 Count = 0;
};
}
