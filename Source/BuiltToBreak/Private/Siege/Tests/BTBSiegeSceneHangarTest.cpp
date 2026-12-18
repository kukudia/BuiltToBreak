// Enters Siege through the menu and checks hangar interactions and autonomous flight in PIE.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Design/BTBDesignPreview.h"
#include "Editor.h"
#include "Weather/BTBMeteor.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/HUDHitBox.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Misc/AutomationTest.h"
#include "Materials/MaterialInterface.h"
#include "Gameplay/BTBWorldPlayerController.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/BTBStructureActor.h"
#include "Siege/UI/BTBSiegeHUD.h"
#include "Siege/BTBSiegeInput.h"
#include "Siege/HangarRules.h"
#include "Siege/Hangars/BTBSiegeHangar.h"
#include "Sim/BTBVehicle.h"
#include "Slate/SceneViewport.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBMainMenuWidget.h"

struct FCheckBTBSiegeSceneHangar : public IAutomationLatentCommand
{
    enum class ECheck { Hangar, Picker, CitadelFlight, CrownFlight, CrownFrameTime, MeteorStress };
    TSet<TWeakObjectPtr<ABTBMeteor>> Impacts;
    TArray<double> Frames;
    double LastFrame = 0;
    FCheckBTBSiegeSceneHangar(FAutomationTestBase* InTest, ECheck InCheck)
        : Test(InTest), Check(InCheck) {}
    virtual bool Update() override;
    FAutomationTestBase* Test = nullptr;
    bool bOpened = false;
    ECheck Check;
    double StartTime = FPlatformTime::Seconds();
    // Measure camera and flight deadlines from stage readiness, excluding map load.
    double ReadyAt = 0.0;
    TOptional<FVector> Launch;
};

static bool ClickHangarUndeploy(FAutomationTestBase* Test, ABTBSiegeStage& Stage, AHUD& HUD, int32 Slot,
    bool bTimedOut)
{
    const auto* Box = HUD.GetHitBoxWithName(FName(TEXT("SiegeBayUndeploy"), Slot + 1));
    if (!Box)
    {
        if (bTimedOut)
        {
            Test->AddError(TEXT("Undeploy hitbox missing from Ship Actions."));
        }
        return bTimedOut;
    }
        const int64 Expected = Stage.GetMatch().GetCoins() + Stage.GetUndeployRefund(Slot).Get(-1);
    const int32 BeforeShips = Stage.GetDeployedCount();
    const AActor* const View = HUD.GetOwningPlayerController()->GetViewTarget();
    // AHUD adds the scene-view coordinate offset inside this method; dispatch the
    // named region after checking the visible row to keep the test independent of RHI viewport scale.
    HUD.NotifyHitBoxClick(FName(TEXT("SiegeBayUndeploy"), Slot + 1));
    Test->TestTrue(TEXT("Undeploy removes the docked ship and pays the quoted refund"),
        Stage.GetDeployedCount() == BeforeShips - 1 && Stage.GetMatch().GetCoins() == Expected);
    Test->TestTrue(TEXT("Undeploy retains the open Ship Actions card and exact camera"),
        Stage.GetPreviewHangar() == Slot && HUD.GetOwningPlayerController()->GetViewTarget() == View);
    return true;
}

static bool CheckShipPicker(FAutomationTestBase* Test, UWorld* World, ABTBWorldGameMode* Mode,
    ABTBSiegeStage* Stage, AHUD* HUD, int32 Slot, FName MarkerName, int64 Balance)
{
    APlayerController* Controller = World->GetFirstPlayerController();
    AActor* PreviousView = Controller->GetViewTarget();
    HUD->NotifyHitBoxClick(MarkerName);
    int32 PickedDesign = INDEX_NONE;
    constexpr int32 PageSize = 6;
    const int32 FirstOption = FMath::Max(0, Stage->GetHangarDesignIndex(Slot)) / PageSize * PageSize;
    for (int32 Index = FirstOption; Index < Stage->GetDefenderOptionCount() && Index < FirstOption + PageSize; ++Index)
    {
        if (Stage->DefenderOptionFits(Slot, Index) &&
            Stage->GetDefenderOptionPrice(Index) == Stage->GetDefenderPrice())
        {
            PickedDesign = Index;
            break;
        }
    }
    if (!Test->TestTrue(TEXT("A compatible design is available on the active dropdown page"),
        PickedDesign != INDEX_NONE))
    {
        return false;
    }
    // Use the existing preview utility to place an obstacle on this design's actual docked hull.
    FString PreviewStatus;
    if (!Test->TestTrue(TEXT("Build a preview for obstacle placement"),
        Stage->SetHangarDesign(Slot, PickedDesign, PreviewStatus)))
    {
        return false;
    }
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
        return false;
    }
    const auto* Mesh = Preview->FindComponentByClass<UStaticMeshComponent>();
    if (!Test->TestNotNull(TEXT("A preview part supplies an obstacle location"), Mesh))
    {
        return false;
    }
    const FVector ObstaclePosition = Mesh->Bounds.Origin;
    HUD->NotifyHitBoxClick(TEXT("SiegeCancelPreview"));
    HUD->NotifyHitBoxClick(MarkerName);
    const FName Option(TEXT("SiegeDesignOption"), PickedDesign - FirstOption + 1);

    auto* Obstacle = World->SpawnActor<AActor>();
    auto* Box = NewObject<UBoxComponent>(Obstacle);
    Obstacle->SetRootComponent(Box);
    Box->InitBoxExtent(FVector(30.0));
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->RegisterComponent();
    Box->SetWorldLocation(ObstaclePosition);
    HUD->NotifyHitBoxClick(Option);
    Test->TestTrue(TEXT("A dock obstruction keeps the picker open and preserves the roster and coins"),
        Stage->GetPreviewHangar() == Slot && Stage->GetDeployedCount() == 0 &&
        Stage->GetMatch().GetCoins() == Balance && Mode->GetCommandStatus().Contains(TEXT("blocked")));
    Obstacle->Destroy();
    AActor* HangarView = Controller->GetViewTarget();
    HUD->NotifyHitBoxClick(Option);
    Test->TestTrue(TEXT("A single option click purchases the design and preserves the hangar camera"),
        Stage->GetDeployedCount() == 1 && Stage->GetPreviewHangar() == Slot &&
        Stage->GetHangarDesignIndex(Slot) == PickedDesign && HangarView != PreviousView &&
        Controller->GetViewTarget() == HangarView &&
        Stage->GetMatch().GetCoins() == Balance - Stage->GetDefenderOptionPrice(PickedDesign));
    HUD->NotifyHitBoxClick(TEXT("SiegeCancelPreview"));
    if (auto* SiegeHUD = Cast<ABTBSiegeHUD>(HUD))
    {
        Test->TestTrue(TEXT("Close consumes its press even after the preview/hitboxes change"),
            SiegeHUD->UpdateScenePointerBlocked(true, true));
        Test->TestTrue(TEXT("Holding the consumed press cannot select another hangar"),
            SiegeHUD->UpdateScenePointerBlocked(true, false));
        Test->TestFalse(TEXT("Releasing Close restores scene selection"),
            SiegeHUD->UpdateScenePointerBlocked(false, false));
        Test->TestFalse(TEXT("A fresh press is accepted"), SiegeHUD->UpdateScenePointerBlocked(true, true));
    }
    return Test->TestTrue(TEXT("Close restores the view from before opening the hangar"),
        Stage->GetPreviewHangar() == INDEX_NONE && Controller->GetViewTarget() == PreviousView);
}

bool FCheckBTBSiegeSceneHangar::Update()
{
    const bool bTimedOut = FPlatformTime::Seconds() - StartTime > 75.0;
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
        const bool bCrown = Check == ECheck::CrownFlight || (Check == ECheck::CrownFrameTime || Check == ECheck::MeteorStress);
        Base->SetSelectedOption(bCrown ? TEXT("Crown  |  6 bays") : TEXT("Citadel  |  4 bays"));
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
    const bool bFirstReadyFrame = ReadyAt <= 0.0;
    if (bFirstReadyFrame)
    {
        ReadyAt = FPlatformTime::Seconds();
    }
    if ((Check == ECheck::CrownFrameTime || Check == ECheck::MeteorStress))
    {
        if (bFirstReadyFrame)
        {
            FString Error;
            int32 Swift = 0;
            while (Swift < Stage->GetDefenderOptionCount() && !Stage->GetDefenderOptionName(Swift).Contains(TEXT("Swift")))
            {
                ++Swift;
            }
            const bool bStorm = Check == ECheck::MeteorStress;
            if (bStorm)
            {
                Stage->ConfigureWeatherForTest(BTB::Weather::EWeatherEvent::MeteorShower, 1, 55);
            }
            for (int32 Slot = 0; Slot < (bStorm ? 6 : 4); ++Slot)
            {
                constexpr int32 Order[] = {2, 3, 5, 4, 0, 1};
                const int32 Bay = Order[Slot];
                if (!Stage->SetHangarDesign(Bay, Swift, Error) || !Stage->DeployDefender(Bay, Error))
                {
                    Test->AddError(Error);
                    return true;
                }
            }
            if (!Stage->BeginWave(Error))
            {
                Test->AddError(Error);
                return true;
            }
        }
        const double Now = FPlatformTime::Seconds();
        if (LastFrame > 0)
        {
            Frames.Add((Now - LastFrame) * 1000);
            if (Frames.Last() > 100)
            {
                UE_LOG(LogTemp, Display, TEXT("Crown long frame %.2f ms at %.3f s, impacts so far %d"),
                    Frames.Last(), Now - ReadyAt, Impacts.Num());
            }
        }
        LastFrame = Now;
        if (Check == ECheck::MeteorStress)
        {
            for (TActorIterator<ABTBMeteor> It(World); It; ++It)
            {
                if (It->HasImpacted())
                {
                    Impacts.Add(*It);
                }
            }
            if (Now - ReadyAt < 65)
            {
                return false;
            }
            UE_LOG(LogTemp, Display, TEXT("Crown storm: %d distinct meteor impacts"), Impacts.Num());
            Test->TestTrue(TEXT("Multiple meteors struck during six-ship combat"), Impacts.Num() >= 3);
        }
        else if (Now - ReadyAt < 45)
        {
            return false;
        }
        Frames.Sort();
        if (Test->TestTrue(TEXT("Crown battle sampled"), Frames.Num() > 0))
        {
            UE_LOG(LogTemp, Display, TEXT("Crown frames %d p50 %.2f p95 %.2f p99 %.2f max %.2f ms"),
                Frames.Num(), Frames[Frames.Num() / 2], Frames[Frames.Num() * 95 / 100], Frames[Frames.Num() * 99 / 100], Frames.Last());
        }
        return true;
    }
    if (Check == ECheck::CitadelFlight || Check == ECheck::CrownFlight)
    {
        const int32 Slot = Check == ECheck::CrownFlight ? 5 : 3;
        if (bFirstReadyFrame)
        {
            Test->TestEqual(TEXT("Selected base bay count"), Stage->GetHangarCount(), Slot + 1);
            FString Error;
            if (!Stage->DeployDefender(Slot, Error) || !Stage->BeginWave(Error))
            {
                Test->AddError(Error);
                return true;
            }
        }
        auto* Ship = Stage->GetBayDefenderForTest(Slot);
        if (Ship && Stage->GetBayRouteLegForTest(Slot) == 2)
        {
            if (!Launch.IsSet())
            {
                Launch = Ship->GetActorLocation();
            }
            const double Travel = FVector::Dist2D(Launch.GetValue(), Ship->GetActorLocation());
            if (Travel > 1000.0)
            {
                Test->TestNull(TEXT("Defender moved without player input"), Stage->GetPilotedShip());
                Test->AddInfo(FString::Printf(TEXT("Post-launch horizontal travel %.0f cm"), Travel));
                return true;
            }
        }
        if (FPlatformTime::Seconds() - ReadyAt > 25.0)
        {
            Test->AddError(TEXT("Defender failed to fly 10 m after launch"));
            return true;
        }
        return false;
    }
    if (Check == ECheck::Picker)
    {
        constexpr int32 Slot = 0;
        if (Stage->GetPreviewHangar() == Slot && Stage->GetDeployedCount() == 1)
        {
            return ClickHangarUndeploy(Test, *Stage, *HUD, Slot, bTimedOut);
        }
        auto* SiegeHUD = CastChecked<ABTBSiegeHUD>(HUD);
        for (int32 Panel = 0; Panel < 2; ++Panel)
        {
            if (Panel == 0)
            {
                SiegeHUD->TogglePropulsion();
            }
            else
            {
                SiegeHUD->ToggleDiagnostics();
#if ENABLE_DRAW_DEBUG
        {
            auto* Mask = IConsoleManager::Get().FindConsoleVariable(TEXT("btb.StructureDebug"));
            const int32 Previous = Mask->GetInt();
            Mask->Set(8, ECVF_SetByConsole);
            SiegeHUD->NotifyHitBoxClick(TEXT("StructureTab"));
            SiegeHUD->NotifyHitBoxClick(FName(TEXT("StructureLayer"), 5));
            Test->TestEqual(TEXT("Structure panel adds mesh to console connectivity"), Mask->GetInt(), 24);
            SiegeHUD->NotifyHitBoxClick(TEXT("SiegeDiagnosticsClear"));
            Test->TestEqual(TEXT("All off clears structure layers"), Mask->GetInt(), 0);
            Mask->Set(Previous, ECVF_SetByConsole);
            SiegeHUD->NotifyHitBoxClick(TEXT("StructureTab"));
        }
#endif
            }
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::RightMouseButton, IE_Pressed, 1.f));
            Test->TestTrue(TEXT("Right drag hides the pointer even with a Siege tools panel open"),
                SiegeHUD->AreToolsOpen() && !Controller->bShowMouseCursor);
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::RightMouseButton, IE_Released, 0.f));
            Test->TestTrue(TEXT("Right release restores the pointer without closing the tools panel"),
                SiegeHUD->AreToolsOpen() && Controller->bShowMouseCursor);
            SiegeHUD->CloseTools();
        }
        // A HUD dispatch verifies the picker even when the PIE window cannot show the projected marker.
        const FName Bay(TEXT("SiegeSceneBay"), Slot + 1);
        if (CheckShipPicker(Test, World, Mode, Stage, HUD, Slot, Bay, Stage->GetMatch().GetCoins()))
        {
            SiegeHUD->TogglePropulsion();
            HUD->NotifyHitBoxClick(Bay);
            return !Test->TestEqual(TEXT("An open propulsion panel does not block Manage"),
                Stage->GetPreviewHangar(), Slot);
        }
        return true;
    }
    if (!Stage->IsFreeSpectator())
    {
        // The controller enters the free camera on its next tick; give it a few frames.
        if (FPlatformTime::Seconds() - ReadyAt < 5.0)
        {
            return false;
        }
    }
    Test->TestTrue(TEXT("Siege starts on the free spectator camera"), Stage->IsFreeSpectator());
    if (auto* WorldPC = Cast<ABTBWorldPlayerController>(Controller))
    {
        auto* Viewport = World->GetGameViewport()->GetGameViewport();
        if (!Test->TestNotNull(TEXT("PIE has a scene viewport for mouse input"), Viewport))
        {
            return true;
        }
        const FGeometry Geometry = Viewport->GetCachedGeometry();
        const FVector2D Point = Geometry.LocalToAbsolute(Geometry.GetLocalSize() * 0.5);
        const FPointerEvent Press(0, Point, Point, { EKeys::RightMouseButton }, EKeys::RightMouseButton, 0,
            FModifierKeysState());
        const bool bNullRHI = FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
        if (bNullRHI)
        {
            WorldPC->InputKey(FInputKeyEventArgs(Viewport, INPUTDEVICEID_NONE, EKeys::RightMouseButton,
                IE_Pressed, 1.0f, false, 0));
        }
        else
        {
            Viewport->OnMouseButtonDown(Geometry, Press);
        }
        Test->TestTrue(TEXT("Right mouse press reaches the siege controller"),
            WorldPC->IsRightMouseLookHeld());
        Test->TestFalse(TEXT("Right mouse hides the cursor for camera look"), WorldPC->bShowMouseCursor);
        const FPointerEvent Release(0, Point, Point, {}, EKeys::RightMouseButton, 0, FModifierKeysState());
        if (bNullRHI)
        {
            WorldPC->InputKey(FInputKeyEventArgs(Viewport, INPUTDEVICEID_NONE, EKeys::RightMouseButton,
                IE_Released, 0.0f, false, 0));
        }
        else
        {
            Viewport->OnMouseButtonUp(Geometry, Release);
        }
        Test->TestTrue(TEXT("Releasing right mouse restores the UI cursor"), WorldPC->bShowMouseCursor);
    }
    int32 FrontRoofs = 0;
    int32 RoofBayWalls = 0;
    for (TActorIterator<ABTBSiegeHangar> Bay(World); Bay; ++Bay)
    {
        if (Bay->GetOwner() != Stage)
        {
            continue;
        }
        auto* Base = Bay->GetShellStructure();
        if (!Test->TestNotNull(TEXT("Hangar shell belongs to the deployed Base"), Base))
        {
            continue;
        }
        const auto Placement = Bay->GetPlacement();
        const int32 BrickCount = BTB::Siege::HangarTileCount(Placement.Size, Placement.Entrance);
        Test->TestEqual(TEXT("Every source tile is one ordinary Base module"), Bay->GetShellBrickCount(), BrickCount);
        const int32 ModuleIndex = Bay->GetShellModuleIndex(BrickCount / 2);
        auto* Module = Base->GetModuleComponent(ModuleIndex);
        Test->TestTrue(TEXT("The Base owns the shell brick"), Module && Module->GetOwner() == Base);
        const FTransform Pose = Base->GetModuleWorldTransform(ModuleIndex);
        FHitResult Hit;
        bool bTraced = false;
        for (const double Sign : {-1.0, 1.0})
        {
            const FVector Start = Pose.GetLocation() + Pose.GetRotation().RotateVector(FVector(400 * Sign, 0, 0));
            if (World->LineTraceSingleByChannel(Hit, Start, Pose.GetLocation(), ECC_Visibility) &&
                Hit.GetActor() == Base && Base->ResolveModuleHit(Hit) == Module)
            {
                bTraced = true;
                break;
            }
        }
        Test->TestTrue(TEXT("Weapons hit the ordinary Base brick component"), bTraced);
        Test->TestTrue(TEXT("Shared Base damage removes the traced brick"),
            bTraced && Base->ApplyModuleDamage(*Module, 600) && !Base->IsModuleAlive(ModuleIndex));
        Test->TestEqual(TEXT("One brick leaves the shell"), Bay->GetAliveShellBrickCount(), BrickCount - 1);
        Test->TestTrue(TEXT("Base repair quote includes shell damage exactly once"), Stage->GetBaseRepairQuote() > 0);
        const int64 RepairQuote = Stage->GetBaseRepairQuote();
        const int64 BalanceBeforeRepair = Stage->GetMatch().GetCoins();
        HUD->NotifyHitBoxClick(TEXT("SiegeRepairBase"));
        Test->TestTrue(TEXT("The HUD repair command restores its hangar brick and charges the quote"),
            Base->IsModuleAlive(ModuleIndex) &&
            Stage->GetMatch().GetCoins() == BalanceBeforeRepair - RepairQuote);
        HUD->NotifyHitBoxClick(TEXT("SiegeRepairBase"));
        Test->TestTrue(TEXT("Repeated HUD repair on an intact base does not spend coins"),
            Stage->GetBaseRepairQuote() == 0 &&
            Stage->GetMatch().GetCoins() == BalanceBeforeRepair - RepairQuote);
        Test->TestEqual(TEXT("Restored Base includes the entire shell"), Bay->GetAliveShellBrickCount(), BrickCount);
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
        const auto* Camera = Controller->GetViewTarget();
        for (TActorIterator<ABTBSiegeHangar> Hangar(World); Hangar; ++Hangar)
        {
            if (Stage->FindSceneHangar(*Hangar) == Slot)
            {
                Test->TestTrue(TEXT("The preview camera looks into the center of the hangar"),
                    FVector::DotProduct(Camera->GetActorForwardVector(),
                        (Hangar->GetActorLocation() - Camera->GetActorLocation()).GetSafeNormal()) > 0.999);
                break;
            }
        }
        HUD->NotifyHitBoxClick(TEXT("SiegeConfirmPreview"));
        Test->TestTrue(TEXT("Opening Deploy leaves the bay empty and confirmation requires a list selection"),
            !Stage->HasSelectedHangarPreview() && Stage->GetDeployedCount() == 0 &&
            Stage->GetMatch().GetCoins() == Balance && Mode->GetCommandStatus().Contains(TEXT("Select a ship")));
        HUD->NotifyHitBoxClick(TEXT("SiegeCancelPreview"));
        Test->TestTrue(TEXT("Cancel restores the previous camera and balance"),
            Stage->GetPreviewHangar() == INDEX_NONE && Controller->GetViewTarget() == Overview &&
            Stage->GetMatch().GetCoins() == Balance);
        if (!CheckShipPicker(Test, World, Mode, Stage, HUD, Slot, MarkerName, Balance))
        {
            return true;
        }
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
        Test->TestEqual(TEXT("Ship Actions was closed before re-opening the bay"),
            Stage->GetPreviewHangar(), INDEX_NONE);
        HUD->NotifyHitBoxClick(MarkerName);
        const FName UndeployBox(TEXT("SiegeBayUndeploy"), Slot + 1);
        HUD->NotifyHitBoxClick(UndeployBox);
        Test->TestTrue(TEXT("Undeploy keeps the emptied bay open"),
            Stage->GetPreviewHangar() == Slot && Controller->GetViewTarget() != Overview &&
            !Stage->HasSelectedHangarPreview());
        Test->TestTrue(TEXT("Undeploy clears the berth and refunds exactly the residual value"),
            Stage->GetDeployedCount() == 0 && !IsValid(Defender) && Stage->GetMatch().GetCoins() == Balance - Repair);
        HUD->NotifyHitBoxClick(UndeployBox);
        Test->TestEqual(TEXT("A repeated command cannot refund twice"), Stage->GetMatch().GetCoins(), Balance - Repair);
        HUD->NotifyHitBoxClick(TEXT("SiegeCancelPreview"));
        Test->TestTrue(TEXT("Close restores the pre-preview camera after Undeploy"),
            Stage->GetPreviewHangar() == INDEX_NONE && Controller->GetViewTarget() == Overview);
        return true;
    }
    if (bTimedOut)
    {
        Test->AddError(TEXT("Timed out waiting for a visible Meridian scene hangar marker."));
    }
    return bTimedOut;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBCrownStorm, "BTB.Editor.CrownMeteorStress",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)
bool FBTBCrownStorm::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBSiegeSceneHangar(this, FCheckBTBSiegeSceneHangar::ECheck::MeteorStress));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegeCrownFrameTime, "BTB.Editor.SiegeCrownFrameTime",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)
bool FBTBSiegeCrownFrameTime::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBSiegeSceneHangar(this, FCheckBTBSiegeSceneHangar::ECheck::CrownFrameTime));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegeAutonomousLaunchTest, "BTB.Editor.SiegeAutonomousLaunch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegeAutonomousLaunchTest::RunTest(const FString&)
{
    using ECheck = FCheckBTBSiegeSceneHangar::ECheck;
    for (const auto Check : {ECheck::CitadelFlight, ECheck::CrownFlight})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
        ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
        ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBSiegeSceneHangar(this, Check));
        ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegeSceneHangarTest, "BTB.Editor.SiegeSceneHangar",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegeSceneHangarTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBSiegeSceneHangar(this, FCheckBTBSiegeSceneHangar::ECheck::Hangar));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSiegeShipPickerTest, "BTB.Editor.SiegeShipPicker",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSiegeShipPickerTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckBTBSiegeSceneHangar(this, FCheckBTBSiegeSceneHangar::ECheck::Picker));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
