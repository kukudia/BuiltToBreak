// Ports Unity's BuildManager coordination without engine actors: one active design target, grid edits
// with undo/redo, single-cockpit/structure rules, ghost placement queries, statistics and autosave.
// The world layer owns rendering, input, UI, audio and debug drawing; the core only publishes events.
#pragma once

#include "Build/BuildGrid.h"
#include "Build/BuildLibrary.h"
#include "Build/BuildTypes.h"
#include "CoreMinimal.h"

namespace BTB::Build
{
DECLARE_MULTICAST_DELEGATE(FBTBBuildWorkshopChanged);
DECLARE_MULTICAST_DELEGATE_TwoParams(FBTBBuildWorkshopAction, EBuildAction, int32);

struct FBuildWorkshopStats
{
    int32 BlockCount = 0;
    int32 CockpitCount = 0;
    int32 UniquePartTypes = 0;
    float MassKg = 0.0f;
    float MaxDurability = 0.0f;
    float RequiredPower = 0.0f;
    float GeneratorOutput = 0.0f;
};

// Unity ActionManager counters. Total counts committed edits (not undo/redo), matching CountAction.
struct FBuildActionCounts
{
    int32 Total = 0;
    int32 Created = 0;
    int32 Deleted = 0;
    int32 Moved = 0;
    int32 Rotated = 0;
    int32 Undone = 0;
    int32 Redone = 0;
};

struct FBuildPreviewResult
{
    TOptional<Siege::EHangarEntrance> HangarEntrance;
    bool bHit = false;
    bool bValid = false;
    FString PartTypeId;
    FVector CenterCm = FVector::ZeroVector;
    FQuat Rotation = FQuat::Identity;
    FIntVector Dimensions = FIntVector::ZeroValue;
    int32 HitBlockId = INDEX_NONE;
    FVector HitNormal = FVector::ZeroVector;
    TArray<FPlacedBlock> Group;
    TOptional<FVector> Anchor;
    FString Reason;
};

class BTBRUNTIME_API FBuildWorkshop
{
public:
    static constexpr float DefaultGridSizeCm = 100.0f;
    static constexpr float DefaultBuildRangeCm = 1500.0f;
    static constexpr float DefaultStructureBuildRangeCm = 3000.0f;

    FBuildWorkshop();

    // Loads the part catalog and prepares the library. No target is active until SwitchTarget(Kind).
    bool Initialize(const FString& InRootDirectory, FString& OutError);
    bool IsInitialized() const { return bInitialized; }
    const Design::FDesignCatalog& GetCatalog() const { return Catalog; }
    FBuildLibrary& GetLibrary() { return Library; }
    const FBuildLibrary& GetLibrary() const { return Library; }

    const FBuildTargetContext& GetTarget() const { return Target; }
    EBuildTargetKind GetTargetKind() const { return Target.Kind; }
    FString GetCurrentName() const { return Target.Name; }
    FString GetCurrentPath() const { return Target.IsValid() ? Library.GetPath(Target.Kind, Target.Name) : FString(); }

    const FBuildSession& GetSession() const { return *Session; }
    const FBuildWorkshopStats& GetStats() const { return Stats; }
    const FBuildActionCounts& GetActionCounts() const { return Counts; }

    // Required because the session is replaced on every target switch. Kept explicit to avoid null derefs.
    bool HasSession() const { return Session.IsValid(); }

    float GetGridSizeCm() const { return GridSizeCm; }
    float GetBuildRangeCm() const { return Target.IsStructure() ? StructureBuildRangeCm : BuildRangeCm; }
    void SetBuildRanges(float InBuildRangeCm, float InStructureRangeCm);
    void SetCameraLocation(const FVector& InCameraLocationCm) { CameraLocationCm = InCameraLocationCm; }
    const FVector& GetCameraLocation() const { return CameraLocationCm; }

    // Unity BuildType. Leaving Build clears the pending part, as SetBuildType does in the source.
    EBuildTool GetTool() const { return Tool; }
    void SetTool(EBuildTool InTool);
    bool SetPendingMaterial(const FString& Id);
    const FString& GetPendingMaterialId() const { return PendingMaterialId; }
    const FString& GetPendingPartId() const { return PendingPartId; }
    bool SetPendingPart(const FString& PartTypeId, FString& OutError);
    const FQuat& GetPendingRotation() const { return PendingRotation; }
    void RotatePending(int32 QuarterTurns);
    bool IsAutoOrientEnabled() const { return bAutoOrient; }
    void SetAutoOrientEnabled(bool bEnabled) { bAutoOrient = bEnabled; }

    const Design::FDesignPartDefinition* FindPart(const FString& PartTypeId) const;
    // Catalog order used by the palette. Display names strip the Unity resource path.
    TArray<FString> GetPartIds() const;
    static FString PartDisplayName(const Design::FDesignPartDefinition& Definition);

    TArray<FString> ListTargets(EBuildTargetKind Kind) const;
    TArray<FString> ListOutpostBuildingExamples() const;
    TArray<FString> ListOutpostEnemies() const;
    bool CopyOutpostBuildingExample(const FString& Name, FString& OutError);
    bool GenerateOutpostForEnemy(const FString& EnemyName, FString& OutError);

    // A missing file opens an in-memory draft. NewTarget writes an explicit named placeholder.
    bool SwitchTarget(EBuildTargetKind Kind, const FString& Name, FString& OutError);
    // Remembers one name per kind and picks the first existing target when the remembered one is gone.
    bool SwitchTargetKind(EBuildTargetKind Kind, FString& OutError);
    bool NewTarget(EBuildTargetKind Kind, const FString& Name, FString& OutError);
    // Prepares a candidate session, publishes the new file, then switches without a second fallible open.
    bool CreateAndOpenVehicle(const FString& Name, const Design::FDesignDocument& Document, FString& OutError);
    bool ReloadTarget(FString& OutError);
    bool SaveCurrent(FString& OutError);
    // An empty EnemyName edits the embedded snapshot; a name adds a copy from the enemy library.
    bool SaveOutpostDefender(int32 Index, const FString& EnemyName, const FVector& DeploymentCm,
        double YawDegrees, double ActivationDistanceCm, FString& OutError);
    bool RemoveOutpostDefender(int32 Index, FString& OutError);
    bool SetOutpostEnabled(bool bEnabled, FString& OutError);
    bool RenameTarget(const FString& NewName, FString& OutError);
    bool DuplicateTarget(FString& OutDuplicateName, FString& OutError);
    bool DeleteTarget(EBuildTargetKind Kind, const FString& Name, FString& OutError);

    bool SelectAll();
    bool IsAllSelected() const { return bAllSelected; }

    bool SelectBlock(int32 BlockId);
    void ClearSelection();
    int32 GetSelectedBlockId() const { return SelectedBlockId; }
    const FPlacedBlock* GetSelectedBlock() const;

    // Math ray pick against exact grid bounds. Returns the nearest block and its face normal.
    bool PickBlock(const FVector& RayOrigin, const FVector& RayDirection, float MaxDistanceCm, int32& OutBlockId,
        FVector& OutPointCm, FVector& OutNormal) const;

    // Unity BuildPreview.Poll: connector-adjacent candidate when a block is hit, otherwise the ground plane.
    // Never mutates the construct.
    struct FPort
    {
        int32 Owner;
        FVector Position;
        FVector Normal;
    };
    const TArray<FPort>& ExposedPorts() const;
    bool PreviewAt(const FVector& RayOrigin, const FVector& RayDirection, FBuildPreviewResult& OutPreview) const;
    bool PlacePreview(const FVector& RayOrigin, const FVector& RayDirection, FString& OutError);

    bool PreviewAxisEdit(const FVector& Axis, int32 Steps, bool bRotate, bool bDuplicate,
        FBuildPreviewResult& Out) const;
    bool DeleteSelected(FString& OutError);
    bool ResizeSelectedHangar(int32 LocalAxis, int32 DeltaMeters, FString& OutError);
    // Flips the selected bay between its front and roof opening; the design stores the choice.
    bool ToggleSelectedHangarEntrance(FString& OutError);
    // Duplicates instead of moving when bDuplicate is set (Unity Shift+move).
    bool MoveSelected(const FVector& WorldAxis, int32 Steps, bool bDuplicate, FString& OutError);
    // Copies one adjacent part toward the snapped drag target and advances selection on success.
    bool DuplicateTowardAxisTarget(const FVector& WorldAxis, const FVector& TargetCenterCm);
    // Applies a snapped quarter turn around a world axis (Unity rotate axis handle).
    bool RotateSelected(const FVector& WorldAxis, float Degrees, FString& OutError);
    bool Undo(FString& OutError);
    bool Redo(FString& OutError);

    const FString& GetStatus() const { return Status; }
    void SetStatus(const FString& InStatus) { Status = InStatus; }
    const FString& GetLastError() const { return LastError; }

    // Presentation hooks. AddUObject is safe for widgets and actors because it weakly binds the receiver.
    FBTBBuildWorkshopChanged OnChanged;
    FBTBBuildWorkshopAction OnAction;

private:
    FString& NameForKind(EBuildTargetKind Kind);
    const FString& NameForKind(EBuildTargetKind Kind) const;
    void UpdateStats();
    void CountAction(EBuildAction Action);
    bool SaveInternal(FString& OutError, bool bGeometryEdited = false);
    bool SaveOutpost(Design::FOutpostDefinition Definition, bool bEnabled, FString& OutError);
    bool LoadOutpostEnemy(const FString& Name, Design::FDesignDocument& OutEnemy, FString& OutError) const;
    bool FindAvailableOutpostName(const FString& Name, FString& OutName, FString& OutError) const;
    // Source behaviour: every committed edit is written immediately. A failed write leaves the edit in
    // memory and surfaces through LastError instead of rolling the session back.
    void Autosave();
    void Broadcast(EBuildAction Action, int32 BlockId);
    void CommitTarget(const FBuildTargetContext& Context, TUniquePtr<FBuildSession> Candidate);
    void ResetEmptySession(const FBuildTargetContext& Context);

    bool bAutoOrient = false;
    Design::FDesignCatalog Catalog;
    FBuildLibrary Library;
    TUniquePtr<FBuildSession> Session;
    FBuildTargetContext Target;
    FBuildWorkshopStats Stats;
    FBuildActionCounts Counts;

    FString PlayerDesignName = TEXT("My Design");
    FString EnemyDesignName = TEXT("default_enemy");
    FString BuildingDesignName = TEXT("Untitled");
    FString BaseDesignName = TEXT("Untitled");

    void UpdateGroupHandle();
    bool CommitGroup(TArray<FPlacedBlock>&& Blocks, EBuildAction Action, FString& Error);
    mutable TArray<FPort> Ports;
    mutable bool bPortsDirty = true;
    FPlacedBlock GroupHandle;
    bool bAllSelected = false;
    int32 SelectedBlockId = INDEX_NONE;
    EBuildTool Tool = EBuildTool::Select;
    FString PendingPartId;
    FString PendingMaterialId;
    FQuat PendingRotation = FQuat::Identity;
    FVector CameraLocationCm = FVector(0.0f, -1000.0f, 400.0f);
    float GridSizeCm = DefaultGridSizeCm;
    float BuildRangeCm = DefaultBuildRangeCm;
    float StructureBuildRangeCm = DefaultStructureBuildRangeCm;
    FString Status;
    FString LastError;
    bool bInitialized = false;
};
}
