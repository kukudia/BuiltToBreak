// Editor-only regression probe: starts PIE on the preview map and ends it, exercising the same
// GameInstance teardown path that used to assert on rooted runtime audio submixes.
#include "CoreMinimal.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "Engine/GameInstance.h"
#include "PlayInEditorDataTypes.h"
#include "Tests/AutomationCommon.h"
#include "UObject/UObjectIterator.h"

namespace
{
class FBTBStartPIECommand : public IAutomationLatentCommand
{
public:
    explicit FBTBStartPIECommand(FRequestPlaySessionParams InParams) : Params(MoveTemp(InParams))
    {
    }

    virtual bool Update() override
    {
        if (!bRequested)
        {
            bRequested = true;
            StartSeconds = FPlatformTime::Seconds();
            GEditor->RequestPlaySession(Params);
            GEditor->StartQueuedPlaySessionRequest();
            return false;
        }
        if (GEditor->PlayWorld && GEditor->PlayWorld->AreActorsInitialized())
        {
            return true;
        }
        return FPlatformTime::Seconds() - StartSeconds > 30.0;
    }

private:
    FRequestPlaySessionParams Params;
    bool bRequested = false;
    double StartSeconds = 0.0;
};

class FBTBEndPIECommand : public IAutomationLatentCommand
{
public:
    virtual bool Update() override
    {
        GEditor->RequestEndPlayMap();
        return true;
    }
};

class FBTBCheckGameInstanceRoots : public IAutomationLatentCommand
{
public:
    virtual bool Update() override
    {
        int32 RootedChildren = 0;
        for (TObjectIterator<UObject> It; It; ++It)
        {
            UObject* Object = *It;
            if (!IsValid(Object) || !Object->IsRooted())
            {
                continue;
            }
            bool bUnderGameInstance = Object->IsA<UGameInstance>();
            for (UObject* Outer = Object->GetOuter(); !bUnderGameInstance && Outer; Outer = Outer->GetOuter())
            {
                bUnderGameInstance = Outer->IsA<UGameInstance>();
            }
            if (bUnderGameInstance)
            {
                ++RootedChildren;
                if (FAutomationTestBase* Test = FAutomationTestFramework::Get().GetCurrentTest())
                {
                    Test->AddError(FString::Printf(
                        TEXT("Rooted PIE GameInstance object would assert in MarkAsGarbage: %s (%s)"),
                        *Object->GetName(), *Object->GetClass()->GetName()));
                }
            }
        }
        if (FAutomationTestBase* Test = FAutomationTestFramework::Get().GetCurrentTest())
        {
            Test->AddInfo(FString::Printf(TEXT("Rooted PIE GameInstance objects: %d"), RootedChildren));
        }
        return true;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBPIEExitTest, "MigrationEditor.PIEExit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBPIEExitTest::RunTest(const FString& Parameters)
{
    FRequestPlaySessionParams Params;
    Params.WorldType = EPlaySessionWorldType::PlayInEditor;
    Params.GlobalMapOverride = TEXT("/Game/BTB/Maps/L_FinchPreview");
    Params.bAllowOnlineSubsystem = false;

    ADD_LATENT_AUTOMATION_COMMAND(FBTBStartPIECommand(Params));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(2.0f));
    ADD_LATENT_AUTOMATION_COMMAND(FBTBCheckGameInstanceRoots());
    ADD_LATENT_AUTOMATION_COMMAND(FBTBEndPIECommand());
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(5.0f));
    return true;
}
#endif
