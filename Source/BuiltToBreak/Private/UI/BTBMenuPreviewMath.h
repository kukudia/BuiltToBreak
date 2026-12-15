// Pure framing math for the main menu Design preview.
//
// UViewport projects a 90-degree horizontal-FOV camera authored at 4:3 with MaintainYFOV, so the
// vertical half-angle tangent is 0.75 and the horizontal one is 0.75 * aspect. The menu frame is a
// fixed 1180x690 reference composition centred inside a 48-unit margin and scaled to fit, so the
// clean gap between the mode rail (370 wide) and the picker column (440 wide) is known exactly.
// Keeping the fit here lets automation verify large and tall designs at every window size without
// spinning up Slate or a preview world.
#pragma once

#include "CoreMinimal.h"

namespace BTB::UI
{
namespace MenuLayout
{
inline constexpr double Margin = 48.0;
inline constexpr double FrameWidth = 1180.0;
inline constexpr double FrameHeight = 690.0;
inline constexpr double RailWidth = 370.0;
inline constexpr double PanelWidth = 440.0;
// Breathing room between the projected Design and the rail/panel edges.
inline constexpr double ZonePadding = 16.0;
}

struct FMenuPreviewCamera
{
    FVector Location = FVector::ZeroVector;
    FRotator Rotation = FRotator::ZeroRotator;
    double Distance = 0.0;
};

// Top-down showcase orbit used by the main menu: steep pitch with a gentle breath and a slow yaw.
inline FRotator MenuPreviewOrbit(double Seconds)
{
    return FRotator(-52.0 + 3.5 * FMath::Sin(Seconds * 0.17), 135.0 + Seconds * 3.0, 0.0);
}

// Tangent of the UViewport preview camera half-frustum. Keep in sync with FMinimalViewInfo defaults
// (FOV 90 at 4:3) and the project's MaintainYFOV aspect constraint.
inline double MenuPreviewTangentY()
{
    return 0.75;
}

inline double MenuPreviewTangentX(double Aspect)
{
    return 0.75 * Aspect;
}

// Clean centre zone between the left mode rail and the right picker column, in viewport-local units.
inline FBox2D MenuPreviewSafeArea(const FVector2D& ViewSize)
{
    if (ViewSize.X <= 0.0 || ViewSize.Y <= 0.0)
    {
        return FBox2D(ForceInit);
    }
    const double Scale = FMath::Min((ViewSize.X - 2.0 * MenuLayout::Margin) / MenuLayout::FrameWidth,
        (ViewSize.Y - 2.0 * MenuLayout::Margin) / MenuLayout::FrameHeight);
    if (Scale <= 0.0)
    {
        return FBox2D(FVector2D::ZeroVector, ViewSize);
    }
    const double FrameX = (ViewSize.X - MenuLayout::FrameWidth * Scale) * 0.5;
    const double FrameY = (ViewSize.Y - MenuLayout::FrameHeight * Scale) * 0.5;
    const double Pad = MenuLayout::ZonePadding * Scale;
    const double Left = FrameX + MenuLayout::RailWidth * Scale + Pad;
    const double Right = FrameX + (MenuLayout::FrameWidth - MenuLayout::PanelWidth) * Scale - Pad;
    const double Top = FrameY + Pad;
    const double Bottom = FrameY + MenuLayout::FrameHeight * Scale - Pad;
    if (Right <= Left || Bottom <= Top)
    {
        return FBox2D(FVector2D::ZeroVector, ViewSize);
    }
    return FBox2D(FVector2D(Left, Top), FVector2D(Right, Bottom));
}

inline FBox2D MenuPreviewRailRect(const FVector2D& ViewSize)
{
    const double Scale = FMath::Min((ViewSize.X - 2.0 * MenuLayout::Margin) / MenuLayout::FrameWidth,
        (ViewSize.Y - 2.0 * MenuLayout::Margin) / MenuLayout::FrameHeight);
    const double FrameX = (ViewSize.X - MenuLayout::FrameWidth * FMath::Max(Scale, 0.0)) * 0.5;
    const double FrameY = (ViewSize.Y - MenuLayout::FrameHeight * FMath::Max(Scale, 0.0)) * 0.5;
    return FBox2D(FVector2D(FrameX, FrameY),
        FVector2D(FrameX + MenuLayout::RailWidth * FMath::Max(Scale, 0.0), FrameY + MenuLayout::FrameHeight * FMath::Max(Scale, 0.0)));
}

inline FBox2D MenuPreviewPanelRect(const FVector2D& ViewSize)
{
    const double Scale = FMath::Min((ViewSize.X - 2.0 * MenuLayout::Margin) / MenuLayout::FrameWidth,
        (ViewSize.Y - 2.0 * MenuLayout::Margin) / MenuLayout::FrameHeight);
    const double FrameX = (ViewSize.X - MenuLayout::FrameWidth * FMath::Max(Scale, 0.0)) * 0.5;
    const double FrameY = (ViewSize.Y - MenuLayout::FrameHeight * FMath::Max(Scale, 0.0)) * 0.5;
    return FBox2D(FVector2D(FrameX + (MenuLayout::FrameWidth - MenuLayout::PanelWidth) * FMath::Max(Scale, 0.0), FrameY),
        FVector2D(FrameX + MenuLayout::FrameWidth * FMath::Max(Scale, 0.0), FrameY + MenuLayout::FrameHeight * FMath::Max(Scale, 0.0)));
}

inline void AppendMenuBoundsCorners(const FBox& Bounds, TArray<FVector, TInlineAllocator<8>>& OutCorners)
{
    OutCorners.Reset();
    for (int32 Index = 0; Index < 8; ++Index)
    {
        OutCorners.Add(FVector(Index & 1 ? Bounds.Max.X : Bounds.Min.X,
            Index & 2 ? Bounds.Max.Y : Bounds.Min.Y,
            Index & 4 ? Bounds.Max.Z : Bounds.Min.Z));
    }
}

// Project a world point through the preview camera into viewport pixels. Returns false behind the camera.
inline bool ProjectMenuPreviewPoint(const FVector& Point, const FMenuPreviewCamera& Camera,
    const FVector2D& ViewSize, FVector2D& OutPixel)
{
    if (ViewSize.X < 1.0 || ViewSize.Y < 1.0)
    {
        return false;
    }
    const FRotationMatrix Basis(Camera.Rotation);
    const FVector Offset = Point - Camera.Location;
    const double X = FVector::DotProduct(Offset, Basis.GetUnitAxis(EAxis::X));
    const double Y = FVector::DotProduct(Offset, Basis.GetUnitAxis(EAxis::Y));
    const double Z = FVector::DotProduct(Offset, Basis.GetUnitAxis(EAxis::Z));
    if (X <= 1.0)
    {
        return false;
    }
    const double TanY = MenuPreviewTangentY();
    const double TanX = MenuPreviewTangentX(ViewSize.X / ViewSize.Y);
    const double Nx = Y / (X * TanX);
    const double Ny = Z / (X * TanY);
    OutPixel = FVector2D((Nx + 1.0) * 0.5 * ViewSize.X, (1.0 - Ny) * 0.5 * ViewSize.Y);
    return true;
}

// Orbit above the bounds looking down, with every bounds corner inside SafeArea. The camera settles
// at (cx, cy) in normalized device coordinates and the distance is the tightest of the four frustum
// plane constraints across all eight corners.
inline FMenuPreviewCamera FitMenuPreviewCamera(const FBox& Bounds, const FBox2D& SafeArea,
    const FVector2D& ViewSize, const FRotator& Rotation)
{
    FMenuPreviewCamera Camera;
    Camera.Rotation = Rotation;
    if (!Bounds.IsValid || ViewSize.X < 1.0 || ViewSize.Y < 1.0 ||
        SafeArea.GetSize().X < 1.0 || SafeArea.GetSize().Y < 1.0)
    {
        return Camera;
    }
    const double TanY = MenuPreviewTangentY();
    const double TanX = MenuPreviewTangentX(ViewSize.X / ViewSize.Y);
    // Target rectangle in normalized device coordinates (y up).
    const double Nx0 = 2.0 * SafeArea.Min.X / ViewSize.X - 1.0;
    const double Nx1 = 2.0 * SafeArea.Max.X / ViewSize.X - 1.0;
    const double Ny0 = 1.0 - 2.0 * SafeArea.Max.Y / ViewSize.Y;
    const double Ny1 = 1.0 - 2.0 * SafeArea.Min.Y / ViewSize.Y;
    const double Cx = 0.5 * (Nx0 + Nx1);
    const double Cy = 0.5 * (Ny0 + Ny1);
    const FVector Center = Bounds.GetCenter();
    const FRotationMatrix Basis(Rotation);
    const FVector AxisX = Basis.GetUnitAxis(EAxis::X);
    const FVector AxisY = Basis.GetUnitAxis(EAxis::Y);
    const FVector AxisZ = Basis.GetUnitAxis(EAxis::Z);
    TArray<FVector, TInlineAllocator<8>> Corners;
    AppendMenuBoundsCorners(Bounds, Corners);
    double Distance = 1.0;
    for (const FVector& Corner : Corners)
    {
        const FVector Offset = Corner - Center;
        const double Rx = FVector::DotProduct(Offset, AxisX);
        const double Ry = FVector::DotProduct(Offset, AxisY);
        const double Rz = FVector::DotProduct(Offset, AxisZ);
        // Keep every corner in front of the camera and past the near plane.
        Distance = FMath::Max(Distance, 1.0 - Rx);
        // A corner sits at local (d + Rx, oy + Ry, oz + Rz) with oy = Cx * d * TanX and
        // oz = Cy * d * TanY, so its projected coordinate is (Cx * d + Ry / TanX) / (d + Rx).
        // Solving "inside [Nmin, Nmax]" for d yields a lower bound per frustum plane.
        Distance = FMath::Max(Distance, (Ry / TanX - Nx0 * Rx) / (Cx - Nx0));
        Distance = FMath::Max(Distance, (Ry / TanX - Nx1 * Rx) / (Nx1 - Cx));
        Distance = FMath::Max(Distance, (Rz / TanY - Ny0 * Rx) / (Cy - Ny0));
        Distance = FMath::Max(Distance, (Rz / TanY - Ny1 * Rx) / (Ny1 - Cy));
    }
    const double OffsetY = Cx * Distance * TanX;
    const double OffsetZ = Cy * Distance * TanY;
    Camera.Distance = Distance;
    Camera.Location = Center - AxisX * Distance - AxisY * OffsetY - AxisZ * OffsetZ;
    return Camera;
}
}
