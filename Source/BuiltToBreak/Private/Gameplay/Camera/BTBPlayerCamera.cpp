// Applies pointer policy synchronously with viewport events and drives the shared ship spring arm.
#include "Gameplay/Camera/BTBPlayerCamera.h"

#include "Engine/GameViewportClient.h"
#include "Gameplay/BTBMouseLook.h"
#include "Sim/BTBVehicle.h"

void FBTBPlayerCamera::SetPointerAvailable(APlayerController& Controller, bool bAvailable, bool bForce)
{
    if (!bForce && bPointerAvailable == bAvailable && Controller.bShowMouseCursor == (bAvailable && !bLooking) &&
        Controller.bEnableClickEvents == Controller.bShowMouseCursor)
    {
        return;
    }
    bPointerAvailable = bAvailable;
    if (bAvailable)
    {
        FInputModeGameAndUI Mode;
        Mode.SetHideCursorDuringCapture(false);
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        Controller.SetInputMode(Mode);
    }
    else
    {
        Controller.SetInputMode(FInputModeGameOnly());
    }
    UpdateCursor(Controller);
}

void FBTBPlayerCamera::UpdateCursor(APlayerController& Controller) const
{
    Controller.bShowMouseCursor = bPointerAvailable && !bLooking;
    Controller.bEnableClickEvents = Controller.bShowMouseCursor;
}

void FBTBPlayerCamera::HandleMouseButton(APlayerController& Controller, const FInputKeyEventArgs& Event, bool bCanLook)
{
    if (Event.Key != EKeys::RightMouseButton)
    {
        return;
    }
    if (Event.Event == IE_Released)
    {
        ReleaseLook(Controller);
    }
    else if (bCanLook && (Event.Event == IE_Pressed || Event.Event == IE_DoubleClick))
    {
        // SceneViewport checks cursor visibility after dispatching the press, to decide on relative input.
        bLooking = true;
        UpdateCursor(Controller);
    }
}

void FBTBPlayerCamera::ReleaseLook(APlayerController& Controller)
{
    if (bLooking)
    {
        bLooking = false;
        UpdateCursor(Controller);
    }
}

void FBTBPlayerCamera::CancelLook(APlayerController& Controller)
{
    if (bLooking)
    {
        ReleaseLook(Controller);
        // An interrupted gesture won't necessarily receive a viewport mouse-up.
        SetPointerAvailable(Controller, bPointerAvailable, true);
    }
}

FVector2D FBTBPlayerCamera::ReadLook(const APlayerController& Controller, float Sensitivity) const
{
    return bLooking ? ReadBTBMouseLook(Controller, Sensitivity) : FVector2D::ZeroVector;
}

float FBTBPlayerCamera::UpdateOrbit(ABTBVehicle& Ship, const FVector2D& Look)
{
    if (OrbitTarget.Get() != &Ship)
    {
        OrbitTarget = &Ship;
        const FRotator Initial = Ship.GetCameraOrbitRotation();
        Yaw = Initial.Yaw;
        Pitch = Initial.Pitch;
    }
    Yaw = FMath::UnwindDegrees(Yaw + Look.X);
    Pitch = FMath::Clamp(Pitch + Look.Y, -60.f, 30.f);

    const FVector Extent = Ship.GetAssembly().BoundsCm.GetExtent();
    const float FrameDistance = FMath::Max(3200.f, static_cast<float>(FMath::Max(Extent.X, Extent.Y) * 3.5));
    Ship.SetCameraOrbit(Yaw, Pitch, FrameDistance * OrbitScale);
    return Yaw;
}

void FBTBPlayerCamera::ZoomOrbit(float Scroll)
{
    OrbitScale = FMath::Clamp(OrbitScale * FMath::Pow(0.86f, Scroll), 0.45f, 2.2f);
}
