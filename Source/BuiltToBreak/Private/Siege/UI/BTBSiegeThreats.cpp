// Draws hostile contacts without a visible nameplate, including targets behind the observer.
#include "Siege/UI/BTBSiegeHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Siege/BTBSiegeStage.h"

namespace
{
constexpr int32 MaxThreatMarkers = 12;
constexpr double ThreatClusterRadius = 64.0;

struct FThreatMarker
{
    FVector2D Anchor;
    FVector2D Position;
    FVector2D Direction;
    int32 DistanceMeters = 0;
    int32 Count = 1;
    bool bOffscreen = false;
    bool bBehind = false;
    bool bElite = false;
};

bool ThreatLabelFits(const FVector2D& Position, const FVector2D& Viewport, TConstArrayView<FBox2D> Reserved)
{
    const FBox2D Label(Position - FVector2D(60, 18), Position + FVector2D(60, 29));
    if (Label.Min.X < 0 || Label.Min.Y < 0 || Label.Max.X > Viewport.X || Label.Max.Y > Viewport.Y)
    {
        return false;
    }
    for (const FBox2D& Other : Reserved)
    {
        if (Other.bIsValid && Label.Intersect(Other))
        {
            return false;
        }
    }
    return true;
}
}

void ABTBSiegeHUD::DrawThreatMarkers(const ABTBSiegeStage& Stage, TConstArrayView<const ABTBVehicle*> VisibleNameplates,
    TConstArrayView<FBox2D> Reserved)
{
    if (Stage.GetMatch().GetPhase() != BTB::Siege::EPhase::Battle || Canvas->SizeX < 180 || Canvas->SizeY < 100)
    {
        ThreatDistanceSamples.Reset();
        return;
    }

    FVector Eye;
    FRotator View;
    PlayerOwner->GetPlayerViewPoint(Eye, View);
    const FRotationMatrix CameraBasis(View);
    const FVector2D Viewport(Canvas->SizeX, Canvas->SizeY);
    const FVector2D Center = Viewport * 0.5;
    const FVector2D HalfExtent = Center - FVector2D(64, 30);
    const double Now = GetWorld()->GetRealTimeSeconds();
    TArray<FBTBSiegeNameplateTarget> Contacts;
    Stage.GatherNameplateTargets(Contacts);
    Contacts.Sort([&Eye](const auto& A, const auto& B)
    {
        return FVector::DistSquared(Eye, A.Ship->GetCockpitLocation()) <
            FVector::DistSquared(Eye, B.Ship->GetCockpitLocation());
    });

    TArray<FThreatMarker, TInlineAllocator<MaxThreatMarkers>> Markers;
    for (const auto& Contact : Contacts)
    {
        if (Contact.bFriendly || VisibleNameplates.Contains(Contact.Ship))
        {
            continue;
        }
        const FVector World = Contact.Ship->GetCockpitLocation();
        const FVector Relative = World - Eye;
        const bool bBehind = FVector::DotProduct(Relative, CameraBasis.GetUnitAxis(EAxis::X)) <= 0.0;
        FVector2D Position = FVector2D::ZeroVector;
        const bool bInView = !bBehind && PlayerOwner->ProjectWorldLocationToScreen(World, Position, true) &&
            Position.X > Viewport.X * 0.05 && Position.X < Viewport.X * 0.95 &&
            Position.Y > Viewport.Y * 0.07 && Position.Y < Viewport.Y * 0.93;
        FVector2D Direction = FVector2D::ZeroVector;
        if (!bInView)
        {
            // Skip perspective division so an arrow stays on the same edge as its contact passes behind the camera.
            Direction = FVector2D(FVector::DotProduct(Relative, CameraBasis.GetUnitAxis(EAxis::Y)),
                -FVector::DotProduct(Relative, CameraBasis.GetUnitAxis(EAxis::Z))).GetSafeNormal();
            if (Direction.IsNearlyZero())
            {
                Direction = FVector2D(0, 1);
            }
            const double Scale = FMath::Min(HalfExtent.X / FMath::Max(0.0001, FMath::Abs(Direction.X)),
                HalfExtent.Y / FMath::Max(0.0001, FMath::Abs(Direction.Y)));
            Position = Center + Direction * Scale;
            auto* Cluster = Markers.FindByPredicate([&Position](const FThreatMarker& Marker)
            {
                return Marker.bOffscreen && FVector2D::DistSquared(Marker.Anchor, Position) <
                    FMath::Square(ThreatClusterRadius);
            });
            if (Cluster)
            {
                ++Cluster->Count;
                Cluster->bElite |= Contact.bElite;
                continue;
            }
        }
        if (Markers.Num() == MaxThreatMarkers)
        {
            continue;
        }
        const FVector2D Anchor = Position;
        if (!ThreatLabelFits(Position, Viewport, Reserved))
        {
            if (bInView)
            {
                continue;
            }
            const bool bSide = FMath::IsNearlyEqual(FMath::Abs(Position.X - Center.X), HalfExtent.X);
            const FVector2D Tangent = bSide ? FVector2D(0, 40) : FVector2D(124, 0);
            bool bPlaced = false;
            for (const int32 Step : {1, -1, 2, -2, 3, -3, 4, -4})
            {
                Position = Anchor + Tangent * Step;
                if (ThreatLabelFits(Position, Viewport, Reserved))
                {
                    bPlaced = true;
                    break;
                }
            }
            if (!bPlaced)
            {
                continue;
            }
        }
        auto& Sample = ThreatDistanceSamples.FindOrAdd(TWeakObjectPtr<const ABTBVehicle>(Contact.Ship));
        if (Now >= Sample.RefreshAt)
        {
            Sample.Meters = FMath::RoundToInt(Relative.Size() / 100.0);
            Sample.RefreshAt = Now + 0.15;
        }
        Markers.Add({Anchor, Position, Direction, Sample.Meters, 1, !bInView, bBehind, Contact.bElite});
    }

    for (auto It = ThreatDistanceSamples.CreateIterator(); It; ++It)
    {
        if (!It.Key().IsValid() || Now > It.Value().RefreshAt + 1.0)
        {
            It.RemoveCurrent();
        }
    }
    for (const FThreatMarker& Marker : Markers)
    {
        const FLinearColor Color = Marker.bElite ? FLinearColor(1.0f, 0.76f, 0.26f) : FLinearColor(1.0f, 0.46f, 0.36f);
        const FVector2D P = Marker.Position;
        if (Marker.bOffscreen)
        {
            const FVector2D Tip = P + Marker.Direction * 15;
            const FVector2D Tail = P + Marker.Direction * 5;
            const FVector2D HalfWidth(-Marker.Direction.Y * 6, Marker.Direction.X * 6);
            DrawLine(Tip.X, Tip.Y, Tail.X + HalfWidth.X, Tail.Y + HalfWidth.Y, Color, 2.0f);
            DrawLine(Tip.X, Tip.Y, Tail.X - HalfWidth.X, Tail.Y - HalfWidth.Y, Color, 2.0f);
        }
        else
        {
            for (const int32 Side : {-1, 1})
            {
                const float X = P.X + Side * 16;
                DrawLine(X, P.Y - 11, X, P.Y + 11, Color, 2.0f);
                DrawLine(X, P.Y - 11, X - Side * 5, P.Y - 11, Color, 2.0f);
                DrawLine(X, P.Y + 11, X - Side * 5, P.Y + 11, Color, 2.0f);
            }
        }
        const FString Count = Marker.Count > 1 ? FString::Printf(TEXT("  x%d"), Marker.Count) : FString();
        const FString Label = FString::Printf(TEXT("%s%s%d m%s"), Marker.bElite ? TEXT("ELITE  ") : TEXT(""),
            Marker.bBehind ? TEXT("REAR  ") : TEXT(""), Marker.DistanceMeters, *Count);
        float TextWidth;
        float TextHeight;
        GetTextSize(Label, TextWidth, TextHeight, GEngine->GetSmallFont());
        const float LabelY = P.Y + (Marker.Direction.Y > 0.15 ? -16.0f : 14.0f);
        DrawRect(FLinearColor(0.018f, 0.035f, 0.055f, 0.92f), P.X - TextWidth * 0.5f - 4,
            LabelY - 2, TextWidth + 8, TextHeight + 3);
        DrawText(Label, Color, P.X - TextWidth * 0.5f, LabelY, GEngine->GetSmallFont());
    }
}
