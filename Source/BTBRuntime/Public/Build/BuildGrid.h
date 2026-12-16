// Ports Unity's parity-aware grid placement and the build undo stack without touching engine actors.
#pragma once

#include "CoreMinimal.h"
#include "Design/DesignStore.h"

namespace BTB::Build
{
constexpr float DefaultGridSizeCm = 100.0f;

// One placed block. Dimensions are grid cells in UE axes.
struct FPlacedBlock
{
    int32 Id = INDEX_NONE;
    FString PartTypeId;
    FString MaterialId;
    FIntVector Dimensions = FIntVector(1, 1, 1);
    FVector CenterCm = FVector::ZeroVector;
    FQuat Rotation = FQuat::Identity;
    // The gameplay pick ID is local; the persisted ID links data such as cargo and siegeCoreId.
    FString DesignPartId;
    TOptional<TArray<Salvage::FCargoItem>> Cargo;
    TSharedPtr<const FJsonObject> SourceFields;
    TOptional<Siege::EHangarEntrance> HangarEntrance;
};

// Unity BuildPlacementGeometry. Placement, move and rotate share one integer anchor so a turned block keeps
// the cell it occupied; odd dimensions center on half cells and even dimensions on whole cells.
class BTBRUNTIME_API FBuildGeometry
{
public:
    explicit FBuildGeometry(float GridSizeCm = DefaultGridSizeCm);

    // Unity SnapRotationToGrid: each Euler component rounds to the nearest quarter turn.
    static FQuat SnapRotationToGrid(const FQuat& Rotation);

    // Unity SnapCenterByMinCorner, which forwards to CalculateRotationPosition with equal rotations.
    FVector SnapCenterByMinCorner(const FVector& TargetCenterCm, const FQuat& TargetRotation,
        const FIntVector& Dimensions) const;

    // Unity CalculateRotationPosition. Unity's Mathf.Round rounds halves to even, so it is preserved here.
    FVector CalculateRotationPosition(const FVector& StartCenterCm, const FQuat& StartRotation,
        const FQuat& TargetRotation, const FIntVector& Dimensions) const;

    // Axis-aligned bounds. Quarter-turn rotations keep this exact instead of conservative.
    FBox GetBounds(const FVector& CenterCm, const FQuat& Rotation, const FIntVector& Dimensions) const;

    // Strict overlap: a shared face is not a collision, matching the 10 cm gap between snapped blocks.
    static bool Overlaps(const FBox& A, const FBox& B);

    float GetGridSizeCm() const { return GridSizeCm; }

private:
    float GridSizeCm;
};

// Undo/redo stack over one editable construct. Every action restores exact placement and part counts.
class BTBRUNTIME_API FBuildSession
{
public:
    // The catalog is borrowed and must outlive the session.
    explicit FBuildSession(const Design::FDesignCatalog& Catalog, float GridSizeCm = DefaultGridSizeCm);

    // Snaps the requested pose, rejects unknown parts, a second cockpit and overlapping placements.
    bool Place(const FString& PartTypeId, const FVector& RequestedCenterCm, const FQuat& RequestedRotation,
        FString& OutReason, const FString& MaterialId = FString());
    // Same placement path with an explicitly supplied persistent ID, for deterministic construction.
    bool PlaceWithInstanceId(const FString& PartTypeId, const FVector& RequestedCenterCm, const FQuat& RequestedRotation,
        const FString& InstanceId, FString& OutReason, const FString& MaterialId = FString());
    // Same checks as Place without mutating the construct or history. Ghost previews use this.
    bool ValidatePlacement(const FString& PartTypeId, const FVector& RequestedCenterCm,
        const FQuat& RequestedRotation, FString& OutReason) const;
    bool ValidatePose(const FPlacedBlock& Candidate, int32 IgnoreBlockId, FString& OutReason) const;
    bool Duplicate(const FPlacedBlock& Candidate, FString& OutReason);
    bool ValidateDuplicate(const FPlacedBlock& Candidate, FString& OutReason) const;
    bool Delete(int32 BlockId, FString& OutReason);
    bool Rotate(int32 BlockId, const FQuat& RequestedRotation, FString& OutReason);
    bool Move(int32 BlockId, const FVector& DeltaCm, FString& OutReason);
    bool ResizeHangar(int32 BlockId, int32 LocalAxis, int32 DeltaMeters, FString& OutReason);
    // Unity ChangeHangarEntranceAction; the old entrance stays in the undo stack with the exact block.
    bool SetHangarEntrance(int32 BlockId, Siege::EHangarEntrance Entrance, FString& OutReason);

    bool Undo();
    bool Redo();
    void ClearHistory();

    int32 GetBlockCount() const { return Blocks.Num(); }
    const FPlacedBlock* FindBlock(int32 BlockId) const;
    const TArray<FPlacedBlock>& GetBlocks() const { return Blocks; }
    int32 GetUndoCount() const { return UndoStack.Num(); }
    int32 GetRedoCount() const { return RedoStack.Num(); }
    int32 GetCockpitCount() const;
    const FBuildGeometry& GetGeometry() const { return Geometry; }

    // Exports the current construct. Instance ids stay stable across saves so undo targets survive a round trip.
    Design::FDesignDocument ExportDesign(const FString& DesignId) const;
    // Replaces the construct and clears history. Fails without publishing on unknown parts or multiple cockpits.
    bool ImportDesign(const Design::FDesignDocument& Design, FString& OutError);
    void SetFoundation(const TOptional<Design::FDesignFoundation>& Value) { Foundation = Value; }
    const TOptional<Design::FOutpostDefinition>& GetOutpost() const { return Outpost; }
    bool IsOutpostEnabled() const { return bOutpost; }
    void SetOutpost(Design::FOutpostDefinition Definition, bool bEnabled)
    {
        Outpost = MoveTemp(Definition);
        bOutpost = bEnabled;
    }

private:
    friend class FBuildWorkshop;
    void CommitGroup(TArray<FPlacedBlock>&& Result);
    struct FAction
    {
        // An absent side has Id == INDEX_NONE.
        FPlacedBlock Before;
        FPlacedBlock After;
        TArray<FPlacedBlock> BeforeGroup;
        TArray<FPlacedBlock> AfterGroup;
    };

    const Design::FDesignPartDefinition* FindDefinition(const FString& PartTypeId) const;
    // Resolves a definition into the exact block Place would commit, including the snapped pose.
    bool BuildCandidate(const FString& PartTypeId, const FVector& RequestedCenterCm,
        const FQuat& RequestedRotation, FPlacedBlock& OutBlock, FString& OutReason) const;
    bool PlaceInternal(const FString& PartTypeId, const FVector& RequestedCenterCm, const FQuat& RequestedRotation,
        FString& OutReason, const FString& MaterialId, const FString* InstanceId);
    bool IsBlocked(const FPlacedBlock& Candidate, int32 IgnoreBlockId) const;
    void ApplyState(const FAction& Action, bool bBefore);
    void Push(const FAction& Action);
    static FPlacedBlock AbsentBlock() { return FPlacedBlock(); }

    const Design::FDesignCatalog* Catalog = nullptr;
    FBuildGeometry Geometry;
    TArray<FPlacedBlock> Blocks;
    TSharedPtr<const FJsonObject> DesignSourceFields;
    FString CorePartId;
    TOptional<Design::FDesignFoundation> Foundation;
    bool bOutpost = false;
    TOptional<Design::FOutpostDefinition> Outpost;
    TArray<FAction> UndoStack;
    TArray<FAction> RedoStack;
    int32 NextBlockId = 0;
};
}
