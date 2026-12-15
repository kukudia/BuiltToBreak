// Pure timing and sizing rules for the wave-clear banner. Kept separate from the Canvas draw path so
// automation can check the large-screen and high-DPI behaviour without rendering a HUD.
#pragma once

#include "CoreMinimal.h"

namespace BTB::Siege::UI
{
struct FWaveClearPose
{
    // Multiplier on the fitted font scale. The banner punches in from above 1.0 and settles at 1.0.
    float Scale = 1.0f;
    // 0..1 fade-in/fade-out. The tail fades so the banner never pops off screen.
    float Alpha = 1.0f;
    // 0..1 progress of the gentle upward drift.
    float Rise = 0.0f;
    // 0..1 strength of the glow halo and accent rule under the text.
    float Glow = 0.0f;
};

// HY-Sandbox reference: 96pt on a 720p canvas (~13% of viewport height), scale 1.25->1.0, 1.8s life.
inline FWaveClearPose EvaluateWaveClear(float Age, float Lifetime = 1.8f)
{
    FWaveClearPose Pose;
    const float SafeLifetime = FMath::Max(Lifetime, 0.1f);
    const float T = FMath::Clamp(Age / SafeLifetime, 0.0f, 1.0f);
    // Fast ease-out punch, then hold. At 60 fps the first frame already reads as a deliberate impact.
    const float PunchT = FMath::Clamp(Age / 0.34f, 0.0f, 1.0f);
    const float PunchEase = 1.0f - FMath::Pow(1.0f - PunchT, 3.0f);
    Pose.Scale = FMath::Lerp(1.28f, 1.0f, PunchEase);
    // Start partly visible so the very first rendered frame (and a screenshot taken at wave-clear age 0)
    // already reads, then reach full opacity quickly and hold before a soft fade over the last 0.55s.
    const float FadeIn = 0.45f + 0.55f * FMath::Clamp(Age / 0.12f, 0.0f, 1.0f);
    const float FadeOut = FMath::Clamp((SafeLifetime - Age) / 0.55f, 0.0f, 1.0f);
    Pose.Alpha = FMath::Clamp(FMath::Min(FadeIn, FadeOut), 0.0f, 1.0f);
    // Decelerating rise across the whole life.
    Pose.Rise = 1.0f - FMath::Pow(1.0f - T, 2.0f);
    // Glow is strongest on the punch frame and gently recedes with the rise.
    Pose.Glow = FMath::Clamp(0.35f + 0.65f * (1.0f - PunchEase) * (1.0f - 0.35f * T), 0.0f, 1.0f);
    return Pose;
}

// Font scale for the un-scaled text box: aim for 13.5% of canvas height (same visual weight as
// 96pt on 720p at any DPI), but never wider than 70% of the canvas so long translations fit.
inline float WaveClearFontScale(const FVector2D& CanvasSize, const FVector2D& UnscaledTextSize)
{
    if (CanvasSize.X < 1.0 || CanvasSize.Y < 1.0 || UnscaledTextSize.X < 1.0 || UnscaledTextSize.Y < 1.0)
    {
        return 1.0f;
    }
    const float TargetHeight = FMath::Max(32.0f, 0.135f * CanvasSize.Y);
    float Scale = TargetHeight / UnscaledTextSize.Y;
    const float MaxWidth = 0.70f * CanvasSize.X;
    Scale = FMath::Min(Scale, MaxWidth / UnscaledTextSize.X);
    return FMath::Max(Scale, 0.1f);
}
}
