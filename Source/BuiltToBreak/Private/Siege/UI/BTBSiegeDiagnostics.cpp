// Projects live siege telemetry into the existing Canvas HUD.
#include "Siege/UI/BTBSiegeHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/BTBStructureActor.h"
#include "Sim/Presentation/BTBPartStatusIcons.h"
#include "World/BTBWorldStage.h"

namespace
{
const FLinearColor GoodPower(0.22f, 0.90f, 0.56f);
const FLinearColor WeakPower(1.0f, 0.70f, 0.20f);
const FLinearColor LostPower(1.0f, 0.32f, 0.22f);
const FLinearColor RouteColor(0.42f, 0.91f, 1.0f);
constexpr double MaxDistanceSquared = 22000.0 * 22000.0;
constexpr float StatusIconSize = 42.0f;
}

void ABTBSiegeHUD::DrawDiagnosticOverlays(const ABTBSiegeStage& Stage)
{
    bool bShowingOverlay = false;
    for (const bool bEnabled : DiagnosticFlags)
    {
        bShowingOverlay |= bEnabled;
    }
    if (!bShowingOverlay || !PlayerOwner)
    {
        return;
    }

    auto* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    if (!Sim)
    {
        return;
    }
    FVector CameraLocation;
    FRotator CameraRotation;
    PlayerOwner->GetPlayerViewPoint(CameraLocation, CameraRotation);
    const auto ProjectPoint = [this, &CameraLocation, &CameraRotation](const FVector& Point, FVector2D& Screen)
    {
        if (FVector::DotProduct(Point - CameraLocation, CameraRotation.Vector()) <= 0.0)
        {
            return false;
        }
        return PlayerOwner->ProjectWorldLocationToScreen(Point, Screen, true);
    };
    const auto DrawSegment = [this, &ProjectPoint](const FVector& First, const FVector& Second,
        const FLinearColor& Color, float Thickness)
    {
        FVector2D Start;
        FVector2D End;
        if (ProjectPoint(First, Start) && ProjectPoint(Second, End))
        {
            DrawLine(Start.X, Start.Y, End.X, End.Y, Color, Thickness);
        }
    };

    TArray<FBTBNameplateTarget> Targets;
    Stage.GatherNameplateTargets(Targets);
    TArray<FIntPoint> Links;
    for (const auto& Target : Targets)
    {
        const ABTBVehicle* Ship = Target.Ship;
        if (!IsValid(Ship) || FVector::DistSquared(Ship->GetActorLocation(), CameraLocation) > MaxDistanceSquared ||
            (DiagnosticTeam == EDiagnosticTeam::Friendly && !Target.bFriendly) ||
            (DiagnosticTeam == EDiagnosticTeam::Hostile && Target.bFriendly))
        {
            continue;
        }
        const FTransform Pose = Ship->GetActorTransform();
        const auto Nodes = Sim->GetPowerNodes(Ship->GetUnit());
        const auto States = Sim->GetPowerStates(Ship->GetUnit());
        if (IsDiagnosticEnabled(EDiagnostic::PowerCoverage))
        {
            for (int32 Index = 0; Index < Nodes.Num(); ++Index)
            {
                const auto& Node = Nodes[Index];
                if (Node.Role != BTB::Power::EPowerRole::Relay || !Node.bEnabled || Node.PowerRangeCm <= 0.0f)
                {
                    continue;
                }
                const FLinearColor Color = States.IsValidIndex(Index) && States[Index].AvailableNetworkPower > 0
                    ? GoodPower : LostPower;
                FVector Corners[8];
                for (int32 Corner = 0; Corner < UE_ARRAY_COUNT(Corners); ++Corner)
                {
                    const FVector Sign(Corner & 1 ? 1 : -1, Corner & 2 ? 1 : -1, Corner & 4 ? 1 : -1);
                    Corners[Corner] = Pose.TransformPosition(Node.LocalPositionCm + Sign * Node.PowerRangeCm);
                }
                for (int32 Corner = 0; Corner < UE_ARRAY_COUNT(Corners); ++Corner)
                {
                    for (const int32 AxisBit : {1, 2, 4})
                    {
                        if (!(Corner & AxisBit))
                        {
                            DrawSegment(Corners[Corner], Corners[Corner | AxisBit], Color, 1.0f);
                        }
                    }
                }
            }
        }
        if (IsDiagnosticEnabled(EDiagnostic::PowerConnections))
        {
            Sim->GatherPowerLinks(Ship->GetUnit(), Links);
            for (const FIntPoint& Link : Links)
            {
                const auto& Destination = Nodes[Link.Y];
                DrawSegment(Pose.TransformPosition(Nodes[Link.X].LocalPositionCm),
                    Pose.TransformPosition(Destination.LocalPositionCm),
                    Destination.Role == BTB::Power::EPowerRole::Generator ? GoodPower : RouteColor, 1.5f);
            }
        }
        if (IsDiagnosticEnabled(EDiagnostic::FlightRoutes))
        {
            FVector Waypoint;
            const FVector Origin = Ship->GetActorLocation();
            if (Stage.TryGetServiceWaypoint(*Ship, Waypoint))
            {
                DrawSegment(Origin, Waypoint, RouteColor, 2.0f);
            }
            const FVector Velocity = Ship->GetVelocity();
            if (Velocity.SizeSquared() > FMath::Square(100.0))
            {
                DrawSegment(Origin, Origin + Velocity.GetClampedToMaxSize(8000.0), WeakPower, 2.0f);
            }
        }
        DrawDiagnosticPartStatus(*Ship, Nodes, States, CameraLocation);
    }
}

void ABTBSiegeHUD::DrawExplorationDiagnostics(const ABTBVehicle& Ship)
{
    bool bShowingOverlay = false;
    for (const bool bEnabled : DiagnosticFlags)
    {
        bShowingOverlay |= bEnabled;
    }
    if (!bShowingOverlay || !PlayerOwner)
    {
        PartStatusVisibility.Remove(&Ship);
        return;
    }
    auto* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    if (!Sim)
    {
        return;
    }
    FVector CameraLocation;
    FRotator CameraRotation;
    PlayerOwner->GetPlayerViewPoint(CameraLocation, CameraRotation);
    const auto ProjectPoint = [this, &CameraLocation, &CameraRotation](const FVector& Point, FVector2D& Screen)
    {
        if (FVector::DotProduct(Point - CameraLocation, CameraRotation.Vector()) <= 0.0)
        {
            return false;
        }
        return PlayerOwner->ProjectWorldLocationToScreen(Point, Screen, true);
    };
    const auto DrawSegment = [this, &ProjectPoint](const FVector& First, const FVector& Second,
        const FLinearColor& Color, float Thickness)
    {
        FVector2D Start;
        FVector2D End;
        if (ProjectPoint(First, Start) && ProjectPoint(Second, End))
        {
            DrawLine(Start.X, Start.Y, End.X, End.Y, Color, Thickness);
        }
    };

    const FTransform Pose = Ship.GetActorTransform();
    const auto Nodes = Sim->GetPowerNodes(Ship.GetUnit());
    const auto States = Sim->GetPowerStates(Ship.GetUnit());
    if (IsDiagnosticEnabled(EDiagnostic::PowerCoverage))
    {
        for (int32 Index = 0; Index < Nodes.Num(); ++Index)
        {
            const auto& Node = Nodes[Index];
            if (Node.Role != BTB::Power::EPowerRole::Relay || !Node.bEnabled || Node.PowerRangeCm <= 0.0f)
            {
                continue;
            }
            const FLinearColor Color = States.IsValidIndex(Index) && States[Index].AvailableNetworkPower > 0
                ? GoodPower : LostPower;
            FVector Corners[8];
            for (int32 Corner = 0; Corner < UE_ARRAY_COUNT(Corners); ++Corner)
            {
                const FVector Sign(Corner & 1 ? 1 : -1, Corner & 2 ? 1 : -1, Corner & 4 ? 1 : -1);
                Corners[Corner] = Pose.TransformPosition(Node.LocalPositionCm + Sign * Node.PowerRangeCm);
            }
            for (int32 Corner = 0; Corner < UE_ARRAY_COUNT(Corners); ++Corner)
            {
                for (const int32 AxisBit : {1, 2, 4})
                {
                    if (!(Corner & AxisBit))
                    {
                        DrawSegment(Corners[Corner], Corners[Corner | AxisBit], Color, 1.0f);
                    }
                }
            }
        }
    }
    if (IsDiagnosticEnabled(EDiagnostic::PowerConnections))
    {
        TArray<FIntPoint> Links;
        Sim->GatherPowerLinks(Ship.GetUnit(), Links);
        for (const FIntPoint& Link : Links)
        {
            if (!Nodes.IsValidIndex(Link.X) || !Nodes.IsValidIndex(Link.Y))
            {
                continue;
            }
            DrawSegment(Pose.TransformPosition(Nodes[Link.X].LocalPositionCm),
                Pose.TransformPosition(Nodes[Link.Y].LocalPositionCm),
                Nodes[Link.Y].Role == BTB::Power::EPowerRole::Generator ? GoodPower : RouteColor, 1.5f);
        }
    }
    if (IsDiagnosticEnabled(EDiagnostic::FlightRoutes))
    {
        const FVector Origin = Ship.GetActorLocation();
        const FVector Velocity = Ship.GetVelocity();
        if (Velocity.SizeSquared() > FMath::Square(100.0))
        {
            DrawSegment(Origin, Origin + Velocity.GetClampedToMaxSize(8000.0), WeakPower, 2.0f);
        }
        DrawSegment(Origin, Origin + Ship.GetActorForwardVector() * 4000.0, RouteColor, 1.0f);
    }
    DrawDiagnosticPartStatus(Ship, Nodes, States, CameraLocation);
}

void ABTBSiegeHUD::DrawDiagnosticPartStatus(const ABTBVehicle& Ship, TConstArrayView<BTB::Power::FPowerNode> Nodes,
    TConstArrayView<BTB::Power::FPowerNodeState> States, const FVector& CameraLocation, bool bShowAll)
{
    const bool bConnections = bShowAll || IsDiagnosticEnabled(EDiagnostic::ConnectionStatus);
    const bool bDurability = bShowAll || IsDiagnosticEnabled(EDiagnostic::Durability);
    const bool bPower = bShowAll || IsDiagnosticEnabled(EDiagnostic::PowerStatus);
    if (!bConnections && !bDurability && !bPower)
    {
        PartStatusVisibility.Remove(&Ship);
        return;
    }
    TMap<int32, int32> NodeByPart;
    if (bPower)
    {
        for (int32 Index = 0; Index < Nodes.Num(); ++Index)
        {
            if (Nodes[Index].Role == BTB::Power::EPowerRole::Load && Nodes[Index].bWorkRequested &&
                Nodes[Index].StandardWorkingPower > 0.0f && States.IsValidIndex(Index) &&
                (!States[Index].bWorking || States[Index].SupplyEfficiency < 1.0f))
            {
                NodeByPart.Add(Nodes[Index].PartIndex, Index);
            }
        }
    }
    const auto& Health = Ship.GetDamageModel();
    const auto& Design = Ship.GetDesign();
    const auto& Catalog = Ship.GetCatalog();
    const auto& Graph = Ship.GetGraph();
    auto& PartAlpha = PartStatusVisibility.FindOrAdd(&Ship);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CombatPartStatus), false, &Ship);
    Query.AddIgnoredActor(PlayerOwner->GetViewTarget());
    for (const auto& Part : Ship.GetAssembly().Parts)
    {
        const int32 Index = Part.PartIndex;
        if (!Ship.IsPartAlive(Index))
        {
            PartAlpha.Remove(Index);
            continue;
        }
        const float Maximum = Health.GetMaxDurability(Index);
        const float Current = Health.GetDurability(Index);
        const bool bDamaged = bDurability && Maximum > 0.0f && Current < Maximum;
        const int32* NodeIndex = NodeByPart.Find(Index);
        bool bDisconnected = false;
        if (bConnections && Graph.GetNeighbors(Index).IsEmpty())
        {
            const auto* Definition = Catalog.FindByPredicate([&Design, Index](const auto& Entry)
            {
                return Entry.Id == Design.Parts[Index].TypeId;
            });
            bDisconnected = Definition && Definition->Connection.IsSet() && !Definition->Connection->Connectors.IsEmpty();
        }
        TArray<EBTBPartStatus, TInlineAllocator<3>> Statuses;
        if (bDisconnected)
        {
            Statuses.Add(EBTBPartStatus::NoConnection);
        }
        if (bDamaged)
        {
            Statuses.Add(Current <= 0.0f ? EBTBPartStatus::Broken : EBTBPartStatus::Damaged);
        }
        if (NodeIndex)
        {
            Statuses.Add(States[*NodeIndex].bWorking ? EBTBPartStatus::UnderPower : EBTBPartStatus::NoPower);
        }
        DrawPartStatusAt(Index, Ship.GetActorTransform().TransformPosition(Part.Box.CenterCm),
            CameraLocation, Query, Statuses, PartAlpha);
    }
}

void ABTBSiegeHUD::DrawStructurePartStatus(const ABTBSiegeStage* Siege, const ABTBWorldStage* Exploration,
    const FVector& Eye)
{
    for (auto It = PartStatusVisibility.CreateIterator(); It; ++It)
    {
        if (!It.Key().IsValid())
        {
            It.RemoveCurrent();
        }
    }
    const bool bConnections = IsDiagnosticEnabled(EDiagnostic::ConnectionStatus);
    const bool bDurability = IsDiagnosticEnabled(EDiagnostic::Durability);
    const bool bPower = IsDiagnosticEnabled(EDiagnostic::PowerStatus);
    if ((!bConnections && !bDurability && !bPower) || (Siege && DiagnosticTeam == EDiagnosticTeam::Hostile))
    {
        return;
    }

    TArray<FBTBStructureNameplateTarget> Targets;
    if (Siege)
    {
        Siege->GatherStructureNameplateTargets(Targets);
    }
    else
    {
        Exploration->GatherStructureNameplateTargets(Targets);
    }
    for (const auto& Target : Targets)
    {
        const auto& Structure = *Target.Structure;
        const double RangeSq = Target.Kind == EBTBStructureMarker::Base ? FMath::Square(100000.0) : MaxDistanceSquared;
        if (Structure.IsHidden() || FVector::DistSquared(Eye, Structure.GetActorLocation()) > RangeSq)
        {
            PartStatusVisibility.Remove(&Structure);
            continue;
        }
        TMap<int32, bool> PowerShortfalls;
        if (bPower)
        {
            Structure.GatherRepairPowerShortfalls(PowerShortfalls);
        }
        auto& PartAlpha = PartStatusVisibility.FindOrAdd(&Structure);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(CombatPartStatus), false, &Structure);
        Query.AddIgnoredActor(PlayerOwner->GetViewTarget());
        for (int32 Index = 0; Index < Structure.GetModuleCount(); ++Index)
        {
            FVector Position;
            bool bDamaged;
            bool bDisconnected;
            if (!Structure.GetLiveModuleCondition(Index, bConnections, Position, bDamaged, bDisconnected))
            {
                PartAlpha.Remove(Index);
                continue;
            }
            TArray<EBTBPartStatus, TInlineAllocator<3>> Statuses;
            if (bDisconnected)
            {
                Statuses.Add(EBTBPartStatus::NoConnection);
            }
            if (bDurability && bDamaged)
            {
                Statuses.Add(EBTBPartStatus::Damaged);
            }
            if (const bool* bWorking = PowerShortfalls.Find(Index))
            {
                Statuses.Add(*bWorking ? EBTBPartStatus::UnderPower : EBTBPartStatus::NoPower);
            }
            DrawPartStatusAt(Index, Position, Eye, Query, Statuses, PartAlpha);
        }
    }
}

void ABTBSiegeHUD::DrawPartStatusAt(int32 Index, const FVector& Position, const FVector& Eye,
    const FCollisionQueryParams& Query, TConstArrayView<EBTBPartStatus> Statuses, TMap<int32, float>& PartAlpha)
{
    FVector2D Screen;
    if (Statuses.IsEmpty() || !PlayerOwner->ProjectWorldLocationToScreen(Position, Screen, true) ||
        Screen.X < 20 || Screen.X > Canvas->SizeX - 20 || Screen.Y < 20 || Screen.Y > Canvas->SizeY - 20)
    {
        PartAlpha.Remove(Index);
        return;
    }
    const bool bOccluded = GetWorld()->LineTraceTestByChannel(Eye, Position, ECC_Visibility, Query);
    float& Alpha = PartAlpha.FindOrAdd(Index);
    Alpha = FMath::FInterpConstantTo(Alpha, bOccluded ? 0.0f : 1.0f, GetWorld()->GetDeltaSeconds(), 7.0f);
    if (Alpha <= 0.0f)
    {
        return;
    }
    if (!bTriedLoadingPartStatusIcons)
    {
        bTriedLoadingPartStatusIcons = true;
        PartStatusIcons = LoadObject<UBTBPartStatusIcons>(nullptr, UBTBPartStatusIcons::PackagePath);
    }
    const float Opacity = Alpha * (0.86f + 0.14f * FMath::Sin(5.0 * GetWorld()->GetRealTimeSeconds()));
    Screen.X -= (Statuses.Num() - 1) * (StatusIconSize + 2.0f) * 0.5f;
    for (const auto Status : Statuses)
    {
        UTexture2D* Icon = PartStatusIcons ? PartStatusIcons->Icons.FindRef(Status).Get() : nullptr;
        if (Icon && Icon->GetResource())
        {
            const FVector2D Size(Icon->GetSizeX(), Icon->GetSizeY());
            const FVector2D DrawSize = Size * (StatusIconSize / FMath::Max(1.0, Size.GetMax()));
            FCanvasTileItem Tile(Screen - DrawSize * 0.5, Icon->GetResource(), DrawSize,
                FLinearColor(1.0f, 1.0f, 1.0f, Opacity));
            Tile.BlendMode = SE_BLEND_Translucent;
            Canvas->DrawItem(Tile);
        }
        else
        {
            const TCHAR* Label = TEXT("DMG");
            switch (Status)
            {
            case EBTBPartStatus::NoConnection: Label = TEXT("LINK"); break;
            case EBTBPartStatus::NoPower: Label = TEXT("PWR"); break;
            case EBTBPartStatus::UnderPower: Label = TEXT("LOW"); break;
            case EBTBPartStatus::Broken: Label = TEXT("BRKN"); break;
            default: break;
            }
            const bool bWarning = Status == EBTBPartStatus::Damaged || Status == EBTBPartStatus::UnderPower;
            DrawRect(FLinearColor(0.02f, 0.04f, 0.06f, 0.88f * Opacity), Screen.X - 21, Screen.Y - 11, 42, 22);
            DrawText(Label, (bWarning ? WeakPower : LostPower).CopyWithNewOpacity(Opacity),
                Screen.X - 17, Screen.Y - 7, GEngine->GetSmallFont(), 0.8f);
        }
        Screen.X += StatusIconSize + 2.0f;
    }
}
