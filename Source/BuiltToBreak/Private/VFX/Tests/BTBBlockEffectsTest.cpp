// PIE regression: adjacent wear, swap removal, destruction, repair/restore, and world-owned shard expiry.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Build/PartArt.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/PointLight.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Siege/BTBStructureActor.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"

namespace
{
class FBlockEffectsProbe : public IAutomationLatentCommand
{
public:
    explicit FBlockEffectsProbe(FAutomationTestBase& InTest) : Test(InTest) {}

    bool Update() override
    {
        auto* Context = GEditor->GetPIEWorldContext();
        UWorld* World = Context ? Context->World() : nullptr;
        if (FPlatformTime::Seconds() - Started > 90)
        {
            Test.AddError(TEXT("Block effects PIE timed out"));
            return true;
        }
        if (!World || !World->HasBegunPlay() || !World->GetFirstPlayerController())
        {
            return false;
        }
        auto* Effects = World->GetSubsystem<UBTBWorldVfx>();
        const double Now = World->GetTimeSeconds();
        if (Stage == 0)
        {
            UWidgetLayoutLibrary::RemoveAllWidgets(World);
            const FVector Center(0, 0, 100000);
            auto* Camera = World->SpawnActor<ACameraActor>();
            const FVector Eye = Center + FVector(-344, -94, 116);
            Camera->SetActorLocationAndRotation(Eye, (Center - Eye).Rotation());
            World->GetFirstPlayerController()->SetViewTarget(Camera);
            auto* Wall = World->SpawnActor<ABTBStructureActor>();
            Wall->SetActorLocation(Center);
            auto* Light = World->SpawnActor<APointLight>(Center + FVector(-280, 80, 185), FRotator::ZeroRotator);
            auto* Fill = CastChecked<UPointLightComponent>(Light->GetLightComponent());
            Fill->SetMobility(EComponentMobility::Movable);
            Fill->SetIntensity(1450);
            Fill->SetLightColor(FLinearColor(0.65f, 0.8f, 1));
            Target = Wall;
            auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
            auto* Metal = BTB::PartArt::LoadStructuralSurface(TEXT("metal"));
            for (int32 Index = 0; Index < 4; ++Index)
            {
                Wall->AddModule(FTransform(FVector(0, (Index-1.5)*114, 0)), 100, false, *Cube, Metal, TEXT("metal"));
            }
            Wall->BuildModuleVisualBatches();
            for (int32 Index = 1; Index < 4; ++Index)
            {
                Wall->ApplyModuleDamage(*Wall->GetModuleComponent(Index), Index * 31);
            }
            Test.TestEqual(TEXT("Three damaged faces"), Wall->GetWornBlockCount(), 3);
            Stage = 1;
            At = Now;
            return false;
        }
        auto* Wall = Target.Get();
        if ((!Wall && Stage != 6) || !Effects->GetProfile())
        {
            Test.AddError(TEXT("Missing wall or profile"));
            return true;
        }
        const double Age = Now - At;
        if (Stage == 1 && Age > 3)
        {
            Capture(TEXT("Wear"));
            Stage = 2;
        }
        else if (Stage == 2 && Age > 3.6)
        {
            Wall->RepairLiveModule(1, 100);
            Wall->ApplyModuleDamage(*Wall->GetModuleComponent(2), 50);
            Test.TestEqual(TEXT("Only critical neighbor remains"), Wall->GetWornBlockCount(), 1);
            Test.TestEqual(TEXT("Single breakup"), Effects->GetShardCount(), Effects->GetProfile()->ShardsPerBlock);
            Wall->ApplyModuleDamage(*Wall->GetModuleComponent(2), 50);
            Test.TestEqual(TEXT("No duplicate"), Effects->GetShardCount(), Effects->GetProfile()->ShardsPerBlock);
            Stage = 3;
            At = Now;
        }
        else if (Stage == 3 && Age > 0.19)
        {
            Capture(TEXT("Burst"));
            Stage = 4;
        }
        else if (Stage == 4 && Age > 0.38)
        {
            Capture(TEXT("Chips"));
            Stage = 5;
        }
        else if (Stage == 5 && Age > 1)
        {
            Wall->RestoreModuleHealth(TArray<float>{100, 45, 100, 100});
            Test.TestEqual(TEXT("Restore leaves one damaged slot"), Wall->GetWornBlockCount(), 1);
            Wall->RepairLiveModule(1, 100);
            Test.TestEqual(TEXT("Restore then repair clears wear"), Wall->GetWornBlockCount(), 0);
            for (int32 Index = 0; Index < 32; ++Index)
            {
                Effects->BreakBlock(*Wall, Wall->GetActorTransform(), FVector::ZeroVector, FLinearColor::Gray, TEXT("metal"));
            }
            Test.TestTrue(TEXT("Bounded volley"), Effects->GetShardCount() <= Effects->GetProfile()->ShardBudget);
            Wall->Destroy();
            Stage = 6;
            At = Now;
        }
        else if (Stage == 6 && Age > Effects->GetProfile()->ShardLifetime + 0.3)
        {
            Test.TestEqual(TEXT("All shards expired after owner removal"), Effects->GetShardCount(), 0);
            return true;
        }
        return false;
    }

private:
    void Capture(const TCHAR* Name)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("BTBBlockCapture")))
        {
            // Global screenshot requests can be consumed by the editor viewport before PIE draws.
            auto* Viewport = GEditor->GetPIEWorldContext()->World()->GetGameViewport()->Viewport;
            TArray<FColor> Pixels;
            if (!Viewport || !GetViewportScreenShot(Viewport, Pixels))
            {
                Test.AddError(TEXT("No PIE pixels available"));
                return;
            }
            const FIntPoint Size = Viewport->GetSizeXY();
            TArray64<uint8> PNG;
            FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, PNG);
            const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation") /
                (FString(TEXT("Block")) + Name + TEXT(".png"));
            Test.TestTrue(TEXT("Saved block preview"), FFileHelper::SaveArrayToFile(PNG, *Path));
        }
    }

    FAutomationTestBase& Test;
    TWeakObjectPtr<ABTBStructureActor> Target;
    double Started = FPlatformTime::Seconds();
    double At = 0;
    int32 Stage = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBBlockEffectsTest, "BTB.VFX.BlockEffects",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FBTBBlockEffectsTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FBlockEffectsProbe(*this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
