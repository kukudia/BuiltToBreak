// Uses the projected Meridian deployment control to exercise selection and confirmation in PIE.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Design/BTBDesignPreview.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/HUDHitBox.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Misc/AutomationTest.h"
#include "Materials/MaterialInterface.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/HangarRules.h"
#include "Siege/Hangars/BTBSiegeHangar.h"
#include "Sim/BTBVehicle.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBMainMenuWidget.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckBTBSiegeSceneHangar, FAutomationTestBase*, Test,
    bool, bOpened);

bool FCheckBTBSiegeSceneHangar::Update()
{
    const bool bTimedOut = FPlatformTime::Seconds() - StartTime > 16.0;
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    auto* Controller = World ? World->GetFirstPlayerController() : nullptr;
    if (!Controller)
    {
        return bTimedOut ? !Test->TestNotNull(TEXT("PIE controller"), Controller) : false;
    }
    if (!bOpened)
    {
        auto* MenuController = Cast<ABTBPlayablePlayerController>(Controller);
        auto* Menu = MenuController ? MenuController->GetMenuWidget() : nullptr;
        auto* Base = Menu ? Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("BaseCombo"))) : nullptr;
        auto* Design = Menu ? Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("DesignCombo"))) : nullptr;
        auto* Entry = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("SiegeButton"))) : nullptr;
        if (!Base || !Design || !Entry)
        {
            return bTimedOut ? !Test->TestTrue(TEXT("Siege menu controls are available"), false) : false;
        }
        Base->SetSelectedOption(TEXT("Meridian Airworks  [Example]"));
        Design->SetSelectedOption(TEXT("Finch  [Sample]"));
        Entry->OnClicked.Broadcast();
        bOpened = true;
        return false;
    }
    auto* Mode = World->GetAuthGameMode<ABTBWorldGameMode>();
    auto* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    auto* HUD = Controller->GetHUD();
    if (!Stage || !Stage->IsStageReady() || !HUD)
    {
        return bTimedOut ? !Test->TestTrue(TEXT("Meridian stage and HUD are ready"), false) : false;
    }
    int32 FrontRoofs = 0;
    int32 RoofBayWalls = 0;
    for (TActorIterator<ABTBSiegeHangar> Bay(World); Bay; ++Bay)
    {
        if (Bay->GetOwner() != Stage)
        {
            continue;
        }
        auto* Bricks = Bay->FindComponentByClass<UInstancedStaticMeshComponent>();
        if (!Test->TestNotNull(TEXT("Every hangar owns its modular shell batch"), Bricks))
        {
            continue;
        }
        const auto Placement = Bay->GetPlacement();
        const int32 ExpectedTiles = BTB::Siege::HangarTileCount(Placement.Size, Placement.Entrance);
        Test->TestEqual(TEXT("The shell has one 2x2x1 brick per source tile"), Bricks->GetInstanceCount(),
            ExpectedTiles);
        const UMaterialInterface* Material = Bricks->GetMaterial(0);
        Test->TestTrue(TEXT("The restored shell is opaque and casts shadows"),
            Material && Material->GetBlendMode() == BLEND_Opaque && Bricks->CastShadow);
        Test->TestTrue(TEXT("The visible bricks are non-colliding visual geometry"),
            Bricks->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
        UStaticMeshComponent* CollisionProxy = nullptr;
        for (UActorComponent* Component : Bay->GetComponents())
        {
            if (Component && Component->GetFName() == TEXT("Floor"))
            {
                CollisionProxy = Cast<UStaticMeshComponent>(Component);
                break;
            }
        }
        Test->TestTrue(TEXT("The shell keeps smooth physical blocking collision"),
            CollisionProxy && CollisionProxy->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics &&
            CollisionProxy->GetCollisionResponseToChannel(ECC_PhysicsBody) == ECR_Block);
        if (Bay->bRoofEntrance)
        {
            ++RoofBayWalls;
        }
        else
        {
            ++FrontRoofs;
        }
    }
    Test->TestTrue(TEXT("Meridian contains front-entry and roof-entry hangars"), FrontRoofs > 0 && RoofBayWalls > 0);
    for (int32 Slot = 0; Slot < Stage->GetHangarCount(); ++Slot)
    {
        FVector Anchor;
        FVector2D Screen = FVector2D::ZeroVector;
        bool bOccupied = false;
        const FName MarkerName(TEXT("SiegeSceneBay"), Slot + 1);
        const FHUDHitBox* HitBox = HUD->GetHitBoxWithName(MarkerName);
        const bool bMarker = Stage->TryGetHangarMarker(Slot, Anchor, bOccupied);
        const bool bProjected = bMarker && Controller->ProjectWorldLocationToScreen(Anchor, Screen, true);
        if (bTimedOut)
        {
            int32 Width, Height;
            Controller->GetViewportSize(Width, Height);
            Test->AddInfo(FString::Printf(TEXT("Bay %d marker=%d projected=%d screen=%s hitbox=%d cursor=%d viewport=%dx%d"),
                Slot, bMarker, bProjected, *Screen.ToString(), HitBox != nullptr, Controller->bShowMouseCursor, Width, Height));
        }
        if (!HitBox || !bProjected)
        {
            continue;
        }
        // HUD boxes are in canvas coordinates, but input arrives in viewport coordinates.
        FVector2D ViewportAnchor;
        if (!Controller->ProjectWorldLocationToScreen(Anchor, ViewportAnchor, false))
        {
            continue;
        }
        int32 Width = 0, Height = 0;
        Controller->GetViewportSize(Width, Height);
        bool bFound = false;
        FVector2D Click = FVector2D::ZeroVector;
        for (int32 Y = 0; Y < Height && !bFound; Y += 8)
        {
            for (int32 X = 0; X < Width; X += 8)
            {
                const FVector2D Point(X, Y);
                if (HitBox->Contains(Point - FVector2D(2, 2)) && HitBox->Contains(Point + FVector2D(2, 2)))
                {
                    Click = Point + ViewportAnchor - Screen;
                    bFound = true;
                    break;
                }
            }
        }
        if (!bFound)
        {
            continue;
        }
        const int64 Balance = Stage->GetMatch().GetCoins();
        AActor* const Overview = Controller->GetViewTarget();
        if (!Test->TestTrue(TEXT("Click at the real projected marker selects the same scene hangar"),
            HUD->UpdateAndDispatchHitBoxClickEvents(Click, IE_Pressed) && Stage->GetPreviewHangar() == Slot))
        {
            Test->AddInfo(Mode->GetCommandStatus());
            return true;
        }
        Test->TestTrue(TEXT("Selection changes the view without purchasing"),
            Controller->GetViewTarget() != Overview && Stage->GetMatch().GetCoins() == Balance &&
            Stage->GetDeployedCount() == 0);
        HUD->NotifyHitBoxClick(TEXT("SiegeCancelPreview"));
        Test->TestTrue(TEXT("Cancel restores the previous camera and balance"),
            Stage->GetPreviewHangar() == INDEX_NONE && Controller->GetViewTarget() == Overview &&
            Stage->GetMatch().GetCoins() == Balance);
        HUD->NotifyHitBoxClick(MarkerName);
        ABTBDesignPreview* Preview = nullptr;
        for (TActorIterator<ABTBDesignPreview> Model(World); Model; ++Model)
        {
            if (Model->GetOwner() == Stage)
            {
                Preview = *Model;
                break;
            }
        }
        if (!Test->TestNotNull(TEXT("Deployment preview geometry"), Preview))
        {
            return true;
        }
        const auto* Mesh = Preview->FindComponentByClass<UStaticMeshComponent>();
        if (!Test->TestNotNull(TEXT("A preview part supplies an obstacle location"), Mesh))
        {
            return true;
        }
        auto* Obstacle = World->SpawnActor<AActor>();
        auto* Box = NewObject<UBoxComponent>(Obstacle);
        Obstacle->SetRootComponent(Box);
        Box->InitBoxExtent(FVector(30.0));
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->RegisterComponent();
        Box->SetWorldLocation(Mesh->Bounds.Origin);
        HUD->NotifyHitBoxClick(TEXT("SiegeConfirmPreview"));
        Test->TestTrue(TEXT("A dock obstruction preserves the preview, roster and coins"),
            Stage->GetPreviewHangar() == Slot && Stage->GetDeployedCount() == 0 &&
            Stage->GetMatch().GetCoins() == Balance && Mode->GetCommandStatus().Contains(TEXT("blocked")));
        Obstacle->Destroy();
        HUD->NotifyHitBoxClick(TEXT("SiegeConfirmPreview"));
        Test->TestTrue(TEXT("Confirmation alone purchases the selected ship"),
            Stage->GetDeployedCount() == 1 && Stage->GetPreviewHangar() == INDEX_NONE &&
            Stage->GetMatch().GetCoins() == Balance - Stage->GetDefenderPrice());
        ABTBVehicle* Defender = nullptr;
        for (TActorIterator<ABTBVehicle> It(World); It; ++It)
        {
            if (It->GetOwner() == Stage)
            {
                Defender = *It;
                break;
            }
        }
        if (!Test->TestNotNull(TEXT("The deployed vehicle exists"), Defender))
        {
            return true;
        }
        const int64 PurchasePrice = Balance - Stage->GetMatch().GetCoins();
        Test->TestTrue(TEXT("A healthy docked ship quotes its purchase price"),
            Stage->GetUndeployRefund(Slot).Get(-1) == PurchasePrice);
        Defender->GetDamageModel().ApplyDamage(Defender->GetAssembly().CockpitPartIndex, 10.0f, World->GetTimeSeconds());
        const int64 Repair = Stage->GetDefenderRepairQuote(Slot);
        Test->TestTrue(TEXT("Refund deducts the ship's repair quote"),
            Repair > 0 && Stage->GetUndeployRefund(Slot).Get(-1) == PurchasePrice - Repair);
        const FName UndeployBox(TEXT("SiegeBayUndeploy"), Slot + 1);
        HUD->NotifyHitBoxClick(UndeployBox);
        Test->TestTrue(TEXT("Undeploy clears the berth and refunds exactly the residual value"),
            Stage->GetDeployedCount() == 0 && !IsValid(Defender) && Stage->GetMatch().GetCoins() == Balance - Repair);
        HUD->NotifyHitBoxClick(UndeployBox);
        Test->TestEqual(TEXT("A repeated command cannot refund twice"), Stage->GetMatch().GetCoins(), Balance - Repair);
        return true;
    }
    if (bTimedOut)
    {
        Test->AddError(TEXT("Timed out waiting for a visible Meridian scene hangar marker."));
    }
    return bTimedOut;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegeSceneHangarTest, "BTB.Editor.SiegeSceneHangar",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegeSceneHangarTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBSiegeSceneHangar(this, false));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
