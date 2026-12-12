// Authors real Input Actions and IMC_Default. Existing assets are kept unless -Replace is supplied.
#include "Gameplay/Input/Editor/BTBBakeInputCommandlet.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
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
    if (FPackageName::DoesPackageExist(FString(Root) + TEXT("IMC_Default")) && !bReplace)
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
    Context->UnmapAll();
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
    return Save(*Context) ? 0 : 1;
#else
    return 1;
#endif
}
