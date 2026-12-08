// Owns the world controllers' right-drag gesture, pointer policy and vehicle orbit state.
#pragma once

#include "CoreMinimal.h"

class ABTBVehicle;
class APlayerController;
struct FInputKeyEventArgs;

class FBTBPlayerCamera
{
public:
    void SetPointerAvailable(APlayerController& Controller, bool bAvailable, bool bForce = false);
    void HandleMouseButton(APlayerController& Controller, const FInputKeyEventArgs& Event, bool bCanLook);
    void ReleaseLook(APlayerController& Controller);
    void CancelLook(APlayerController& Controller);
    bool IsLooking() const { return bLooking; }
    FVector2D ReadLook(const APlayerController& Controller, float Sensitivity) const;

    float UpdateOrbit(ABTBVehicle& Ship, const FVector2D& Look);
    void ZoomOrbit(float Scroll);

private:
    void UpdateCursor(APlayerController& Controller) const;

    TWeakObjectPtr<ABTBVehicle> OrbitTarget;
    float Yaw = 0.f;
    float Pitch = -14.f;
    float OrbitScale = 1.f;
    bool bLooking = false;
    bool bPointerAvailable = false;
};
