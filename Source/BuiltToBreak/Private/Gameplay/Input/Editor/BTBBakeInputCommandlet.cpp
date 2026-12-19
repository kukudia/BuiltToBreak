// Authors real Input Actions and IMC_Default. Existing assets are kept unless -Replace is supplied.
#include "Gameplay/Input/Editor/BTBBakeInputCommandlet.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputTriggers.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "UObject/SavePackage.h"
#endif

UBTBBakeInputCommandlet::UBTBBakeInputCommandlet()
{
    IsEditor = true;
    IsClient = false;
    IsServer = false;
    LogToConsole = true;
}

int32 UBTBBakeInputCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    constexpr auto Root = TEXT("/Game/BTB/Input/");
    const bool bReplace = FParse::Param(*Params, TEXT("Replace"));
    if (FPackageName::DoesPackageExist(FString(Root) + TEXT("IMC_Default")) && !bReplace && !FParse::Param(*Params, TEXT("Shortcuts")))
    {
        UE_LOG(LogTemp, Display, TEXT("Keeping existing input profile; use -Replace to regenerate."));
        return 0;
    }
    const auto Save = [](UObject& Asset)
    {
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        const FString File = FPackageName::LongPackageNameToFilename(Asset.GetOutermost()->GetName(),
            FPackageName::GetAssetPackageExtension());
        return UPackage::SavePackage(Asset.GetOutermost(), &Asset, *File, Args);
    };
    const auto Make = [](UClass* Class, const FString& PackageName, const TCHAR* Name) -> UObject*
    {
        UPackage* Package = CreatePackage(*PackageName);
        Package->FullyLoad();
        if (UObject* Existing = FindObject<UObject>(Package, Name))
        {
            return Existing;
        }
        UObject* Asset = NewObject<UObject>(Package, Class, Name, RF_Public | RF_Standalone);
        FAssetRegistryModule::AssetCreated(Asset);
        return Asset;
    };
    auto* Context = CastChecked<UInputMappingContext>(Make(UInputMappingContext::StaticClass(),
        FString(Root) + TEXT("IMC_Default"), TEXT("IMC_Default")));
    const bool bAppend = FParse::Param(*Params, TEXT("Shortcuts"));
    if (!bAppend)
    {
        Context->UnmapAll();
    }
    struct FAxis { const TCHAR* Name; FKey Positive; FKey Negative; FKey AlternatePositive; FKey AlternateNegative; };
    const FAxis Axes[] = {
        {TEXT("IA_Forward"), EKeys::W, EKeys::S, EKeys::Up, EKeys::Down},
        {TEXT("IA_Right"), EKeys::D, EKeys::A, EKeys::Right, EKeys::Left},
        {TEXT("IA_Lift"), EKeys::Q, EKeys::E, FKey(), FKey()},
        {TEXT("IA_Hover"), EKeys::SpaceBar, FKey(), FKey(), FKey()},
        {TEXT("IA_Brake"), EKeys::LeftShift, FKey(), EKeys::RightShift, FKey()},
        {TEXT("IA_Navigate"), EKeys::RightMouseButton, FKey(), FKey(), FKey()},
        {TEXT("IA_Fire"), EKeys::LeftMouseButton, FKey(), FKey(), FKey()}
    };
    for (const FAxis& Axis : Axes)
    {
        if (bAppend)
        {
            break;
        }
        auto* Action = CastChecked<UInputAction>(Make(UInputAction::StaticClass(),
            FString(Root) + Axis.Name, Axis.Name));
        Action->ValueType = EInputActionValueType::Axis1D;
        Action->bConsumeInput = false;
        // Sum opposite keys before clamping: Q+E must cancel rather than picking an arbitrary mapping.
        Action->AccumulationBehavior = EInputActionAccumulationBehavior::Cumulative;
        Action->Modifiers.Reset();
        const auto Map = [Context, Action](FKey Key, bool bNegative)
        {
            if (!Key.IsValid())
            {
                return;
            }
            auto& Mapping = Context->MapKey(Action, Key);
            if (bNegative)
            {
                Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
            }
        };
        Map(Axis.Positive, false);
        Map(Axis.Negative, true);
        Map(Axis.AlternatePositive, false);
        Map(Axis.AlternateNegative, true);
        if (!Save(*Action))
        {
            return 1;
        }
    }
    // Add only missing actions during migration: keep designer changes to existing axes and chords.
    UInputAction* Control = nullptr;
    struct FShortcut { const TCHAR* Name; FKey Key; bool bChord; };
    const FShortcut Shortcuts[] = {
        {TEXT("IA_Ctrl"), EKeys::LeftControl, false},
        {TEXT("IA_Undo"), EKeys::Z, true},
        {TEXT("IA_Redo"), EKeys::Y, true},
        {TEXT("IA_Save"), EKeys::S, true},
        {TEXT("IA_SelectAll"), EKeys::A, true},
        {TEXT("IA_Remove"), EKeys::Delete, false},
        {TEXT("IA_Rotate"), EKeys::R, false},
        {TEXT("IA_Orient"), EKeys::T, false},
        {TEXT("IA_DebugDraw"), EKeys::F3, false},
        {TEXT("IA_Shift"), EKeys::LeftShift, false},
        {TEXT("IA_Menu"), EKeys::Escape, false},
        {TEXT("IA_Wheel"), EKeys::MouseWheelAxis, false},
        {TEXT("IA_Restart"), EKeys::R, false},
        {TEXT("IA_Dig"), EKeys::Z, false},
        {TEXT("IA_Build"), EKeys::X, false},
        {TEXT("IA_Siege"), EKeys::M, false},
        {TEXT("IA_Return"), EKeys::P, false},
        {TEXT("IA_Thrusters"), EKeys::F1, false},
        {TEXT("IA_Debug"), EKeys::F2, false},
        {TEXT("IA_Switch"), EKeys::Tab, false},
        {TEXT("IA_Alt"), EKeys::LeftAlt, false}
    };
    for (const auto& Entry : Shortcuts)
    {
        auto* Action = CastChecked<UInputAction>(Make(UInputAction::StaticClass(),
            FString(Root) + Entry.Name, Entry.Name));
        if (Entry.Key == EKeys::LeftControl)
        {
            Control = Action;
        }
        if (Context->GetMappings().ContainsByPredicate([Action](const auto& M) { return M.Action == Action; }))
        {
            continue;
        }
        Action->bConsumeInput = false;
        Action->ValueType = Entry.Key == EKeys::MouseWheelAxis ? EInputActionValueType::Axis1D : EInputActionValueType::Boolean;
        auto& Mapping = Context->MapKey(Action, Entry.Key);
        if (Entry.bChord)
        {
            auto* Chord = NewObject<UInputTriggerChordAction>(Context);
            Chord->ChordAction = Control;
            Mapping.Triggers.Add(Chord);
        }
        if (Action == Control)
        {
            Context->MapKey(Action, EKeys::RightControl);
        }
        if (Entry.Key == EKeys::LeftShift)
        {
            Context->MapKey(Action, EKeys::RightShift);
        }
        if (Entry.Key == EKeys::LeftAlt)
        {
            Context->MapKey(Action, EKeys::RightAlt);
        }
        if (!Save(*Action))
        {
            return 1;
        }
    }
    UInputAction* Roll = CastChecked<UInputAction>(Make(UInputAction::StaticClass(),
        FString(Root) + TEXT("IA_Roll"), TEXT("IA_Roll")));
    Roll->ValueType = EInputActionValueType::Axis1D;
    Roll->bConsumeInput = false;
    Roll->AccumulationBehavior = EInputActionAccumulationBehavior::Cumulative;
    UInputAction* Shift = CastChecked<UInputAction>(Make(UInputAction::StaticClass(),
        FString(Root) + TEXT("IA_Shift"), TEXT("IA_Shift")));
    const auto AddRollChord = [Context, Roll, Shift](const FKey Key, const bool bNegative)
    {
        const bool bExists = Context->GetMappings().ContainsByPredicate([Roll, Key](const auto& Mapping)
        {
            return Mapping.Action == Roll && Mapping.Key == Key;
        });
        if (bExists)
        {
            return;
        }
        auto& Mapping = Context->MapKey(Roll, Key);
        if (bNegative)
        {
            Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
        }
        auto* Chord = NewObject<UInputTriggerChordAction>(Context);
        Chord->ChordAction = Shift;
        Mapping.Triggers.Add(Chord);
    };
    AddRollChord(EKeys::D, false);
    AddRollChord(EKeys::A, true);
    if (!Save(*Roll))
    {
        return 1;
    }
    return Save(*Context) ? 0 : 1;
#else
    return 1;
#endif
}
