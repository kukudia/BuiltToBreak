// Implements the grid anchor math and the undo stack for editing one construct.
#include "Build/BuildGrid.h"
#include "Design/StructuralMaterials.h"
#include "Misc/Guid.h"

namespace BTB::Build
{
namespace
{
double Parity(int32 Cells)
{
    return Cells % 2 != 0 ? 1.0 : 0.0;
}

bool IsFiniteTransform(const FVector& CenterCm, const FQuat& Rotation)
{
    return !CenterCm.ContainsNaN() && FMath::IsFinite(CenterCm.X) && FMath::IsFinite(CenterCm.Y) &&
        FMath::IsFinite(CenterCm.Z) && !Rotation.ContainsNaN();
}
}

FBuildGeometry::FBuildGeometry(float InGridSizeCm)
    : GridSizeCm(FMath::Max(0.0001f, InGridSizeCm))
{
}

FQuat FBuildGeometry::SnapRotationToGrid(const FQuat& Rotation)
{
    const FRotator Euler = Rotation.Rotator();
    const auto SnapAngle = [](double Degrees)
    {
        // Unity's Mathf.RoundToInt rounds halves to even; a drift of exactly 45 degrees therefore
        // resolves the same way on both engines.
        const int32 QuarterTurns = static_cast<int32>(FMath::RoundHalfToEven(Degrees / 90.0));
        const int32 Wrapped = ((QuarterTurns % 4) + 4) % 4;
        return static_cast<float>(Wrapped * 90.0);
    };
    return FRotator(SnapAngle(Euler.Pitch), SnapAngle(Euler.Yaw), SnapAngle(Euler.Roll)).Quaternion();
}

FVector FBuildGeometry::CalculateRotationPosition(const FVector& StartCenterCm, const FQuat& StartRotation,
    const FQuat& TargetRotation, const FIntVector& Dimensions) const
{
    // The anchor is the integer cell the block's minimum corner sits in. Offsets use only dimension
    // parity; a reversed or 180-degree turn must not shift the block by an extra cell.
    const FVector LocalOffset(Parity(Dimensions.X), Parity(Dimensions.Y), Parity(Dimensions.Z));
    const FVector OldOffset = SnapRotationToGrid(StartRotation).RotateVector(LocalOffset);
    const FVector NewOffset = SnapRotationToGrid(TargetRotation).RotateVector(LocalOffset);
    const double Grid = GridSizeCm;
    FVector Anchor;
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        Anchor[Axis] = FMath::RoundHalfToEven(
            StartCenterCm[Axis] / Grid - FMath::Abs(FMath::RoundHalfToEven(OldOffset[Axis])) * 0.5);
    }
    FVector Result;
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        Result[Axis] = static_cast<float>((Anchor[Axis] * 2.0 + FMath::Abs(FMath::RoundHalfToEven(NewOffset[Axis])))
            * (Grid * 0.5));
    }
    return Result;
}

FVector FBuildGeometry::SnapCenterByMinCorner(const FVector& TargetCenterCm, const FQuat& TargetRotation,
    const FIntVector& Dimensions) const
{
    return CalculateRotationPosition(TargetCenterCm, TargetRotation, TargetRotation, Dimensions);
}

FBox FBuildGeometry::GetBounds(const FVector& CenterCm, const FQuat& Rotation, const FIntVector& Dimensions) const
{
    const FVector Half(static_cast<float>(Dimensions.X), static_cast<float>(Dimensions.Y),
        static_cast<float>(Dimensions.Z));
    const FVector HalfSize = Half * GridSizeCm * 0.5f;
    const FMatrix Rotated = Rotation.ToMatrix();
    FVector Extent;
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        Extent[Axis] = static_cast<float>(FMath::Abs(Rotated.M[Axis][0]) * HalfSize.X +
            FMath::Abs(Rotated.M[Axis][1]) * HalfSize.Y + FMath::Abs(Rotated.M[Axis][2]) * HalfSize.Z);
    }
    return FBox(CenterCm - Extent, CenterCm + Extent);
}

bool FBuildGeometry::Overlaps(const FBox& A, const FBox& B)
{
    return A.Min.X < B.Max.X && B.Min.X < A.Max.X &&
        A.Min.Y < B.Max.Y && B.Min.Y < A.Max.Y &&
        A.Min.Z < B.Max.Z && B.Min.Z < A.Max.Z;
}

FBuildSession::FBuildSession(const Design::FDesignCatalog& InCatalog, float GridSizeCm)
    : Catalog(&InCatalog)
    , Geometry(GridSizeCm)
{
}

const Design::FDesignPartDefinition* FBuildSession::FindDefinition(const FString& PartTypeId) const
{
    return Catalog->FindByPredicate([&PartTypeId](const Design::FDesignPartDefinition& Entry)
    {
        return Entry.Id.Equals(PartTypeId, ESearchCase::CaseSensitive);
    });
}

int32 FBuildSession::GetCockpitCount() const
{
    int32 Count = 0;
    for (const FPlacedBlock& Block : Blocks)
    {
        const Design::FDesignPartDefinition* Definition = FindDefinition(Block.PartTypeId);
        Count += Definition && Definition->bCockpit ? 1 : 0;
    }
    return Count;
}

bool FBuildSession::IsBlocked(const FPlacedBlock& Candidate, int32 IgnoreBlockId) const
{
    const FBox CandidateBounds = Geometry.GetBounds(Candidate.CenterCm, Candidate.Rotation, Candidate.Dimensions);
    for (const FPlacedBlock& Other : Blocks)
    {
        if (Other.Id == IgnoreBlockId)
        {
            continue;
        }
        if (FBuildGeometry::Overlaps(CandidateBounds, Geometry.GetBounds(Other.CenterCm, Other.Rotation,
            Other.Dimensions)))
        {
            return true;
        }
    }
    return false;
}

const FPlacedBlock* FBuildSession::FindBlock(int32 BlockId) const
{
    return Blocks.FindByPredicate([BlockId](const FPlacedBlock& Block)
    {
        return Block.Id == BlockId;
    });
}

bool FBuildSession::BuildCandidate(const FString& PartTypeId, const FVector& RequestedCenterCm,
    const FQuat& RequestedRotation, FPlacedBlock& OutBlock, FString& OutReason) const
{
    const Design::FDesignPartDefinition* Definition = FindDefinition(PartTypeId);
    if (!Definition)
    {
        OutReason = TEXT("Unknown part type");
        return false;
    }
    if (Definition->GridSizeCells.GetMin() <= 0)
    {
        OutReason = TEXT("Part has no valid grid footprint");
        return false;
    }
    if (Definition->bCockpit && GetCockpitCount() >= 1)
    {
        OutReason = TEXT("A modular unit must have exactly one Cockpit");
        return false;
    }

    OutBlock = FPlacedBlock();
    OutBlock.Id = NextBlockId;
    OutBlock.PartTypeId = PartTypeId;
    OutBlock.Dimensions = Definition->GridSizeCells;
    OutBlock.Rotation = FBuildGeometry::SnapRotationToGrid(RequestedRotation);
    OutBlock.CenterCm = Geometry.SnapCenterByMinCorner(RequestedCenterCm, RequestedRotation, OutBlock.Dimensions);
    if (!IsFiniteTransform(OutBlock.CenterCm, OutBlock.Rotation))
    {
        OutReason = TEXT("Placement is not finite");
        return false;
    }
    if (IsBlocked(OutBlock, INDEX_NONE))
    {
        OutReason = TEXT("Placement overlaps another block");
        return false;
    }
    OutReason.Reset();
    return true;
}

bool FBuildSession::ValidatePlacement(const FString& PartTypeId, const FVector& RequestedCenterCm,
    const FQuat& RequestedRotation, FString& OutReason) const
{
    FPlacedBlock Candidate;
    return BuildCandidate(PartTypeId, RequestedCenterCm, RequestedRotation, Candidate, OutReason);
}

bool FBuildSession::ValidatePose(const FPlacedBlock& Candidate, int32 IgnoreBlockId, FString& OutReason) const
{
    if (IsBlocked(Candidate, IgnoreBlockId))
    {
        OutReason = TEXT("The edit overlaps another block.");
        return false;
    }
    OutReason.Reset();
    return true;
}

bool FBuildSession::Place(const FString& PartTypeId, const FVector& RequestedCenterCm,
    const FQuat& RequestedRotation, FString& OutReason, const FString& MaterialId)
{
    FPlacedBlock Block;
    if (!BuildCandidate(PartTypeId, RequestedCenterCm, RequestedRotation, Block, OutReason))
    {
        return false;
    }

    if (!MaterialId.IsEmpty() && (!Design::FindStructuralMaterial(MaterialId) ||
        !Design::SupportsStructuralMaterial(*FindDefinition(PartTypeId))))
    {
        OutReason = TEXT("Unsupported structural material.");
        return false;
    }
    Block.MaterialId = MaterialId;
    ++NextBlockId;
    Block.DesignPartId = FGuid::NewGuid().ToString(EGuidFormats::Digits);
    Blocks.Add(Block);
    FAction Action;
    Action.Before = AbsentBlock();
    Action.After = Block;
    Push(Action);
    OutReason.Reset();
    return true;
}

bool FBuildSession::Delete(int32 BlockId, FString& OutReason)
{
    const int32 Index = Blocks.IndexOfByPredicate([BlockId](const FPlacedBlock& Block)
    {
        return Block.Id == BlockId;
    });
    if (Index == INDEX_NONE)
    {
        OutReason = TEXT("Block does not exist");
        return false;
    }
    const Design::FDesignPartDefinition* Definition = FindDefinition(Blocks[Index].PartTypeId);
    if (Definition && Definition->bCockpit && GetCockpitCount() <= 1)
    {
        OutReason = TEXT("Cannot delete the last Cockpit. A modular unit must have exactly one Cockpit.");
        return false;
    }

    FAction Action;
    Action.Before = Blocks[Index];
    Action.After = AbsentBlock();
    Blocks.RemoveAt(Index);
    Push(Action);
    OutReason.Reset();
    return true;
}

bool FBuildSession::Rotate(int32 BlockId, const FQuat& RequestedRotation, FString& OutReason)
{
    const int32 Index = Blocks.IndexOfByPredicate([BlockId](const FPlacedBlock& Block)
    {
        return Block.Id == BlockId;
    });
    if (Index == INDEX_NONE)
    {
        OutReason = TEXT("Block does not exist");
        return false;
    }

    FPlacedBlock Candidate = Blocks[Index];
    Candidate.Rotation = FBuildGeometry::SnapRotationToGrid(RequestedRotation);
    Candidate.CenterCm = Geometry.CalculateRotationPosition(Blocks[Index].CenterCm, Blocks[Index].Rotation,
        RequestedRotation, Candidate.Dimensions);
    if (!IsFiniteTransform(Candidate.CenterCm, Candidate.Rotation))
    {
        OutReason = TEXT("Rotation is not finite");
        return false;
    }
    if (IsBlocked(Candidate, BlockId))
    {
        OutReason = TEXT("Rotation overlaps another block");
        return false;
    }

    FAction Action;
    Action.Before = Blocks[Index];
    Action.After = Candidate;
    Blocks[Index] = Candidate;
    Push(Action);
    OutReason.Reset();
    return true;
}

bool FBuildSession::Move(int32 BlockId, const FVector& DeltaCm, FString& OutReason)
{
    const int32 Index = Blocks.IndexOfByPredicate([BlockId](const FPlacedBlock& Block)
    {
        return Block.Id == BlockId;
    });
    if (Index == INDEX_NONE)
    {
        OutReason = TEXT("Block does not exist");
        return false;
    }

    FPlacedBlock Candidate = Blocks[Index];
    Candidate.CenterCm = Geometry.SnapCenterByMinCorner(Blocks[Index].CenterCm + DeltaCm,
        Blocks[Index].Rotation, Candidate.Dimensions);
    if (!IsFiniteTransform(Candidate.CenterCm, Candidate.Rotation))
    {
        OutReason = TEXT("Move is not finite");
        return false;
    }
    if (IsBlocked(Candidate, BlockId))
    {
        OutReason = TEXT("Move overlaps another block");
        return false;
    }

    FAction Action;
    Action.Before = Blocks[Index];
    Action.After = Candidate;
    Blocks[Index] = Candidate;
    Push(Action);
    OutReason.Reset();
    return true;
}

bool FBuildSession::ResizeHangar(int32 BlockId, int32 LocalAxis, int32 DeltaMeters, FString& OutReason)
{
    const int32 Index = Blocks.IndexOfByPredicate([BlockId](const FPlacedBlock& Block) { return Block.Id == BlockId; });
    const auto* Definition = Blocks.IsValidIndex(Index) ? FindDefinition(Blocks[Index].PartTypeId) : nullptr;
    if (!Definition || !Definition->bHangar)
    {
        OutReason = TEXT("Select a hangar first.");
        return false;
    }
    if (LocalAxis < 0 || LocalAxis > 2 || (DeltaMeters != 2 && DeltaMeters != -2))
    {
        OutReason = TEXT("Hangar dimensions change in 2 m steps.");
        return false;
    }

    const FPlacedBlock& Before = Blocks[Index];
    FPlacedBlock After = Before;
    After.Dimensions[LocalAxis] += DeltaMeters;
    if (After.Dimensions.GetMin() < 4 || After.Dimensions.GetMax() > 64)
    {
        OutReason = TEXT("The outside dimensions must stay between 4 and 64 m.");
        return false;
    }
    // Hold the local lower corner in place, including when the hangar faces a different direction.
    FVector LocalShift = FVector::ZeroVector;
    LocalShift[LocalAxis] = DeltaMeters * Geometry.GetGridSizeCm() * 0.5;
    After.CenterCm += After.Rotation.RotateVector(LocalShift);
    if (IsBlocked(After, BlockId))
    {
        OutReason = TEXT("The resized hangar would overlap another module.");
        return false;
    }
    Push({Before, After});
    Blocks[Index] = MoveTemp(After);
    OutReason.Reset();
    return true;
}

bool FBuildSession::SetHangarEntrance(int32 BlockId, Siege::EHangarEntrance Entrance, FString& OutReason)
{
    const int32 Index = Blocks.IndexOfByPredicate([BlockId](const FPlacedBlock& Block) { return Block.Id == BlockId; });
    const auto* Definition = Blocks.IsValidIndex(Index) ? FindDefinition(Blocks[Index].PartTypeId) : nullptr;
    if (!Definition || !Definition->bHangar)
    {
        OutReason = TEXT("Select a hangar first.");
        return false;
    }
    if (Entrance != Siege::EHangarEntrance::Front && Entrance != Siege::EHangarEntrance::Roof)
    {
        OutReason = TEXT("Hangars only support a front or roof entrance.");
        return false;
    }
    const FPlacedBlock& Before = Blocks[Index];
    if (Before.HangarEntrance.Get(Siege::EHangarEntrance::Front) == Entrance)
    {
        OutReason = TEXT("The hangar already faces that way.");
        return false;
    }
    FPlacedBlock After = Before;
    After.HangarEntrance = Entrance;
    Push({Before, After});
    Blocks[Index] = MoveTemp(After);
    OutReason.Reset();
    return true;
}

void FBuildSession::Push(const FAction& Action)
{
    UndoStack.Add(Action);
    RedoStack.Reset();
}

void FBuildSession::ApplyState(const FAction& Action, bool bBefore)
{
    const FPlacedBlock& State = bBefore ? Action.Before : Action.After;
    const int32 BlockId = Action.Before.Id != INDEX_NONE ? Action.Before.Id : Action.After.Id;
    const int32 Index = Blocks.IndexOfByPredicate([BlockId](const FPlacedBlock& Block)
    {
        return Block.Id == BlockId;
    });
    if (State.Id == INDEX_NONE)
    {
        if (Index != INDEX_NONE)
        {
            Blocks.RemoveAt(Index);
        }
        return;
    }
    if (Index == INDEX_NONE)
    {
        Blocks.Add(State);
    }
    else
    {
        Blocks[Index] = State;
    }
}

bool FBuildSession::Undo()
{
    if (UndoStack.IsEmpty())
    {
        return false;
    }
    const FAction Action = UndoStack.Pop(EAllowShrinking::No);
    ApplyState(Action, true);
    RedoStack.Add(Action);
    return true;
}

bool FBuildSession::Redo()
{
    if (RedoStack.IsEmpty())
    {
        return false;
    }
    const FAction Action = RedoStack.Pop(EAllowShrinking::No);
    ApplyState(Action, false);
    UndoStack.Add(Action);
    return true;
}

void FBuildSession::ClearHistory()
{
    UndoStack.Reset();
    RedoStack.Reset();
}

Design::FDesignDocument FBuildSession::ExportDesign(const FString& DesignId) const
{
    Design::FDesignDocument Design;
    Design.Id = DesignId;
    Design.SourceFields = DesignSourceFields;
    Design.CorePartId = CorePartId;
    Design.Foundation = Foundation;
    Design.bOutpost = bOutpost;
    Design.Outpost = Outpost;
    Design.Parts.Reserve(Blocks.Num());
    for (const FPlacedBlock& Block : Blocks)
    {
        Design::FDesignPart Part;
        Part.Id = Block.DesignPartId;
        Part.Cargo = Block.Cargo;
        Part.SourceFields = Block.SourceFields;
        Part.HangarEntrance = Block.HangarEntrance;
        Part.TypeId = Block.PartTypeId;
        Part.MaterialId = Block.MaterialId;
        if (const Design::FDesignPartDefinition* Definition = FindDefinition(Block.PartTypeId))
        {
            Part.ResourcePath = Definition->UnityPath;
        }
        Part.LocalTransform = FTransform(Block.Rotation, Block.CenterCm,
            FVector(Block.Dimensions.X, Block.Dimensions.Y, Block.Dimensions.Z));
        Design.Parts.Add(MoveTemp(Part));
    }
    return Design;
}

bool FBuildSession::ImportDesign(const Design::FDesignDocument& Design, FString& OutError)
{
    TArray<FPlacedBlock> Candidate;
    Candidate.Reserve(Design.Parts.Num());
    int32 Cockpits = 0;
    for (const Design::FDesignPart& Part : Design.Parts)
    {
        const Design::FDesignPartDefinition* Definition = FindDefinition(Part.TypeId);
        if (!Definition)
        {
            OutError = FString::Printf(TEXT("Unknown part type on instance %s (type %s)"), *Part.Id, *Part.TypeId);
            return false;
        }
        const FVector Scale = Part.LocalTransform.GetScale3D();
        FIntVector Dimensions;
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            const double Cells = FMath::RoundToDouble(Scale[Axis]);
            if (Cells < 1.0 || Cells > 64.0 || !FMath::IsNearlyEqual(Scale[Axis], Cells, 0.01))
            {
                OutError = FString::Printf(TEXT("Instance %s has a non-integer grid footprint"), *Part.Id);
                return false;
            }
            Dimensions[Axis] = static_cast<int32>(Cells);
        }
        if (!IsFiniteTransform(Part.LocalTransform.GetLocation(), Part.LocalTransform.GetRotation()))
        {
            OutError = FString::Printf(TEXT("Instance %s has an invalid pose"), *Part.Id);
            return false;
        }
        if (Definition->bCockpit)
        {
            ++Cockpits;
            if (Cockpits > 1)
            {
                OutError = TEXT("A modular unit must have exactly one Cockpit");
                return false;
            }
        }

        FPlacedBlock& Block = Candidate.AddDefaulted_GetRef();
        Block.Id = Candidate.Num() - 1;
        Block.PartTypeId = Part.TypeId;
        Block.MaterialId = Part.MaterialId;
        Block.DesignPartId = Part.Id;
        Block.Cargo = Part.Cargo;
        Block.SourceFields = Part.SourceFields;
        Block.HangarEntrance = Part.HangarEntrance;
        Block.Dimensions = Dimensions;
        Block.CenterCm = Part.LocalTransform.GetLocation();
        Block.Rotation = FBuildGeometry::SnapRotationToGrid(Part.LocalTransform.GetRotation());
    }

    Blocks = MoveTemp(Candidate);
    DesignSourceFields = Design.SourceFields;
    CorePartId = Design.CorePartId;
    Foundation = Design.Foundation;
    bOutpost = Design.bOutpost;
    Outpost = Design.Outpost;
    NextBlockId = Blocks.Num();
    ClearHistory();
    OutError.Reset();
    return true;
}
}
