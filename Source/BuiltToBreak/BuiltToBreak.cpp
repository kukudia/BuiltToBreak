// Copyright Epic Games, Inc. All Rights Reserved.

#include "BuiltToBreak.h"
#include "Modules/ModuleManager.h"

// Register the Part details viewport only in editor sessions.
#if WITH_EDITOR
#include "PropertyEditorModule.h"
#include "Private/Build/Editor/PartConnectorDetails.h"

class FBTBGameModule : public FDefaultGameModuleImpl
{
public:
    virtual void StartupModule() override
    {
        if (GIsEditor && !IsRunningCommandlet())
        {
            FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor")
                .RegisterCustomClassLayout("BTBPartAsset", FOnGetDetailCustomizationInstance::CreateStatic(
                    &FPartConnectorDetails::Create));
        }
    }

    virtual void ShutdownModule() override
    {
        if (auto* Properties = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
        {
            Properties->UnregisterCustomClassLayout("BTBPartAsset");
        }
    }
};
#else
using FBTBGameModule = FDefaultGameModuleImpl;
#endif

IMPLEMENT_PRIMARY_GAME_MODULE(FBTBGameModule, BuiltToBreak, "BuiltToBreak");
