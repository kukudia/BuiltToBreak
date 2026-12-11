// Projects workshop handles onto the grid. Move and rotate preview until release; Shift copies during the drag.
#include "Build/BTBBuildPlayerController.h"

#include "Build/BTBBuildAxisHandles.h"
#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildStage.h"
#include "Build/BuildWorkshop.h"
#include "InputCoreTypes.h"
#include "Misc/ConfigCacheIni.h"

void ABTBBuildPlayerController::ToggleAutoOrient()
{
    ABTBBuildGameMode* Mode = GetBuildMode();
    if (!IsEditingWorld() || !Mode || !Mode->GetWorkshop())
    {
        return;
    }
    auto* Workshop = Mode->GetWorkshop();
    const bool bEnabled = !Workshop->IsAutoOrientEnabled();
    Workshop->SetAutoOrientEnabled(bEnabled);
    GConfig->SetBool(TEXT("BTB.Workshop"), TEXT("AutoOrient"), bEnabled, GGameUserSettingsIni);
    GConfig->Flush(false, GGameUserSettingsIni);
}

bool ABTBBuildPlayerController::BeginAxisDrag(const FVector& Origin, const FVector& Direction)
{
    using namespace BTB::Build;
    const auto* Workshop = GetBuildMode()->GetWorkshop();
    const auto* Block = Workshop->GetSelectedBlock();
    const auto Tool = Workshop->GetTool();
    FVector2D Mouse;
    if (!Block || (Tool != EBuildTool::Move && Tool != EBuildTool::Rotate) ||
        !GetMousePosition(Mouse.X, Mouse.Y))
    {
        return false;
    }

    FAxisDrag Candidate;
    Candidate.BlockId = Block->Id;
    Candidate.Center = Block->CenterCm;
    Candidate.InitialCenter = Block->CenterCm;
    Candidate.Rotation = Block->Rotation;
    Candidate.bRotate = Tool == EBuildTool::Rotate;
    const FVector Extent = Workshop->GetSession().GetGeometry().GetBounds(
        Block->CenterCm, Block->Rotation, Block->Dimensions).GetExtent();
    double BestDistance = FMath::Square(12.0);
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const FVector Axis = AxisHandles::Axis(Index);
        const FVector Plane = Candidate.bRotate ? Axis : FVector::VectorPlaneProject(Direction, Axis).GetSafeNormal();
        FVector Start;
        if (!AxisHandles::Intersect(Origin, Direction, Candidate.Center, Plane, Start) ||
            (Candidate.bRotate && Start.Equals(Candidate.Center, 1.0)))
        {
            continue;
        }
        const int32 Segments = Candidate.bRotate ? AxisHandles::Segments : 1;
        for (int32 Step = 0; Step < Segments; ++Step)
        {
            FVector2D A, B;
            if (!ProjectWorldLocationToScreen(AxisHandles::Point(*Block, Extent, Candidate.bRotate, Index, Step), A) ||
                !ProjectWorldLocationToScreen(AxisHandles::Point(*Block, Extent, Candidate.bRotate, Index, Step + 1), B))
            {
                continue;
            }
            const FVector2D Segment = B - A;
            const double T = FMath::Clamp(((Mouse - A) | Segment) / FMath::Max(1.0, Segment.SizeSquared()), 0.0, 1.0);
            const double Distance = FVector2D::DistSquared(Mouse, A + Segment * T);
            if (Distance < BestDistance)
            {
                BestDistance = Distance;
                Candidate.Axis = Axis;
                Candidate.Plane = Plane;
                Candidate.Start = Start;
            }
        }
    }
    if (Candidate.Axis.IsNearlyZero())
    {
        return false;
    }
    AxisDrag = Candidate;
    return true;
}

void ABTBBuildPlayerController::UpdateAxisDrag()
{
    using namespace BTB::Build;
    ABTBBuildGameMode* Mode = GetBuildMode();
    auto* Workshop = Mode ? Mode->GetWorkshop() : nullptr;
    const auto* Block = Workshop ? Workshop->GetSelectedBlock() : nullptr;
    const auto Tool = AxisDrag->bRotate ? EBuildTool::Rotate : EBuildTool::Move;
    if (!Block || Block->Id != AxisDrag->BlockId || Workshop->GetTool() != Tool ||
        !Block->CenterCm.Equals(AxisDrag->Center) || !Block->Rotation.Equals(AxisDrag->Rotation))
    {
        CancelAxisDrag();
        return;
    }

    auto& Drag = AxisDrag.GetValue();
    FVector Origin, Direction, Point;
    if (!GetCursorRay(Origin, Direction) || !AxisHandles::Intersect(Origin, Direction, Drag.InitialCenter, Drag.Plane, Point))
    {
        return;
    }

    int32 Steps = 0;
    if (Drag.bRotate)
    {
        const FVector From = (Drag.Start - Drag.Center).GetSafeNormal();
        const FVector To = (Point - Drag.Center).GetSafeNormal();
        Steps = FMath::RoundToInt(FMath::Atan2((From ^ To) | Drag.Axis, From | To) / HALF_PI);
    }
    else
    {
        const double Cells = ((Point - Drag.Start) | Drag.Axis) / Workshop->GetGridSizeCm();
        Steps = FMath::RoundToInt(FMath::Clamp(Cells, -1000.0, 1000.0));
    }

    const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
    Drag.bCopyGesture |= !Drag.bRotate && bShift;
    if (Drag.bCopyGesture)
    {
        if (ABTBBuildStage* Stage = GetStage())
        {
            Stage->ClearGhost();
        }
        const FVector TargetCenter = Drag.InitialCenter + Drag.Axis * (Steps * Workshop->GetGridSizeCm());
        if (bShift && Workshop->DuplicateTowardAxisTarget(Drag.Axis, TargetCenter))
        {
            // Rebase only the selection guard. The mouse projection stays anchored at the original press.
            Drag.BlockId = Workshop->GetSelectedBlockId();
            Drag.Center = Workshop->GetSelectedBlock()->CenterCm;
        }
        return;
    }
    FBuildPreviewResult Preview;
    if (Workshop->PreviewAxisEdit(Drag.Axis, Steps, Drag.bRotate, false, Preview))
    {
        // A blocked position does not discard the last valid pose, as in the Unity drag.
        Drag.Steps = Steps;
    }
    if (ABTBBuildStage* Stage = GetStage())
    {
        Stage->SetGhost(Preview);
    }
}

void ABTBBuildPlayerController::CancelAxisDrag()
{
    if (AxisDrag.IsSet())
    {
        AxisDrag.Reset();
        if (ABTBBuildStage* Stage = GetStage())
        {
            Stage->ClearGhost();
        }
    }
}

void ABTBBuildPlayerController::ReleaseAxisDrag()
{
    if (!AxisDrag.IsSet() || !IsEditingWorld())
    {
        CancelAxisDrag();
        return;
    }
    if (AxisDrag->bCopyGesture || (!AxisDrag->bRotate &&
        (IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift))))
    {
        UpdateAxisDrag();
        CancelAxisDrag();
        return;
    }
    UpdateAxisDrag();
    if (!AxisDrag.IsSet())
    {
        return;
    }
    const FAxisDrag Drag = AxisDrag.GetValue();
    CancelAxisDrag();
    if (Drag.Steps == 0)
    {
        return;
    }
    auto* Workshop = GetBuildMode()->GetWorkshop();
    FString Error;
    if (!(Drag.bRotate ? Workshop->RotateSelected(Drag.Axis, 90.0f * Drag.Steps, Error)
                       : Workshop->MoveSelected(Drag.Axis, Drag.Steps, false, Error)))
    {
        ShowError(Error);
    }
}
