// Implements the workshop coordinator. Every public edit validates first, commits to the session, then
// autosaves so the source's "save on every edit" behaviour survives a crash between actions.
#include "Build/BuildWorkshop.h"
#include "UI/BTBLanguage.h"

#include "Design/Parts/PartCatalog.h"
#include "Design/StructuralMaterials.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace BTB::Build
{
namespace
{
bool IsWithinRangeOf(const FVector& PointCm, const FVector& CameraCm, float RangeCm)
{
    return FVector::DistSquared(PointCm, CameraCm) <= static_cast<double>(RangeCm) * RangeCm;
}

// Keep the smallest grid rotation from the current pose for a restricted prefab.
FQuat OrientTowardSurface(const Design::FDesignPartDefinition& Part, const FQuat& Base, const FVector& Normal)
{
    if (Part.bHangar || !Part.Connection.IsSet() || !Part.Connection->bAutoOrient)
    {
        return Base;
    }
    FQuat Best = Base;
    double SmallestAngle = TNumericLimits<double>::Max();
    for (const auto& Connector : Part.Connection->Connectors)
    {
        const FQuat Candidate = FBuildGeometry::SnapRotationToGrid(
            FQuat::FindBetweenNormals(Base.RotateVector(Connector.Normal), -Normal) * Base);
        const double Angle = Base.AngularDistance(Candidate);
        if (Angle < SmallestAngle)
        {
            SmallestAngle = Angle;
            Best = Candidate;
        }
    }
    return Best;
}

FString MakeDefaultName(EBuildTargetKind Kind)
{
    switch (Kind)
    {
    case EBuildTargetKind::PlayerDesign: return TEXT("My Design");
    case EBuildTargetKind::EnemyDesign: return TEXT("default_enemy");
    default: return TEXT("Untitled");
    }
}

double AxisEditStrideCm(const FBuildGeometry& Geometry, const FPlacedBlock& Block,
    const FVector& Axis, double GridSizeCm, bool bDuplicate)
{
    if (!bDuplicate)
    {
        return GridSizeCm;
    }
    const FVector Size = Geometry.GetBounds(Block.CenterCm, Block.Rotation, Block.Dimensions).GetSize();
    return GridSizeCm * FMath::Max(1, FMath::RoundToInt((Size | Axis.GetAbs()) / GridSizeCm));
}

// Slab ray/AABB intersection. FBox has no raycast in 5.9, and the build pick must stay exact so a
// quarter-turned block is hit on its real cell rather than a conservative sphere.
bool RayBoxDistance(const FBox& Box, const FVector& Origin, const FVector& Direction, double& OutDistance)
{
    double Minimum = 0.0;
    double Maximum = TNumericLimits<double>::Max();
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        if (FMath::Abs(Direction[Axis]) < 1.0e-9)
        {
            if (Origin[Axis] < Box.Min[Axis] || Origin[Axis] > Box.Max[Axis])
            {
                return false;
            }
            continue;
        }
        double First = (Box.Min[Axis] - Origin[Axis]) / Direction[Axis];
        double Second = (Box.Max[Axis] - Origin[Axis]) / Direction[Axis];
        if (First > Second)
        {
            Swap(First, Second);
        }
        Minimum = FMath::Max(Minimum, First);
        Maximum = FMath::Min(Maximum, Second);
        if (Minimum > Maximum)
        {
            return false;
        }
    }
    OutDistance = Minimum;
    return true;
}
}

FBuildWorkshop::FBuildWorkshop()
    : Session(MakeUnique<FBuildSession>(Catalog, DefaultGridSizeCm))
{
}

bool FBuildWorkshop::Initialize(const FString& InRootDirectory, FString& OutError)
{
    if (!Design::LoadPartCatalog(Catalog, OutError))
    {
        return false;
    }
    Library.SetRootDirectory(InRootDirectory);
    bPortsDirty = true;
    Session = MakeUnique<FBuildSession>(Catalog, GridSizeCm);
    Stats = FBuildWorkshopStats();
    Counts = FBuildActionCounts();
    Target = FBuildTargetContext();
    bAllSelected = false;
    SelectedBlockId = INDEX_NONE;
    bInitialized = true;
    Status = FString::Format(BTB_LABEL("BuildWorkshop.PartCatalogLoadedTypes"), {FString::Printf(TEXT("%d"), Catalog.Num())});
    LastError.Reset();
    OnChanged.Broadcast();
    return true;
}

void FBuildWorkshop::SetBuildRanges(float InBuildRangeCm, float InStructureRangeCm)
{
    BuildRangeCm = FMath::Max(1.0f, InBuildRangeCm);
    StructureBuildRangeCm = FMath::Max(1.0f, InStructureRangeCm);
}

void FBuildWorkshop::SetTool(EBuildTool InTool)
{
    if (Tool == InTool)
    {
        return;
    }
    Tool = InTool;
    if (Tool != EBuildTool::Build)
    {
        PendingPartId.Reset();
    }
    Status = FString::Format(BTB_LABEL("BuildWorkshop.Tool"), {FString::Printf(TEXT("%s"), BuildToolName(Tool))});
    OnChanged.Broadcast();
}

const Design::FDesignPartDefinition* FBuildWorkshop::FindPart(const FString& PartTypeId) const
{
    return Catalog.FindByPredicate([&PartTypeId](const Design::FDesignPartDefinition& Entry)
    {
        return Entry.Id.Equals(PartTypeId, ESearchCase::CaseSensitive);
    });
}

TArray<FString> FBuildWorkshop::GetPartIds() const
{
    TArray<FString> Ids;
    Ids.Reserve(Catalog.Num());
    for (const Design::FDesignPartDefinition& Definition : Catalog)
    {
        if (!Definition.bHangar && Definition.GridSizeCells.GetMax() >= 3)
        {
            continue;
        }
        if ((Definition.bHangar || Definition.bBaseCore) && Target.Kind != EBuildTargetKind::BaseDesign)
        {
            continue;
        }
        Ids.Add(Definition.Id);
    }
    return Ids;
}

FString FBuildWorkshop::PartDisplayName(const Design::FDesignPartDefinition& Definition)
{
    if (Definition.bBaseCore)
    {
        return BTB_LABEL("BuildWorkshop.BaseCore");
    }
    FString Name = FPaths::GetBaseFilename(Definition.UnityPath);
    if (const TCHAR* Label = BTB::UI::FindLabel(TEXT("Parts.") + Name))
    {
        return Label;
    }
    Name.ReplaceInline(TEXT("Armor"), BTB_LABEL("BuildWorkshop.Armor"));
    Name.ReplaceInline(TEXT("Structure_"), BTB_LABEL("BuildWorkshop.Structure"));
    return Name.IsEmpty() ? Definition.Id : Name;
}

bool FBuildWorkshop::SetPendingMaterial(const FString& Id)
{
    if (!Id.IsEmpty())
    {
        return false;
    }
    PendingMaterialId = Id;
    return true;
}

bool FBuildWorkshop::SetPendingPart(const FString& PartTypeId, FString& OutError)
{
    const Design::FDesignPartDefinition* Definition = FindPart(PartTypeId);
    if (!Definition || !GetPartIds().Contains(PartTypeId) || ((Definition->bHangar || Definition->bBaseCore) && Target.Kind != EBuildTargetKind::BaseDesign))
    {
        OutError = FString::Format(BTB_LABEL("BuildWorkshop.UnknownPartType"), {FString::Printf(TEXT("%s"), *PartTypeId)});
        return false;
    }
    PendingPartId = PartTypeId;
    PendingRotation = FQuat::Identity;
    if (bAllSelected)
    {
        ClearSelection();
    }
    Tool = EBuildTool::Build;
    Status = FString::Format(BTB_LABEL("BuildWorkshop.Placing"), {FString::Printf(TEXT("%s"), *PartDisplayName(*Definition))});
    OutError.Reset();
    OnChanged.Broadcast();
    return true;
}

void FBuildWorkshop::RotatePending(int32 QuarterTurns)
{
    if (QuarterTurns == 0)
    {
        return;
    }
    const FQuat Delta(FVector::UpVector, FMath::DegreesToRadians(90.0f * QuarterTurns));
    PendingRotation = FBuildGeometry::SnapRotationToGrid(Delta * PendingRotation);
    OnChanged.Broadcast();
}

FString& FBuildWorkshop::NameForKind(EBuildTargetKind Kind)
{
    switch (Kind)
    {
    case EBuildTargetKind::PlayerDesign: return PlayerDesignName;
    case EBuildTargetKind::EnemyDesign: return EnemyDesignName;
    case EBuildTargetKind::BuildingDesign: return BuildingDesignName;
    case EBuildTargetKind::BaseDesign: return BaseDesignName;
    default: return PlayerDesignName;
    }
}

const FString& FBuildWorkshop::NameForKind(EBuildTargetKind Kind) const
{
    switch (Kind)
    {
    case EBuildTargetKind::PlayerDesign: return PlayerDesignName;
    case EBuildTargetKind::EnemyDesign: return EnemyDesignName;
    case EBuildTargetKind::BuildingDesign: return BuildingDesignName;
    case EBuildTargetKind::BaseDesign: return BaseDesignName;
    default: return PlayerDesignName;
    }
}

TArray<FString> FBuildWorkshop::ListTargets(EBuildTargetKind Kind) const
{
    TArray<FString> Names;
    FString Error;
    Library.List(Kind, Names, Error);
    return Names;
}

bool FBuildWorkshop::SwitchTarget(EBuildTargetKind Kind, const FString& Name, FString& OutError)
{
    if (!bInitialized)
    {
        OutError = BTB_LABEL("BuildWorkshop.TheWorkshopHasNotLoadedItsPart");
        return false;
    }
    FString NameError;
    if (!FBuildLibrary::IsValidName(Name, NameError))
    {
        OutError = NameError;
        return false;
    }
    if (Kind == EBuildTargetKind::Count)
    {
        OutError = BTB_LABEL("BuildWorkshop.UnknownBuildTargetKind");
        return false;
    }
    if (Target.Kind == Kind && Target.Name.Equals(Name, ESearchCase::CaseSensitive))
    {
        OutError.Reset();
        return true;
    }

    const FBuildTargetContext Context(Kind, Name.TrimStartAndEnd());
    Design::FDesignDocument Loaded;
    const bool bExists = Library.Exists(Kind, Context.Name);
    if (bExists)
    {
        if (!Library.Load(Kind, Context.Name, Catalog, Loaded, OutError))
        {
            return false;
        }
    }
    else
    {
        // Entering the scene or browsing a kind is not a create-file command.
        // NewTarget writes the named placeholder; a draft writes only on its first saved edit.
        Loaded = Design::FDesignDocument();
        Loaded.Id = Context.Name;
    }

    // Import into a candidate session so a failed import cannot destroy the open construct.
    TUniquePtr<FBuildSession> Candidate = MakeUnique<FBuildSession>(Catalog, GridSizeCm);
    if (!Candidate->ImportDesign(Loaded, OutError))
    {
        return false;
    }

    CommitTarget(Context, MoveTemp(Candidate));
    OutError.Reset();
    return true;
}

bool FBuildWorkshop::CreateAndOpenVehicle(const FString& Name, const Design::FDesignDocument& Document, FString& OutError)
{
    if (!bInitialized || (Target.Kind != EBuildTargetKind::PlayerDesign && Target.Kind != EBuildTargetKind::EnemyDesign))
    {
        OutError = BTB_LABEL("Build.Generation.Unavailable");
        return false;
    }
    const FBuildTargetContext Context(Target.Kind, Name.TrimStartAndEnd());
    if (!FBuildLibrary::IsValidName(Context.Name, OutError)) { return false; }
    // Also protects a same-name in-memory draft for which there is not yet a file collision.
    if (Target.Name.Equals(Context.Name, ESearchCase::IgnoreCase))
    {
        OutError = BTB_LABEL("Build.Generation.Exists");
        return false;
    }
    TUniquePtr<FBuildSession> Candidate = MakeUnique<FBuildSession>(Catalog, GridSizeCm);
    if (!Candidate->ImportDesign(Document, OutError) ||
        !Library.CreateVehicle(Context.Kind, Context.Name, Catalog, Document, OutError))
    {
        return false;
    }
    CommitTarget(Context, MoveTemp(Candidate));
    OutError.Reset();
    return true;
}

void FBuildWorkshop::CommitTarget(const FBuildTargetContext& Context, TUniquePtr<FBuildSession> Candidate)
{
    bPortsDirty = true;
    Session = MoveTemp(Candidate);
    Target = Context;
    NameForKind(Context.Kind) = Context.Name;
    bAllSelected = false;
    SelectedBlockId = INDEX_NONE;
    LastError.Reset();
    UpdateStats();
    Status = FString::Format(BTB_LABEL("BuildWorkshop.EditingBlocks"), {FString::Printf(TEXT("%s"), Context.GetDisplayName()),
            FString::Printf(TEXT("%s"), *Context.Name),
            FString::Printf(TEXT("%d"), Session->GetBlockCount())});
    Broadcast(EBuildAction::TargetChanged, INDEX_NONE);
}

bool FBuildWorkshop::SwitchTargetKind(EBuildTargetKind Kind, FString& OutError)
{
    const TArray<FString> Names = ListTargets(Kind);
    FString& Stored = NameForKind(Kind);
    if (!Names.Contains(Stored))
    {
        Stored = Names.Num() > 0 ? Names[0] : MakeDefaultName(Kind);
    }
    return SwitchTarget(Kind, Stored, OutError);
}

bool FBuildWorkshop::NewTarget(EBuildTargetKind Kind, const FString& Name, FString& OutError)
{
    if (Target.Kind == Kind && Target.Name.Equals(Name, ESearchCase::CaseSensitive))
    {
        OutError = BTB_LABEL("BuildWorkshop.ThatDesignIsAlreadyOpenRenameOr");
        return false;
    }
    if (!Library.Create(Kind, Name, false, OutError))
    {
        return false;
    }
    return SwitchTarget(Kind, Name, OutError);
}

bool FBuildWorkshop::ReloadTarget(FString& OutError)
{
    const FBuildTargetContext Saved = Target;
    if (!Saved.IsValid())
    {
        OutError = BTB_LABEL("BuildWorkshop.NoDesignIsOpen");
        return false;
    }
    Target = FBuildTargetContext();
    if (!SwitchTarget(Saved.Kind, Saved.Name, OutError))
    {
        Target = Saved;
        return false;
    }
    return true;
}

bool FBuildWorkshop::SaveInternal(FString& OutError, bool bGeometryEdited)
{
    if (!Target.IsValid() || !Session.IsValid())
    {
        OutError = BTB_LABEL("BuildWorkshop.NoDesignIsOpen");
        return false;
    }
    Design::FDesignDocument Document = Session->ExportDesign(Target.Name);
    if (Target.IsStructure() &&
        (bGeometryEdited || (Target.Kind == EBuildTargetKind::BaseDesign &&
            !Document.Foundation.IsSet() && !Document.Parts.IsEmpty())))
    {
        // Resize the footprint metadata only. Parts and authored garrison poses keep their local coordinates.
        FBox Bounds(ForceInit);
        for (const FPlacedBlock& Block : Session->GetBlocks())
        {
            Bounds += Session->GetGeometry().GetBounds(Block.CenterCm, Block.Rotation, Block.Dimensions);
        }
        if (Bounds.IsValid)
        {
            Document.Foundation = Design::FDesignFoundation::FromModuleBounds(Bounds);
        }
        else
        {
            Document.Foundation.Reset();
        }
    }
    if (!Library.Save(Target.Kind, Target.Name, Catalog, Document, OutError))
    {
        return false;
    }
    Session->SetFoundation(Document.Foundation);
    return true;
}

void FBuildWorkshop::Autosave()
{
    FString Error;
    if (!SaveInternal(Error, true))
    {
        LastError = Error;
        Status = FString::Format(BTB_LABEL("BuildWorkshop.AutosaveFailed"), {FString::Printf(TEXT("%s"), *Error)});
        return;
    }
    LastError.Reset();
}

bool FBuildWorkshop::SaveOutpost(Design::FOutpostDefinition Definition, bool bEnabled, FString& OutError)
{
    if (Target.Kind != EBuildTargetKind::BuildingDesign || Session->GetBlockCount() == 0)
    {
        OutError = BTB_LABEL("BuildWorkshop.PlaceAtLeastOneModuleInA");
        return false;
    }
    Design::FDesignDocument Document = Session->ExportDesign(Target.Name);
    Document.Outpost = Definition;
    Document.bOutpost = bEnabled;
    // Do not change the live garrison until the complete building passes validation and is published.
    if (!Library.Save(Target.Kind, Target.Name, Catalog, Document, OutError))
    {
        return false;
    }
    Session->SetOutpost(MoveTemp(Definition), bEnabled);
    Status = bEnabled ? BTB_LABEL("BuildWorkshop.OutpostGarrisonSaved") : BTB_LABEL("BuildWorkshop.BuildingSavedWithOutpostDisabled");
    LastError.Reset();
    Broadcast(EBuildAction::Saved, INDEX_NONE);
    return true;
}

bool FBuildWorkshop::SaveOutpostDefender(int32 Index, const FString& EnemyName, const FVector& DeploymentCm,
    double YawDegrees, double ActivationDistanceCm, FString& OutError)
{
    Design::FOutpostDefinition Definition = Session->GetOutpost().Get(Design::FOutpostDefinition());
    Design::FOutpostDefender* Defender = nullptr;
    if (!EnemyName.IsEmpty())
    {
        if (Definition.Defenders.Num() >= 8)
        {
            OutError = BTB_LABEL("BuildWorkshop.AGarrisonHasRoomForUpTo");
            return false;
        }
        Design::FDesignDocument Enemy;
        if (!LoadOutpostEnemy(EnemyName, Enemy, OutError))
        {
            return false;
        }
        Defender = &Definition.Defenders.AddDefaulted_GetRef();
        Defender->Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
        Defender->Name = EnemyName;
        Defender->Parts = MoveTemp(Enemy.Parts);
    }
    else if (Definition.Defenders.IsValidIndex(Index))
    {
        Defender = &Definition.Defenders[Index];
    }
    else
    {
        OutError = BTB_LABEL("BuildWorkshop.SelectAGarrisonDefenderToEdit");
        return false;
    }
    Defender->DeploymentCm = DeploymentCm;
    Defender->YawDegrees = YawDegrees;
    Definition.ActivationDistanceCm = ActivationDistanceCm;
    return SaveOutpost(MoveTemp(Definition), !EnemyName.IsEmpty() || Session->IsOutpostEnabled(), OutError);
}

bool FBuildWorkshop::RemoveOutpostDefender(int32 Index, FString& OutError)
{
    Design::FOutpostDefinition Definition = Session->GetOutpost().Get(Design::FOutpostDefinition());
    if (!Definition.Defenders.IsValidIndex(Index))
    {
        OutError = BTB_LABEL("BuildWorkshop.SelectAGarrisonDefenderToRemove");
        return false;
    }
    Definition.Defenders.RemoveAt(Index);
    const bool bEnabled = Session->IsOutpostEnabled() && !Definition.Defenders.IsEmpty();
    return SaveOutpost(MoveTemp(Definition), bEnabled, OutError);
}

bool FBuildWorkshop::SetOutpostEnabled(bool bEnabled, FString& OutError)
{
    return SaveOutpost(Session->GetOutpost().Get(Design::FOutpostDefinition()), bEnabled, OutError);
}

bool FBuildWorkshop::SaveCurrent(FString& OutError)
{
    if (!SaveInternal(OutError))
    {
        LastError = OutError;
        Status = FString::Format(BTB_LABEL("BuildWorkshop.SaveFailed"), {FString::Printf(TEXT("%s"), *OutError)});
        return false;
    }
    LastError.Reset();
    Status = FString::Format(BTB_LABEL("BuildWorkshop.Saved"), {FString::Printf(TEXT("%s"), Target.GetDisplayName()),
            FString::Printf(TEXT("%s"), *Target.Name)});
    OnChanged.Broadcast();
    OnAction.Broadcast(EBuildAction::Saved, INDEX_NONE);
    return true;
}

bool FBuildWorkshop::RenameTarget(const FString& NewName, FString& OutError)
{
    if (!Target.IsValid())
    {
        OutError = BTB_LABEL("BuildWorkshop.NoDesignIsOpen");
        return false;
    }
    const FString Trimmed = NewName.TrimStartAndEnd();
    if (Target.Name.Equals(Trimmed, ESearchCase::CaseSensitive))
    {
        OutError.Reset();
        return true;
    }
    // A structure opened from an absent file has no on-disk name yet; creating the new name and saving
    // the current session is the rename in that case.
    if (!Library.Exists(Target.Kind, Target.Name))
    {
        if (!Library.Create(Target.Kind, Trimmed, false, OutError))
        {
            return false;
        }
        Target.Name = Trimmed;
        NameForKind(Target.Kind) = Trimmed;
        if (!SaveCurrent(OutError))
        {
            return false;
        }
        Status = FString::Format(BTB_LABEL("BuildWorkshop.RenamedDesignTo"), {FString::Printf(TEXT("%s"), *Target.Name)});
        Broadcast(EBuildAction::Saved, INDEX_NONE);
        return true;
    }
    if (!Library.Rename(Target.Kind, Target.Name, Trimmed, OutError))
    {
        return false;
    }
    Target.Name = Trimmed;
    NameForKind(Target.Kind) = Target.Name;
    Status = FString::Format(BTB_LABEL("BuildWorkshop.RenamedDesignTo"), {FString::Printf(TEXT("%s"), *Target.Name)});
    Broadcast(EBuildAction::Saved, INDEX_NONE);
    return true;
}

bool FBuildWorkshop::DuplicateTarget(FString& OutDuplicateName, FString& OutError)
{
    if (!Target.IsValid())
    {
        OutError = BTB_LABEL("BuildWorkshop.NoDesignIsOpen");
        return false;
    }
    // An empty structure may not have been written yet; persist it first so the copy has real content.
    if (!Library.Exists(Target.Kind, Target.Name) && !SaveCurrent(OutError))
    {
        return false;
    }
    FString Duplicate;
    if (!Library.Duplicate(Target.Kind, Target.Name, Duplicate, OutError))
    {
        return false;
    }
    const EBuildTargetKind Kind = Target.Kind;
    if (!SwitchTarget(Kind, Duplicate, OutError))
    {
        OutDuplicateName = Duplicate;
        return false;
    }
    OutDuplicateName = Duplicate;
    return true;
}

bool FBuildWorkshop::DeleteTarget(EBuildTargetKind Kind, const FString& Name, FString& OutError)
{
    if (!Library.Exists(Kind, Name))
    {
        if (Target.Kind == Kind && Target.Name.Equals(Name, ESearchCase::CaseSensitive))
        {
            // An unsaved empty structure can be discarded without a file operation.
            ResetEmptySession(FBuildTargetContext(Kind, MakeDefaultName(Kind)));
            Broadcast(EBuildAction::TargetChanged, INDEX_NONE);
            OutError.Reset();
            return true;
        }
        OutError = FString::Format(BTB_LABEL("BuildWorkshop.DesignNotFound"), {FString::Printf(TEXT("%s"), *Name)});
        return false;
    }
    if (!Library.Delete(Kind, Name, OutError))
    {
        return false;
    }
    if (Target.Kind == Kind && Target.Name.Equals(Name, ESearchCase::CaseSensitive))
    {
        const TArray<FString> Remaining = ListTargets(Kind);
        const FString Replacement = Remaining.Num() > 0 ? Remaining[0] : MakeDefaultName(Kind);
        if (Remaining.Num() > 0)
        {
            if (!SwitchTarget(Kind, Replacement, OutError))
            {
                return false;
            }
        }
        else
        {
            ResetEmptySession(FBuildTargetContext(Kind, Replacement));
            Broadcast(EBuildAction::TargetChanged, INDEX_NONE);
        }
    }
    else
    {
        OnChanged.Broadcast();
    }
    Status = FString::Format(BTB_LABEL("BuildWorkshop.Deleted"), {FString::Printf(TEXT("%s"), FBuildTargetContext(Kind, Name).GetDisplayName()),
            FString::Printf(TEXT("%s"), *Name)});
    return true;
}

void FBuildWorkshop::ResetEmptySession(const FBuildTargetContext& Context)
{
    bPortsDirty = true;
    Session = MakeUnique<FBuildSession>(Catalog, GridSizeCm);
    Target = Context;
    NameForKind(Context.Kind) = Context.Name;
    bAllSelected = false;
    SelectedBlockId = INDEX_NONE;
    UpdateStats();
    Status = FString::Format(BTB_LABEL("BuildWorkshop.EditingEmpty"), {FString::Printf(TEXT("%s"), Context.GetDisplayName()),
            FString::Printf(TEXT("%s"), *Context.Name)});
}

const FPlacedBlock* FBuildWorkshop::GetSelectedBlock() const
{
    if (bAllSelected)
    {
        return &GroupHandle;
    }
    return SelectedBlockId != INDEX_NONE ? Session->FindBlock(SelectedBlockId) : nullptr;
}

bool FBuildWorkshop::SelectAll()
{
    if (!Session || !Session->GetBlockCount())
    {
        return false;
    }
    UpdateGroupHandle();
    PendingPartId.Reset();
    if (Tool == EBuildTool::Build || Tool == EBuildTool::Select)
    {
        Tool = EBuildTool::Move;
    }
    Status = BTB_LABEL("BuildWorkshop.SelectAPartOrDragAnAxis");
    OnChanged.Broadcast();
    return true;
}

void FBuildWorkshop::UpdateGroupHandle()
{
    FBox Bounds(ForceInit);
    for (const auto& Block : Session->GetBlocks())
    {
        Bounds += Session->GetGeometry().GetBounds(Block.CenterCm, Block.Rotation, Block.Dimensions);
    }
    // A shared lattice vertex keeps mixed even/odd footprints aligned through quarter turns.
    GroupHandle.CenterCm = (Bounds.GetCenter() + FVector(0.001)).GridSnap(GridSizeCm);
    GroupHandle.Dimensions = FIntVector(Bounds.GetSize() / GridSizeCm + FVector(0.5));
    GroupHandle.Id = SelectedBlockId = Session->GetBlocks()[0].Id;
    bAllSelected = true;
}

bool FBuildWorkshop::SelectBlock(int32 BlockId)
{
    if (!Session->FindBlock(BlockId))
    {
        return false;
    }
    if (!bAllSelected && SelectedBlockId == BlockId)
    {
        return true;
    }
    bAllSelected = false;
    SelectedBlockId = BlockId;
    OnChanged.Broadcast();
    return true;
}

void FBuildWorkshop::ClearSelection()
{
    if (SelectedBlockId == INDEX_NONE)
    {
        return;
    }
    bAllSelected = false;
    SelectedBlockId = INDEX_NONE;
    OnChanged.Broadcast();
}

bool FBuildWorkshop::PickBlock(const FVector& RayOrigin, const FVector& RayDirection, float MaxDistanceCm,
    int32& OutBlockId, FVector& OutPointCm, FVector& OutNormal) const
{
    OutBlockId = INDEX_NONE;
    const FVector Direction = RayDirection.GetSafeNormal();
    if (!Session.IsValid() || Direction.IsNearlyZero())
    {
        return false;
    }

    double BestDistance = MaxDistanceCm > 0.0f ? MaxDistanceCm : TNumericLimits<double>::Max();
    FBox BestBounds(ForceInit);
    for (const FPlacedBlock& Block : Session->GetBlocks())
    {
        const FBox Bounds = Session->GetGeometry().GetBounds(Block.CenterCm, Block.Rotation, Block.Dimensions);
        double Distance = 0.0;
        if (RayBoxDistance(Bounds, RayOrigin, Direction, Distance) && Distance >= 0.0 && Distance < BestDistance)
        {
            BestDistance = Distance;
            OutBlockId = Block.Id;
            BestBounds = Bounds;
        }
    }
    if (OutBlockId == INDEX_NONE)
    {
        return false;
    }

    OutPointCm = RayOrigin + Direction * BestDistance;
    // Face normal from the nearest face of the exact grid box. Distance to the center is ambiguous at a
    // face center (two axes can tie at zero), so compare face distances instead.
    const FVector Center = (BestBounds.Min + BestBounds.Max) * 0.5;
    int32 Axis = 0;
    double BestDistanceToFace = TNumericLimits<double>::Max();
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const double Low = FMath::Abs(OutPointCm[Index] - BestBounds.Min[Index]);
        const double High = FMath::Abs(OutPointCm[Index] - BestBounds.Max[Index]);
        const double FaceDistance = FMath::Min(Low, High);
        if (FaceDistance < BestDistanceToFace)
        {
            BestDistanceToFace = FaceDistance;
            Axis = Index;
        }
    }
    OutNormal = FVector::ZeroVector;
    OutNormal[Axis] = OutPointCm[Axis] >= Center[Axis] ? 1.0 : -1.0;
    return true;
}

const TArray<FBuildWorkshop::FPort>& FBuildWorkshop::ExposedPorts() const
{
    if (!bPortsDirty || !Session)
    {
        return Ports;
    }
    Ports.Reset();
    // Index bounds by coarse spatial buckets, including legacy constructs with off-grid centers.
    TMultiMap<FIntVector, int32> Buckets;
    TArray<FBox> Bounds;
    auto Bucket = [this](FVector P)
    {
        P /= GridSizeCm * 2;
        return FIntVector(FMath::FloorToInt(P.X), FMath::FloorToInt(P.Y), FMath::FloorToInt(P.Z));
    };
    for (const auto& Block : Session->GetBlocks())
    {
        const FBox Box = Session->GetGeometry().GetBounds(Block.CenterCm, Block.Rotation, Block.Dimensions);
        const int32 Index = Bounds.Add(Box);
        const auto Min = Bucket(Box.Min);
        const auto Max = Bucket(Box.Max);
        for (int32 X = Min.X; X <= Max.X; ++X)
        {
            for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
            {
                for (int32 Z = Min.Z; Z <= Max.Z; ++Z)
                {
                    Buckets.Add(FIntVector(X, Y, Z), Index);
                }
            }
        }
    }
    for (const auto& Block : Session->GetBlocks())
    {
        const auto* Def = FindPart(Block.PartTypeId);
        if (!Def || !Def->Connection.IsSet())
        {
            continue;
        }
        for (const auto& Connector : Def->Connection->Connectors)
        {
            const FVector Position = Block.CenterCm + Block.Rotation.RotateVector(Connector.PositionCm);
            const FVector Normal = Block.Rotation.RotateVector(Connector.Normal);
            const FVector Outside = Position + Normal;
            bool bOccupied = false;
            const FIntVector Key = Bucket(Outside);
            for (auto It = Buckets.CreateConstKeyIterator(Key); It; ++It)
            {
                if (Session->GetBlocks()[It.Value()].Id != Block.Id && Bounds[It.Value()].IsInside(Outside))
                {
                    bOccupied = true;
                    break;
                }
            }
            if (!bOccupied)
            {
                Ports.Add({Block.Id, Position, Normal});
            }
        }
    }
    bPortsDirty = false;
    return Ports;
}

bool FBuildWorkshop::PreviewAt(const FVector& RayOrigin, const FVector& RayDirection,
    FBuildPreviewResult& OutPreview) const
{
    OutPreview = FBuildPreviewResult();
    OutPreview.PartTypeId = PendingPartId;
    if (Tool != EBuildTool::Build || PendingPartId.IsEmpty())
    {
        OutPreview.Reason = TEXT("Choose a part, then aim at the grid.");
        return false;
    }
    const Design::FDesignPartDefinition* Definition = FindPart(PendingPartId);
    if (!Definition)
    {
        OutPreview.Reason = TEXT("The selected part is no longer in the catalog.");
        return false;
    }
    if ((Definition->bHangar || Definition->bBaseCore) && Target.Kind != EBuildTargetKind::BaseDesign)
    {
        OutPreview.Reason = TEXT("This part is only available in Base designs.");
        return false;
    }
    if (!Session.IsValid())
    {
        OutPreview.Reason = BTB_LABEL("BuildWorkshop.NoDesignIsOpen");
        return false;
    }
    // Unity CanCreateBlock: buildings use ground support and cannot contain a Cockpit.
    if (Target.IsStructure() && Definition->bCockpit)
    {
        OutPreview.Reason = TEXT("Buildings use ground support and cannot contain a Cockpit.");
        return false;
    }

    const FVector Direction = RayDirection.GetSafeNormal();
    OutPreview.Dimensions = Definition->GridSizeCells;
    OutPreview.Rotation = FBuildGeometry::SnapRotationToGrid(PendingRotation);

    int32 HitBlockId = INDEX_NONE;
    FVector HitPoint = FVector::ZeroVector;
    FVector HitNormal = FVector::ZeroVector;
    const float Range = GetBuildRangeCm();
    if (PickBlock(RayOrigin, Direction, Range, HitBlockId, HitPoint, HitNormal))
    {
        const FPlacedBlock* HitBlock = Session->FindBlock(HitBlockId);
        const auto* HitDefinition = HitBlock ? FindPart(HitBlock->PartTypeId) : nullptr;
        const bool bAuthored = HitDefinition && HitDefinition->Connection.IsSet();
        if (bAuthored)
        {
            double Nearest = TNumericLimits<double>::Max();
            FVector Anchor = HitPoint;
            for (const auto& Port : ExposedPorts())
            {
                if (Port.Owner != HitBlockId || !IsWithinRangeOf(Port.Position, CameraLocationCm, Range))
                {
                    continue;
                }
                const FVector Position = Port.Position;
                const FVector Normal = Port.Normal;
                const double DistanceSquared = FVector::DistSquared(Position, HitPoint);
                if (DistanceSquared < Nearest)
                {
                    Nearest = DistanceSquared;
                    Anchor = Position;
                    HitNormal = Normal;
                }
            }
            if (Nearest == TNumericLimits<double>::Max())
            {
                OutPreview.Reason = TEXT("No exposed connector within range.");
                return false;
            }
            HitPoint = Anchor;
            OutPreview.Anchor = Anchor;
        }
        if (bAutoOrient)
        {
            OutPreview.Rotation = OrientTowardSurface(*Definition, OutPreview.Rotation, HitNormal);
        }
        // Fall back to the part extent if it has no opposing connector in this orientation.
        const FBox LocalBounds = Session->GetGeometry().GetBounds(FVector::ZeroVector, OutPreview.Rotation,
            OutPreview.Dimensions);
        const FVector Half = LocalBounds.GetExtent();
        const double HalfAlongNormal = FMath::Abs(HitNormal.X) * Half.X + FMath::Abs(HitNormal.Y) * Half.Y +
            FMath::Abs(HitNormal.Z) * Half.Z;
        FVector RawCenter = HitPoint + HitNormal * (HalfAlongNormal + 0.1);
        if (bAuthored && Definition->Connection.IsSet())
        {
            double BestMatch = 0.95;
            for (const auto& Connector : Definition->Connection->Connectors)
            {
                const double Match = OutPreview.Rotation.RotateVector(Connector.Normal) | -HitNormal;
                if (Match > BestMatch)
                {
                    BestMatch = Match;
                    RawCenter = HitPoint - OutPreview.Rotation.RotateVector(Connector.PositionCm);
                }
            }
        }
        OutPreview.CenterCm = Session->GetGeometry().SnapCenterByMinCorner(RawCenter, OutPreview.Rotation,
            OutPreview.Dimensions);
        OutPreview.HitBlockId = HitBlockId;
        OutPreview.HitNormal = HitNormal;
        OutPreview.bHit = true;
    }
    else
    {
        // Ground placement: aim at the build floor plane. The center sits half a footprint above the floor
        // so even-sized hulls stay on top of it, matching Unity's ground branch.
        const double Denom = Direction.Z;
        if (FMath::Abs(Denom) < 1.0e-6)
        {
            OutPreview.Reason = TEXT("Aim at a block or the floor.");
            return false;
        }
        const double Distance = -RayOrigin.Z / Denom;
        if (Distance <= 0.0 || Distance > Range)
        {
            OutPreview.Reason = TEXT("Aim within the build range.");
            return false;
        }
        const FVector Point = RayOrigin + Direction * Distance;
        if (bAutoOrient)
        {
            OutPreview.Rotation = OrientTowardSurface(*Definition, OutPreview.Rotation, FVector::UpVector);
        }
        const FBox LocalBounds = Session->GetGeometry().GetBounds(FVector::ZeroVector, OutPreview.Rotation,
            OutPreview.Dimensions);
        const FVector Half = LocalBounds.GetExtent();
        const FVector RawCenter(Point.X, Point.Y, Half.Z);
        OutPreview.CenterCm = Session->GetGeometry().SnapCenterByMinCorner(RawCenter, OutPreview.Rotation,
            OutPreview.Dimensions);
        OutPreview.HitNormal = FVector::UpVector;
        OutPreview.bHit = true;
    }

    if (!IsWithinRangeOf(OutPreview.CenterCm, CameraLocationCm, Range))
    {
        OutPreview.Reason = TEXT("Outside the build range.");
        return false;
    }

    FString Reason;
    if (!Session->ValidatePlacement(PendingPartId, OutPreview.CenterCm, OutPreview.Rotation, Reason))
    {
        OutPreview.Reason = Reason;
        return false;
    }
    OutPreview.bValid = true;
    OutPreview.Reason.Reset();
    return true;
}

bool FBuildWorkshop::PlacePreview(const FVector& RayOrigin, const FVector& RayDirection, FString& OutError)
{
    OutError.Reset();
    FBuildPreviewResult Preview;
    if (!PreviewAt(RayOrigin, RayDirection, Preview))
    {
        OutError = Preview.Reason.IsEmpty() ? BTB_LABEL("BuildWorkshop.ThePreviewCannotBePlaced") : Preview.Reason;
        return false;
    }
    const auto* Selected = FindPart(Preview.PartTypeId);
    const FString MaterialId = Selected && Design::SupportsStructuralMaterial(*Selected) ? PendingMaterialId : FString();
    if (!Session->Place(Preview.PartTypeId, Preview.CenterCm, Preview.Rotation, OutError, MaterialId))
    {
        return false;
    }
    CountAction(EBuildAction::Placed);
    UpdateStats();
    Autosave();
    const Design::FDesignPartDefinition* Placed = FindPart(Preview.PartTypeId);
    Status = FString::Format(BTB_LABEL("BuildWorkshop.PlacedBlocks"), {FString::Printf(TEXT("%s"), Placed ? *PartDisplayName(*Placed) : *Preview.PartTypeId),
            FString::Printf(TEXT("%d"), Session->GetBlockCount())});
    Broadcast(EBuildAction::Placed, INDEX_NONE);
    return true;
}

bool FBuildWorkshop::DeleteSelected(FString& OutError)
{
    const FPlacedBlock* Block = GetSelectedBlock();
    if (!Block)
    {
        OutError = BTB_LABEL("BuildWorkshop.SelectABlockFirst");
        return false;
    }
    const int32 BlockId = Block->Id;
    if (bAllSelected)
    {
        auto Kept = Session->GetBlocks().FilterByPredicate([this](const FPlacedBlock& Part)
        {
            const auto* Def = FindPart(Part.PartTypeId);
            return (Def && (Def->bCockpit || Def->bBaseCore)) ||
                (!Session->CorePartId.IsEmpty() && Part.DesignPartId == Session->CorePartId);
        });
        if (Kept.Num() == Session->GetBlockCount())
        {
            OutError = BTB_LABEL("BuildWorkshop.OnlyProtectedPartsRemain");
            return false;
        }
        return CommitGroup(MoveTemp(Kept), EBuildAction::Deleted, OutError);
    }
    if (!Session->Delete(BlockId, OutError))
    {
        return false;
    }
    bAllSelected = false;
    SelectedBlockId = INDEX_NONE;
    CountAction(EBuildAction::Deleted);
    UpdateStats();
    Autosave();
    Status = FString::Format(BTB_LABEL("BuildWorkshop.DeletedBlockLeft"), {FString::Printf(TEXT("%d"), BlockId),
            FString::Printf(TEXT("%d"), Session->GetBlockCount())});
    Broadcast(EBuildAction::Deleted, BlockId);
    return true;
}

bool FBuildWorkshop::CommitGroup(TArray<FPlacedBlock>&& Blocks, EBuildAction Action, FString& Error)
{
    Error.Reset();
    const int32 Previous = SelectedBlockId;
    Session->CommitGroup(MoveTemp(Blocks));
    CountAction(Action);
    UpdateStats();
    Autosave();
    if (Action == EBuildAction::Deleted)
    {
        bAllSelected = false;
        SelectedBlockId = INDEX_NONE;
        Status = FString::Format(BTB_LABEL("BuildWorkshop.DeletedSelectionProtected"), {FString::Printf(TEXT("%d"), Session->GetBlockCount())});
    }
    else
    {
        // Do not snap the center again after a turn: odd extents would walk by one cell.
        const FVector Pivot = GroupHandle.CenterCm;
        UpdateGroupHandle();
        GroupHandle.CenterCm = Pivot;
    }
    Broadcast(Action, Previous);
    return true;
}

bool FBuildWorkshop::PreviewAxisEdit(const FVector& Axis, int32 Steps, bool bRotate, bool bDuplicate,
    FBuildPreviewResult& Out) const
{
    Out = FBuildPreviewResult();
    const auto* Block = GetSelectedBlock();
    if (!Block)
    {
        return false;
    }
    const auto& Geometry = Session->GetGeometry();
    if (bAllSelected)
    {
        if (bDuplicate || !Axis.IsNormalized() || Axis.GetAbsMax() < 0.999999)
        {
            Out.Reason = TEXT("Use a grid axis. Copy requires a single part.");
            return false;
        }
        Out.bHit = Steps != 0;
        if (!Out.bHit)
        {
            return true;
        }
        const FVector Pivot = GroupHandle.CenterCm;
        const FVector Offset = bRotate ? FVector::ZeroVector : Axis * (Steps * double(GridSizeCm));
        const FQuat Turn = bRotate ? FQuat(Axis, (Steps % 4) * UE_DOUBLE_HALF_PI) : FQuat::Identity;
        Out.CenterCm = Pivot + Offset;
        Out.Group = Session->GetBlocks();
        // A rigid transform of the complete set preserves all internal contacts.
        for (auto& Part : Out.Group)
        {
            Part.CenterCm = Out.CenterCm + Turn.RotateVector(Part.CenterCm - Pivot);
            Part.Rotation = (Turn * Part.Rotation).GetNormalized();
            if (!IsWithinRangeOf(Part.CenterCm, CameraLocationCm, GetBuildRangeCm()))
            {
                Out.Reason = TEXT("Part of the selection would leave build range.");
            }
        }
        Out.bValid = Out.Reason.IsEmpty();
        return Out.bValid;
    }
    FPlacedBlock Candidate = *Block;
    if (bRotate)
    {
        Candidate.Rotation = FBuildGeometry::SnapRotationToGrid(FQuat(Axis, Steps * HALF_PI) * Block->Rotation);
        Candidate.CenterCm = Geometry.CalculateRotationPosition(Block->CenterCm, Block->Rotation,
            Candidate.Rotation, Block->Dimensions);
    }
    else
    {
        const double Stride = AxisEditStrideCm(Geometry, *Block, Axis, GridSizeCm, bDuplicate);
        Candidate.CenterCm = Geometry.SnapCenterByMinCorner(Block->CenterCm + Axis * Steps * Stride,
            Block->Rotation, Block->Dimensions);
    }
    Out.bHit = Steps != 0;
    Out.CenterCm = Candidate.CenterCm;
    Out.Rotation = Candidate.Rotation;
    Out.Dimensions = Candidate.Dimensions;
    Out.PartTypeId = Candidate.PartTypeId;
    Out.HangarEntrance = Candidate.HangarEntrance;
    if (!Out.bHit)
    {
        return true;
    }
    if (!IsWithinRangeOf(Out.CenterCm, CameraLocationCm, GetBuildRangeCm()))
    {
        Out.Reason = TEXT("That edit leaves the build range.");
        return false;
    }
    Out.bValid = bDuplicate ? Session->ValidateDuplicate(Candidate, Out.Reason)
        : Session->ValidatePose(Candidate, Block->Id, Out.Reason);
    return Out.bValid;
}

bool FBuildWorkshop::DuplicateTowardAxisTarget(const FVector& WorldAxis, const FVector& TargetCenterCm)
{
    const FPlacedBlock* Block = GetSelectedBlock();
    if (!Block)
    {
        return false;
    }

    const double Distance = (TargetCenterCm - Block->CenterCm) | WorldAxis;
    // Advance by the selected part's rotated footprint so a drag cannot skip a blocked cell.
    const double Stride = AxisEditStrideCm(Session->GetGeometry(), *Block, WorldAxis, GridSizeCm, true);
    if (FMath::Abs(Distance) + UE_KINDA_SMALL_NUMBER < Stride)
    {
        return false;
    }

    FString Error;
    return MoveSelected(WorldAxis, Distance > 0.0 ? 1 : -1, true, Error);
}

bool FBuildWorkshop::MoveSelected(const FVector& WorldAxis, int32 Steps, bool bDuplicate, FString& OutError)
{
    const FPlacedBlock* Block = GetSelectedBlock();
    if (!Block)
    {
        OutError = BTB_LABEL("BuildWorkshop.SelectABlockFirst");
        return false;
    }
    if (Steps == 0 || WorldAxis.IsNearlyZero())
    {
        OutError = BTB_LABEL("BuildWorkshop.ChooseAMoveDirection");
        return false;
    }
    const FVector Axis = WorldAxis.GetSafeNormal();
    if (bAllSelected)
    {
        FBuildPreviewResult Preview;
        if (!PreviewAxisEdit(Axis, Steps, false, bDuplicate, Preview))
        {
            OutError = Preview.Reason;
            return false;
        }
        GroupHandle.CenterCm = Preview.CenterCm;
        return CommitGroup(MoveTemp(Preview.Group), EBuildAction::Moved, OutError);
    }
    const double Stride = AxisEditStrideCm(Session->GetGeometry(), *Block, Axis, GridSizeCm, bDuplicate);
    const FVector Delta = Axis * Steps * Stride;
    const FVector Candidate = Session->GetGeometry().SnapCenterByMinCorner(Block->CenterCm + Delta,
        Block->Rotation, Block->Dimensions);
    if (!IsWithinRangeOf(Candidate, CameraLocationCm, GetBuildRangeCm()))
    {
        OutError = BTB_LABEL("BuildWorkshop.ThatMoveLeavesTheBuildRange");
        return false;
    }

    if (bDuplicate)
    {
        const FString PartTypeId = Block->PartTypeId;
        FPlacedBlock Copy = *Block;
        Copy.CenterCm = Candidate;
        if (!Session->Duplicate(Copy, OutError))
        {
            return false;
        }
        SelectedBlockId = Session->GetBlocks().Last().Id;
        CountAction(EBuildAction::Placed);
        Status = FString::Format(BTB_LABEL("BuildWorkshop.DuplicatedBlocks"), {FString::Printf(TEXT("%s"), *PartTypeId),
            FString::Printf(TEXT("%d"), Session->GetBlockCount())});
        UpdateStats();
        FString SaveError;
        if (!SaveInternal(SaveError, true))
        {
            LastError = SaveError;
        }
        Broadcast(EBuildAction::Placed, SelectedBlockId);
        return true;
    }

    const int32 BlockId = Block->Id;
    if (!Session->Move(BlockId, Delta, OutError))
    {
        return false;
    }
    CountAction(EBuildAction::Moved);
    UpdateStats();
    Autosave();
    Status = FString::Format(BTB_LABEL("BuildWorkshop.MovedBlock"), {FString::Printf(TEXT("%d"), BlockId)});
    Broadcast(EBuildAction::Moved, BlockId);
    return true;
}

bool FBuildWorkshop::ResizeSelectedHangar(int32 LocalAxis, int32 DeltaMeters, FString& OutError)
{
    if (!Session || Target.Kind != EBuildTargetKind::BaseDesign)
    {
        OutError = BTB_LABEL("BuildWorkshop.ResizeHangarsInTheBaseWorkshop");
        return false;
    }
    if (bAllSelected)
    {
        OutError = BTB_LABEL("BuildWorkshop.SelectOneHangarFirst");
        return false;
    }
    if (!Session->ResizeHangar(SelectedBlockId, LocalAxis, DeltaMeters, OutError))
    {
        return false;
    }
    UpdateStats();
    Autosave();
    Status = BTB_LABEL("BuildWorkshop.HangarResized");
    Broadcast(EBuildAction::Resized, SelectedBlockId);
    return true;
}

bool FBuildWorkshop::ToggleSelectedHangarEntrance(FString& OutError)
{
    if (!Session || bAllSelected || Target.Kind != EBuildTargetKind::BaseDesign)
    {
        OutError = BTB_LABEL("BuildWorkshop.ChangeHangarEntrancesInTheBaseWorkshop");
        return false;
    }
    const FPlacedBlock* Block = GetSelectedBlock();
    if (!Block)
    {
        OutError = BTB_LABEL("BuildWorkshop.SelectAHangarFirst");
        return false;
    }
    const auto Current = Block->HangarEntrance.Get(Siege::EHangarEntrance::Front);
    const auto Next = Current == Siege::EHangarEntrance::Roof
        ? Siege::EHangarEntrance::Front : Siege::EHangarEntrance::Roof;
    if (!Session->SetHangarEntrance(SelectedBlockId, Next, OutError))
    {
        return false;
    }
    UpdateStats();
    Autosave();
    Status = FString::Format(BTB_LABEL("BuildWorkshop.HangarEntrance"), {FString::Printf(TEXT("%s"), Next == Siege::EHangarEntrance::Roof ? TEXT("ROOF") : TEXT("FRONT"))});
    Broadcast(EBuildAction::Resized, SelectedBlockId);
    return true;
}

bool FBuildWorkshop::RotateSelected(const FVector& WorldAxis, float Degrees, FString& OutError)
{
    const FPlacedBlock* Block = GetSelectedBlock();
    if (!Block)
    {
        OutError = BTB_LABEL("BuildWorkshop.SelectABlockFirst");
        return false;
    }
    const int32 QuarterTurns = FMath::RoundToInt(Degrees / 90.0f);
    if (QuarterTurns == 0 || WorldAxis.IsNearlyZero())
    {
        OutError = BTB_LABEL("BuildWorkshop.RotationMustBeANonZeroQuarter");
        return false;
    }
    if (bAllSelected)
    {
        FBuildPreviewResult Preview;
        if (!PreviewAxisEdit(WorldAxis.GetSafeNormal(), QuarterTurns, true, false, Preview))
        {
            OutError = Preview.Reason;
            return false;
        }
        return CommitGroup(MoveTemp(Preview.Group), EBuildAction::Rotated, OutError);
    }
    const FQuat Delta(WorldAxis.GetSafeNormal(), FMath::DegreesToRadians(90.0f * QuarterTurns));
    const FQuat NewRotation = FBuildGeometry::SnapRotationToGrid(Delta * Block->Rotation);
    const FVector NewCenter = Session->GetGeometry().CalculateRotationPosition(Block->CenterCm, Block->Rotation,
        NewRotation, Block->Dimensions);
    if (!IsWithinRangeOf(NewCenter, CameraLocationCm, GetBuildRangeCm()))
    {
        OutError = BTB_LABEL("BuildWorkshop.ThatRotationLeavesTheBuildRange");
        return false;
    }

    const int32 BlockId = Block->Id;
    if (!Session->Rotate(BlockId, NewRotation, OutError))
    {
        return false;
    }
    CountAction(EBuildAction::Rotated);
    UpdateStats();
    Autosave();
    Status = FString::Format(BTB_LABEL("BuildWorkshop.RotatedBlock"), {FString::Printf(TEXT("%d"), BlockId)});
    Broadcast(EBuildAction::Rotated, BlockId);
    return true;
}

bool FBuildWorkshop::Undo(FString& OutError)
{
    if (!Session->Undo())
    {
        OutError = BTB_LABEL("BuildWorkshop.NothingToUndo");
        return false;
    }
    if (bAllSelected || (SelectedBlockId != INDEX_NONE && !Session->FindBlock(SelectedBlockId)))
    {
        bAllSelected = false;
        SelectedBlockId = INDEX_NONE;
    }
    ++Counts.Undone;
    UpdateStats();
    Autosave();
    Status = BTB_LABEL("BuildWorkshop.Undo");
    Broadcast(EBuildAction::Undone, SelectedBlockId);
    return true;
}

bool FBuildWorkshop::Redo(FString& OutError)
{
    if (!Session->Redo())
    {
        OutError = BTB_LABEL("BuildWorkshop.NothingToRedo");
        return false;
    }
    if (bAllSelected || (SelectedBlockId != INDEX_NONE && !Session->FindBlock(SelectedBlockId)))
    {
        bAllSelected = false;
        SelectedBlockId = INDEX_NONE;
    }
    ++Counts.Redone;
    UpdateStats();
    Autosave();
    Status = BTB_LABEL("BuildWorkshop.Redo");
    Broadcast(EBuildAction::Redone, SelectedBlockId);
    return true;
}

void FBuildWorkshop::CountAction(EBuildAction Action)
{
    ++Counts.Total;
    switch (Action)
    {
    case EBuildAction::Placed: ++Counts.Created; break;
    case EBuildAction::Deleted: ++Counts.Deleted; break;
    case EBuildAction::Moved: ++Counts.Moved; break;
    case EBuildAction::Rotated: ++Counts.Rotated; break;
    default: break;
    }
}

void FBuildWorkshop::UpdateStats()
{
    Stats = FBuildWorkshopStats();
    if (!Session.IsValid())
    {
        return;
    }
    TSet<FString> Types;
    for (const FPlacedBlock& Block : Session->GetBlocks())
    {
        ++Stats.BlockCount;
        Types.Add(Block.PartTypeId);
        const Design::FDesignPartDefinition* Definition = FindPart(Block.PartTypeId);
        if (!Definition)
        {
            continue;
        }
        const auto Properties = Design::ResolveStructuralProperties(*Definition, Block.MaterialId, FVector(Block.Dimensions));
        Stats.MassKg += Properties.MassKg;
        Stats.MaxDurability += Properties.Durability;
        Stats.CockpitCount += Definition->bCockpit ? 1 : 0;
        if (Definition->Power.IsSet())
        {
            const Power::FPowerPartDefinition& Power = Definition->Power.GetValue();
            if (Power.Role == Power::EPowerRole::Load)
            {
                Stats.RequiredPower += FMath::Max(0.0f, Power.StandardWorkingPower);
            }
            else if (Power.Role == Power::EPowerRole::Generator)
            {
                Stats.GeneratorOutput += FMath::Max(0.0f, Power.OutputPower);
            }
        }
    }
    Stats.UniquePartTypes = Types.Num();
}

void FBuildWorkshop::Broadcast(EBuildAction Action, int32 BlockId)
{
    bPortsDirty = true;
    OnChanged.Broadcast();
    OnAction.Broadcast(Action, BlockId);
}
}
