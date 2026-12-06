// Implements the workshop coordinator. Every public edit validates first, commits to the session, then
// autosaves so the source's "save on every edit" behaviour survives a crash between actions.
#include "Build/BuildWorkshop.h"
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
    if (!Part.Connection.IsSet() || !Part.Connection->bAutoOrient)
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

bool FBuildWorkshop::Initialize(const FString& InCatalogPath, const FString& InRootDirectory, FString& OutError)
{
    CatalogPath = InCatalogPath;
    if (!Design::FDesignStore::LoadCatalog(CatalogPath, Catalog, OutError))
    {
        return false;
    }
    Library.SetRootDirectory(InRootDirectory);
    Session = MakeUnique<FBuildSession>(Catalog, GridSizeCm);
    Stats = FBuildWorkshopStats();
    Counts = FBuildActionCounts();
    Target = FBuildTargetContext();
    SelectedBlockId = INDEX_NONE;
    bInitialized = true;
    Status = FString::Printf(TEXT("Part catalog loaded: %d types"), Catalog.Num());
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
    Status = FString::Printf(TEXT("Tool: %s"), BuildToolName(Tool));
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
        if (Definition.bHangar && Target.Kind != EBuildTargetKind::BaseDesign)
        {
            continue;
        }
        Ids.Add(Definition.Id);
    }
    return Ids;
}

FString FBuildWorkshop::PartDisplayName(const Design::FDesignPartDefinition& Definition)
{
    FString Name = FPaths::GetBaseFilename(Definition.UnityPath);
    return Name.IsEmpty() ? Definition.Id : Name;
}

bool FBuildWorkshop::SetPendingMaterial(const FString& Id)
{
    if (!Design::FindStructuralMaterial(Id))
    {
        return false;
    }
    PendingMaterialId = Id;
    return true;
}

bool FBuildWorkshop::SetPendingPart(const FString& PartTypeId, FString& OutError)
{
    const Design::FDesignPartDefinition* Definition = FindPart(PartTypeId);
    if (!Definition || (Definition->bHangar && Target.Kind != EBuildTargetKind::BaseDesign))
    {
        OutError = FString::Printf(TEXT("Unknown part type: %s"), *PartTypeId);
        return false;
    }
    PendingPartId = PartTypeId;
    PendingRotation = FQuat::Identity;
    Tool = EBuildTool::Build;
    Status = FString::Printf(TEXT("Placing %s"), *PartDisplayName(*Definition));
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

bool FBuildWorkshop::ImportUnityDesigns(const FString& UnityDataRoot, FString& OutSummary)
{
    const TCHAR* Folders[] = { TEXT("Saves"), TEXT("EnemyBlueprints"), TEXT("BuildingBlueprints"), TEXT("BaseBlueprints") };
    IFileManager& Files = IFileManager::Get();
    if (!Files.DirectoryExists(*UnityDataRoot))
    {
        OutSummary = TEXT("Unity's save directory was not found.");
        return false;
    }
    int32 Imported = 0;
    int32 Existing = 0;
    TArray<FString> Rejected;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Folders); ++Index)
    {
        const EBuildTargetKind Kind = static_cast<EBuildTargetKind>(Index);
        const FString Directory = UnityDataRoot / Folders[Index];
        TArray<FString> Names;
        Files.FindFiles(Names, *(Directory / TEXT("*.json")), true, false);
        for (const FString& FileName : Names)
        {
            const FString Name = FPaths::GetBaseFilename(FileName);
            if (Library.Exists(Kind, Name) || (Kind == Target.Kind && Name.Equals(Target.Name, ESearchCase::IgnoreCase)))
            {
                ++Existing;
                continue;
            }
            FString Error;
            if (Library.ImportUnityDesign(Kind, Directory / FileName, Catalog, Error))
            {
                ++Imported;
            }
            else
            {
                Rejected.Add(FileName + TEXT(": ") + Error);
                UE_LOG(LogTemp, Warning, TEXT("Workshop import %s/%s: %s"), Folders[Index], *FileName, *Error);
            }
        }
    }
    OutSummary = FString::Printf(TEXT("Unity designs: %d imported, %d already present, %d rejected."),
        Imported, Existing, Rejected.Num());
    if (!Rejected.IsEmpty())
    {
        OutSummary += TEXT(" ") + Rejected[0];
    }
    OnChanged.Broadcast();
    return Rejected.IsEmpty() || Imported > 0;
}

bool FBuildWorkshop::SwitchTarget(EBuildTargetKind Kind, const FString& Name, FString& OutError)
{
    if (!bInitialized)
    {
        OutError = TEXT("The workshop has not loaded its part catalog.");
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
        OutError = TEXT("Unknown build target kind.");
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

    Session = MoveTemp(Candidate);
    Target = Context;
    NameForKind(Kind) = Context.Name;
    SelectedBlockId = INDEX_NONE;
    LastError.Reset();
    UpdateStats();
    Status = FString::Printf(TEXT("Editing %s '%s' (%d blocks)"), Context.GetDisplayName(), *Context.Name,
        Session->GetBlockCount());
    OutError.Reset();
    Broadcast(EBuildAction::TargetChanged, INDEX_NONE);
    return true;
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
        OutError = TEXT("That design is already open. Rename or duplicate it instead.");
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
        OutError = TEXT("No design is open.");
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
        OutError = TEXT("No design is open.");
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
        Status = FString::Printf(TEXT("Autosave failed: %s"), *Error);
        return;
    }
    LastError.Reset();
}

bool FBuildWorkshop::SaveOutpost(Design::FOutpostDefinition Definition, bool bEnabled, FString& OutError)
{
    if (Target.Kind != EBuildTargetKind::BuildingDesign || Session->GetBlockCount() == 0)
    {
        OutError = TEXT("Place at least one module in a building design before editing its garrison.");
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
    Status = bEnabled ? TEXT("Outpost garrison saved.") : TEXT("Building saved with outpost disabled.");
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
            OutError = TEXT("A garrison has room for up to eight defenders.");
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
        OutError = TEXT("Select a garrison defender to edit.");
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
        OutError = TEXT("Select a garrison defender to remove.");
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
        Status = FString::Printf(TEXT("Save failed: %s"), *OutError);
        return false;
    }
    LastError.Reset();
    Status = FString::Printf(TEXT("Saved %s '%s'"), Target.GetDisplayName(), *Target.Name);
    OnChanged.Broadcast();
    OnAction.Broadcast(EBuildAction::Saved, INDEX_NONE);
    return true;
}

bool FBuildWorkshop::RenameTarget(const FString& NewName, FString& OutError)
{
    if (!Target.IsValid())
    {
        OutError = TEXT("No design is open.");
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
        Status = FString::Printf(TEXT("Renamed design to '%s'"), *Target.Name);
        Broadcast(EBuildAction::Saved, INDEX_NONE);
        return true;
    }
    if (!Library.Rename(Target.Kind, Target.Name, Trimmed, OutError))
    {
        return false;
    }
    Target.Name = Trimmed;
    NameForKind(Target.Kind) = Target.Name;
    Status = FString::Printf(TEXT("Renamed design to '%s'"), *Target.Name);
    Broadcast(EBuildAction::Saved, INDEX_NONE);
    return true;
}

bool FBuildWorkshop::DuplicateTarget(FString& OutDuplicateName, FString& OutError)
{
    if (!Target.IsValid())
    {
        OutError = TEXT("No design is open.");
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
        OutError = FString::Printf(TEXT("Design not found: %s"), *Name);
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
    Status = FString::Printf(TEXT("Deleted %s '%s'"), FBuildTargetContext(Kind, Name).GetDisplayName(), *Name);
    return true;
}

void FBuildWorkshop::ResetEmptySession(const FBuildTargetContext& Context)
{
    Session = MakeUnique<FBuildSession>(Catalog, GridSizeCm);
    Target = Context;
    NameForKind(Context.Kind) = Context.Name;
    SelectedBlockId = INDEX_NONE;
    UpdateStats();
    Status = FString::Printf(TEXT("Editing %s '%s' (empty)"), Context.GetDisplayName(), *Context.Name);
}

const FPlacedBlock* FBuildWorkshop::GetSelectedBlock() const
{
    return SelectedBlockId != INDEX_NONE ? Session->FindBlock(SelectedBlockId) : nullptr;
}

bool FBuildWorkshop::SelectBlock(int32 BlockId)
{
    if (!Session->FindBlock(BlockId))
    {
        return false;
    }
    if (SelectedBlockId == BlockId)
    {
        return true;
    }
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
    if (!Session.IsValid())
    {
        OutPreview.Reason = TEXT("No design is open.");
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
            for (const auto& Connector : HitDefinition->Connection->Connectors)
            {
                const FVector Position = HitBlock->CenterCm + HitBlock->Rotation.RotateVector(Connector.PositionCm);
                const FVector Normal = HitBlock->Rotation.RotateVector(Connector.Normal);
                const double DistanceSquared = FVector::DistSquared(Position, HitPoint);
                if (!IsWithinRangeOf(Position, CameraLocationCm, Range))
                {
                    continue;
                }
                const FVector Outside = Position + Normal;
                if (Session->GetBlocks().ContainsByPredicate([&](const FPlacedBlock& Other)
                    {
                        return Other.Id != HitBlockId && Session->GetGeometry().GetBounds(
                            Other.CenterCm, Other.Rotation, Other.Dimensions).IsInside(Outside);
                    }))
                {
                    continue;
                }
                OutPreview.AvailableConnectors.Add({Position, Normal});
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
        OutError = Preview.Reason.IsEmpty() ? TEXT("The preview cannot be placed.") : Preview.Reason;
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
    Status = FString::Printf(TEXT("Placed %s (%d blocks)"),
        Placed ? *PartDisplayName(*Placed) : *Preview.PartTypeId, Session->GetBlockCount());
    Broadcast(EBuildAction::Placed, INDEX_NONE);
    return true;
}

bool FBuildWorkshop::DeleteSelected(FString& OutError)
{
    const FPlacedBlock* Block = GetSelectedBlock();
    if (!Block)
    {
        OutError = TEXT("Select a block first.");
        return false;
    }
    const int32 BlockId = Block->Id;
    if (!Session->Delete(BlockId, OutError))
    {
        return false;
    }
    SelectedBlockId = INDEX_NONE;
    CountAction(EBuildAction::Deleted);
    UpdateStats();
    Autosave();
    Status = FString::Printf(TEXT("Deleted block %d (%d left)"), BlockId, Session->GetBlockCount());
    Broadcast(EBuildAction::Deleted, BlockId);
    return true;
}

bool FBuildWorkshop::SetSelectedAsBaseCore(FString& OutError)
{
    const FPlacedBlock* Block = GetSelectedBlock();
    const auto* Definition = Block ? FindPart(Block->PartTypeId) : nullptr;
    if (Target.Kind != EBuildTargetKind::BaseDesign || !Definition || Definition->bHangar ||
        Definition->bCockpit || Definition->MaxDurability <= 0.0f)
    {
        OutError = TEXT("Select a destructible module in a base design.");
        return false;
    }
    const FString PreviousCore = Session->GetCorePartId();
    Session->SetCorePartId(Block->DesignPartId);
    if (!SaveInternal(OutError))
    {
        Session->SetCorePartId(PreviousCore);
        return false;
    }
    Status = FString::Printf(TEXT("Base core: %s"), *Block->DesignPartId);
    OnChanged.Broadcast();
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
    FPlacedBlock Candidate = *Block;
    if (bRotate)
    {
        Candidate.Rotation = FBuildGeometry::SnapRotationToGrid(FQuat(Axis, Steps * HALF_PI) * Block->Rotation);
        Candidate.CenterCm = Geometry.CalculateRotationPosition(Block->CenterCm, Block->Rotation,
            Candidate.Rotation, Block->Dimensions);
    }
    else
    {
        Candidate.CenterCm = Geometry.SnapCenterByMinCorner(Block->CenterCm + Axis * GridSizeCm * Steps,
            Block->Rotation, Block->Dimensions);
    }
    Out.bHit = Steps != 0;
    Out.CenterCm = Candidate.CenterCm;
    Out.Rotation = Candidate.Rotation;
    Out.Dimensions = Candidate.Dimensions;
    if (!Out.bHit)
    {
        return true;
    }
    if (!IsWithinRangeOf(Out.CenterCm, CameraLocationCm, GetBuildRangeCm()))
    {
        Out.Reason = TEXT("That edit leaves the build range.");
        return false;
    }
    Out.bValid = bDuplicate ? Session->ValidatePlacement(Block->PartTypeId, Candidate.CenterCm,
        Candidate.Rotation, Out.Reason) : Session->ValidatePose(Candidate, Block->Id, Out.Reason);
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
    const FVector Size = Session->GetGeometry().GetBounds(Block->CenterCm, Block->Rotation, Block->Dimensions).GetSize();
    // Advance by the selected part's rotated footprint so a drag cannot skip a blocked cell.
    const int32 Stride = FMath::Max(1, FMath::RoundToInt((Size | WorldAxis.GetAbs()) / GridSizeCm));
    if (FMath::Abs(Distance) + UE_KINDA_SMALL_NUMBER < Stride * GridSizeCm)
    {
        return false;
    }

    FString Error;
    return MoveSelected(WorldAxis, Distance > 0.0 ? Stride : -Stride, true, Error);
}

bool FBuildWorkshop::MoveSelected(const FVector& WorldAxis, int32 Steps, bool bDuplicate, FString& OutError)
{
    const FPlacedBlock* Block = GetSelectedBlock();
    if (!Block)
    {
        OutError = TEXT("Select a block first.");
        return false;
    }
    if (Steps == 0 || WorldAxis.IsNearlyZero())
    {
        OutError = TEXT("Choose a move direction.");
        return false;
    }
    const FVector Axis = WorldAxis.GetSafeNormal();
    const FVector Delta = Axis * GridSizeCm * Steps;
    const FVector Candidate = Session->GetGeometry().SnapCenterByMinCorner(Block->CenterCm + Delta,
        Block->Rotation, Block->Dimensions);
    if (!IsWithinRangeOf(Candidate, CameraLocationCm, GetBuildRangeCm()))
    {
        OutError = TEXT("That move leaves the build range.");
        return false;
    }

    if (bDuplicate)
    {
        const FString PartTypeId = Block->PartTypeId;
        const FQuat Rotation = Block->Rotation;
        if (!Session->Place(PartTypeId, Candidate, Rotation, OutError, Block->MaterialId))
        {
            return false;
        }
        SelectedBlockId = Session->GetBlocks().Last().Id;
        CountAction(EBuildAction::Placed);
        Status = FString::Printf(TEXT("Duplicated %s (%d blocks)"), *PartTypeId, Session->GetBlockCount());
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
    Status = FString::Printf(TEXT("Moved block %d"), BlockId);
    Broadcast(EBuildAction::Moved, BlockId);
    return true;
}

bool FBuildWorkshop::ResizeSelectedHangar(int32 LocalAxis, int32 DeltaMeters, FString& OutError)
{
    if (!Session || Target.Kind != EBuildTargetKind::BaseDesign)
    {
        OutError = TEXT("Resize hangars in the base workshop.");
        return false;
    }
    if (!Session->ResizeHangar(SelectedBlockId, LocalAxis, DeltaMeters, OutError))
    {
        return false;
    }
    UpdateStats();
    Autosave();
    Status = TEXT("Hangar resized.");
    Broadcast(EBuildAction::Resized, SelectedBlockId);
    return true;
}

bool FBuildWorkshop::ToggleSelectedHangarEntrance(FString& OutError)
{
    if (!Session || Target.Kind != EBuildTargetKind::BaseDesign)
    {
        OutError = TEXT("Change hangar entrances in the base workshop.");
        return false;
    }
    const FPlacedBlock* Block = GetSelectedBlock();
    if (!Block)
    {
        OutError = TEXT("Select a hangar first.");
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
    Status = FString::Printf(TEXT("Hangar entrance: %s"),
        Next == Siege::EHangarEntrance::Roof ? TEXT("ROOF") : TEXT("FRONT"));
    Broadcast(EBuildAction::Resized, SelectedBlockId);
    return true;
}

bool FBuildWorkshop::RotateSelected(const FVector& WorldAxis, float Degrees, FString& OutError)
{
    const FPlacedBlock* Block = GetSelectedBlock();
    if (!Block)
    {
        OutError = TEXT("Select a block first.");
        return false;
    }
    const int32 QuarterTurns = FMath::RoundToInt(Degrees / 90.0f);
    if (QuarterTurns == 0 || WorldAxis.IsNearlyZero())
    {
        OutError = TEXT("Rotation must be a non-zero quarter turn.");
        return false;
    }
    const FQuat Delta(WorldAxis.GetSafeNormal(), FMath::DegreesToRadians(90.0f * QuarterTurns));
    const FQuat NewRotation = FBuildGeometry::SnapRotationToGrid(Delta * Block->Rotation);
    const FVector NewCenter = Session->GetGeometry().CalculateRotationPosition(Block->CenterCm, Block->Rotation,
        NewRotation, Block->Dimensions);
    if (!IsWithinRangeOf(NewCenter, CameraLocationCm, GetBuildRangeCm()))
    {
        OutError = TEXT("That rotation leaves the build range.");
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
    Status = FString::Printf(TEXT("Rotated block %d"), BlockId);
    Broadcast(EBuildAction::Rotated, BlockId);
    return true;
}

bool FBuildWorkshop::Undo(FString& OutError)
{
    if (!Session->Undo())
    {
        OutError = TEXT("Nothing to undo.");
        return false;
    }
    if (SelectedBlockId != INDEX_NONE && !Session->FindBlock(SelectedBlockId))
    {
        SelectedBlockId = INDEX_NONE;
    }
    ++Counts.Undone;
    UpdateStats();
    Autosave();
    Status = TEXT("Undo");
    Broadcast(EBuildAction::Undone, SelectedBlockId);
    return true;
}

bool FBuildWorkshop::Redo(FString& OutError)
{
    if (!Session->Redo())
    {
        OutError = TEXT("Nothing to redo.");
        return false;
    }
    if (SelectedBlockId != INDEX_NONE && !Session->FindBlock(SelectedBlockId))
    {
        SelectedBlockId = INDEX_NONE;
    }
    ++Counts.Redone;
    UpdateStats();
    Autosave();
    Status = TEXT("Redo");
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
    OnChanged.Broadcast();
    OnAction.Broadcast(Action, BlockId);
}
}
