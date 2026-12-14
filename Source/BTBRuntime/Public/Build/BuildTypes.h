// Shared build-editor vocabulary ported from Unity's BuildTargetContext and BuildType.
// The workshop core, the save library and the world layer all speak these enums so a target switch
// never reinterprets kinds as strings.
#pragma once

#include "CoreMinimal.h"
#include "UI/BTBLanguage.h"

namespace BTB::Build
{
// Unity BuildTargetKind. Player and enemy constructs are vehicle designs; building and base constructs
// are ground-supported structures with their own file directory.
enum class EBuildTargetKind : uint8
{
    PlayerDesign = 0,
    EnemyDesign,
    BuildingDesign,
    BaseDesign,
    Count,
};

// Unity BuildType. Move/Rotate drive selection gizmos; Build drives the ghost preview.
enum class EBuildTool : uint8
{
    Select = 0,
    Move,
    Rotate,
    Build,
    Count,
};

// One completed workshop transaction. Presentation maps these to audio/VFX without the core knowing
// about audio or actors.
enum class EBuildAction : uint8
{
    Placed = 0,
    Deleted,
    Moved,
    Rotated,
    Undone,
    Redone,
    TargetChanged,
    Loaded,
    Saved,
    Resized,
    Count,
};

// One resolved edit target: kind plus the name in that kind's directory. Unity's context also carried
// the inactive names so a path could be built; the workshop owns those names instead.
struct FBuildTargetContext
{
    EBuildTargetKind Kind = EBuildTargetKind::PlayerDesign;
    FString Name;

    FBuildTargetContext() = default;
    FBuildTargetContext(EBuildTargetKind InKind, const FString& InName)
        : Kind(InKind)
        , Name(InName)
    {
    }

    bool IsEnemy() const { return Kind == EBuildTargetKind::EnemyDesign; }
    bool IsStructure() const { return Kind == EBuildTargetKind::BuildingDesign || Kind == EBuildTargetKind::BaseDesign; }
    bool IsValid() const { return Kind != EBuildTargetKind::Count && !Name.IsEmpty(); }

    // Unity's separate persistent directories, mapped to one Saved/BTB/Workshop root.
    const TCHAR* GetFolderName() const
    {
        switch (Kind)
        {
        case EBuildTargetKind::PlayerDesign: return TEXT("Designs");
        case EBuildTargetKind::EnemyDesign: return TEXT("EnemyDesigns");
        case EBuildTargetKind::BuildingDesign: return TEXT("BuildingDesigns");
        case EBuildTargetKind::BaseDesign: return TEXT("BaseDesigns");
        default: return TEXT("Designs");
        }
    }

    const TCHAR* GetDisplayName() const
    {
        switch (Kind)
        {
        case EBuildTargetKind::PlayerDesign: return BTB_LABEL("BuildTypes.Design");
        case EBuildTargetKind::EnemyDesign: return BTB_LABEL("BuildTypes.Enemy");
        case EBuildTargetKind::BuildingDesign: return BTB_LABEL("BuildTypes.Building");
        case EBuildTargetKind::BaseDesign: return BTB_LABEL("BuildTypes.Base");
        default: return BTB_LABEL("BuildTypes.Design");
        }
    }

    static FBuildTargetContext PlayerDesign(const FString& InName) { return {EBuildTargetKind::PlayerDesign, InName}; }
    static FBuildTargetContext EnemyDesign(const FString& InName) { return {EBuildTargetKind::EnemyDesign, InName}; }
    static FBuildTargetContext BuildingDesign(const FString& InName)
    {
        return {EBuildTargetKind::BuildingDesign, InName};
    }
    static FBuildTargetContext BaseDesign(const FString& InName) { return {EBuildTargetKind::BaseDesign, InName}; }
};

inline const TCHAR* BuildActionName(EBuildAction Action)
{
    switch (Action)
    {
    case EBuildAction::Placed: return TEXT("Placed");
    case EBuildAction::Deleted: return TEXT("Deleted");
    case EBuildAction::Moved: return TEXT("Moved");
    case EBuildAction::Rotated: return TEXT("Rotated");
    case EBuildAction::Undone: return TEXT("Undone");
    case EBuildAction::Redone: return TEXT("Redone");
    case EBuildAction::TargetChanged: return TEXT("TargetChanged");
    case EBuildAction::Loaded: return TEXT("Loaded");
    case EBuildAction::Saved: return TEXT("Saved");
    case EBuildAction::Resized: return TEXT("Resized");
    default: return TEXT("Unknown");
    }
}

inline const TCHAR* BuildToolName(EBuildTool Tool)
{
    switch (Tool)
    {
    case EBuildTool::Select: return BTB_LABEL("BuildTypes.Select");
    case EBuildTool::Move: return BTB_LABEL("BuildTypes.Move");
    case EBuildTool::Rotate: return BTB_LABEL("BuildTypes.Rotate");
    case EBuildTool::Build: return BTB_LABEL("BuildTypes.Build");
    default: return TEXT("Unknown");
    }
}
}
