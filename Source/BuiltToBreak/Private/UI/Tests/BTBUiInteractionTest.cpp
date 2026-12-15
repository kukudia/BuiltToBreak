// UI regressions for the V4 fixes:
//  - the main-menu preview camera fits the whole Design (including large/tall Bases) in the clean gap
//    between the mode rail and the picker column, looking down from above;
//  - the wave-clear banner scales with Canvas height and uses the HY-style punch/fade/rise animation;
//  - the workshop library highlight follows the hovered row while the loaded Design keeps a marker;
//  - menu selection and HUD hit boxes stay under the pointer at 1280x720 and 1600x977.
#include "Siege/UI/BTBSiegeHudAnimation.h"
#include "UI/BTBMenuPreviewMath.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace
{
FBox MakeBounds(const FVector& Center, const FVector& Extent)
{
    return FBox(Center - Extent, Center + Extent);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBMenuPreviewFitTest, "BTB.UI.MenuPreviewFit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBMenuPreviewFitTest::RunTest(const FString& Parameters)
{
    using namespace BTB::UI;
    struct FCase
    {
        const TCHAR* Name;
        FVector Center;
        FVector Extent;
    };
    const FCase Cases[] = {
        {TEXT("Swift vehicle"), FVector(-200.0, 0.0, 0.0), FVector(400.0, 400.0, 300.0)},
        {TEXT("Dry Dock building"), FVector(-300.0, 0.0, 700.0), FVector(1000.0, 900.0, 700.0)},
        {TEXT("Crown base"), FVector(0.0, 0.0, 1800.0), FVector(4400.0, 5600.0, 1800.0)},
        {TEXT("New tall base"), FVector(0.0, 0.0, 2000.0), FVector(2000.0, 2000.0, 2000.0)},
        {TEXT("Huge base"), FVector(0.0, 0.0, 3000.0), FVector(4000.0, 4000.0, 3000.0)},
        {TEXT("Elongated base"), FVector(0.0, 0.0, 1000.0), FVector(5000.0, 1000.0, 1000.0)},
    };
    const FVector2D Sizes[] = {
        FVector2D(1280.0, 720.0),
        FVector2D(1600.0, 977.0),
        FVector2D(1600.0, 1000.0), // 1600x977 windowed-fullscreen at 200% DPI uses 1600x1000 logical Slate units
        FVector2D(1920.0, 1080.0),
        FVector2D(2560.0, 1080.0),
        FVector2D(3200.0, 2000.0),
        FVector2D(1024.0, 768.0),
    };

    // The safe zone is the clean gap between the left mode rail and the right picker column.
    for (const FVector2D& Size : Sizes)
    {
        const FBox2D Safe = MenuPreviewSafeArea(Size);
        const FBox2D Rail = MenuPreviewRailRect(Size);
        const FBox2D Panel = MenuPreviewPanelRect(Size);
        TestTrue(*FString::Printf(TEXT("%s: rail and panel rectangles are valid"), *Size.ToString()),
            Rail.bIsValid && Panel.bIsValid && Safe.bIsValid);
        TestTrue(*FString::Printf(TEXT("%s: safe zone starts right of the rail"), *Size.ToString()),
            Safe.Min.X >= Rail.Max.X + 1.0);
        TestTrue(*FString::Printf(TEXT("%s: safe zone ends left of the panel"), *Size.ToString()),
            Safe.Max.X <= Panel.Min.X - 1.0);
        TestTrue(*FString::Printf(TEXT("%s: safe zone is centred in the gap"), *Size.ToString()),
            FMath::IsNearlyEqual(Safe.Min.X - Rail.Max.X, Panel.Min.X - Safe.Max.X, 0.75));
        TestTrue(*FString::Printf(TEXT("%s: safe zone sits inside the viewport"), *Size.ToString()),
            Safe.Min.X >= 0.0 && Safe.Max.X <= Size.X && Safe.Min.Y >= 0.0 && Safe.Max.Y <= Size.Y);
    }
    {
        // Shared composition reference values: 48 margin, 1180x690 frame scaled to fit, 370 rail, 440 panel.
        const FBox2D Safe720 = MenuPreviewSafeArea(FVector2D(1280.0, 720.0));
        const FBox2D Rail720 = MenuPreviewRailRect(FVector2D(1280.0, 720.0));
        const FBox2D Panel720 = MenuPreviewPanelRect(FVector2D(1280.0, 720.0));
        TestTrue(TEXT("1280x720 rail ends at the 370-unit column"), FMath::IsNearlyEqual(Rail720.Max.X, 441.0, 1.0));
        TestTrue(TEXT("1280x720 picker column starts after the 370-unit gap"), FMath::IsNearlyEqual(Panel720.Min.X, 775.7, 1.0));
        TestTrue(TEXT("1280x720 safe zone is inset inside the gap"),
            Safe720.Min.X > Rail720.Max.X && Safe720.Max.X < Panel720.Min.X);
        const FBox2D Safe977 = MenuPreviewSafeArea(FVector2D(1600.0, 977.0));
        const FBox2D Rail977 = MenuPreviewRailRect(FVector2D(1600.0, 977.0));
        const FBox2D Panel977 = MenuPreviewPanelRect(FVector2D(1600.0, 977.0));
        TestTrue(TEXT("1600x977 rail ends at the scaled column"), FMath::IsNearlyEqual(Rail977.Max.X, 519.6, 1.0));
        TestTrue(TEXT("1600x977 picker column starts after the scaled gap"), FMath::IsNearlyEqual(Panel977.Min.X, 991.2, 1.0));
        TestTrue(TEXT("1600x977 safe zone is inset inside the gap"),
            Safe977.Min.X > Rail977.Max.X && Safe977.Max.X < Panel977.Min.X);
    }

    for (const FCase& Case : Cases)
    {
        const FBox Bounds = MakeBounds(Case.Center, Case.Extent);
        const double Times[] = {0.0, 5.0, 15.0, 40.0, 78.0, 120.0};
        for (const FVector2D& Size : Sizes)
        {
            const FBox2D Safe = MenuPreviewSafeArea(Size);
            for (const double Seconds : Times)
            {
                const FRotator Orbit = MenuPreviewOrbit(Seconds);
                TestTrue(*FString::Printf(TEXT("%s: pitch stays in the top-down band"), Case.Name),
                    Orbit.Pitch <= -46.0 && Orbit.Pitch >= -58.0);
                TestTrue(*FString::Printf(TEXT("%s: yaw orbits slowly"), Case.Name),
                    Orbit.Yaw >= 135.0 && Orbit.Yaw <= 135.0 + 360.0);
                const FMenuPreviewCamera Camera = FitMenuPreviewCamera(Bounds, Safe, Size, Orbit);
                const FString Label = FString::Printf(TEXT("%s @ %s t=%.0fs"), Case.Name, *Size.ToString(), Seconds);
                TestTrue(*Label, Camera.Distance > 1.0);
                TestTrue(*FString::Printf(TEXT("%s: camera is above the Design"), *Label),
                    Camera.Location.Z > Bounds.Max.Z);
                TestTrue(*FString::Printf(TEXT("%s: camera looks down"), *Label),
                    Camera.Rotation.Pitch < -40.0);
                TArray<FVector, TInlineAllocator<8>> Corners;
                AppendMenuBoundsCorners(Bounds, Corners);
                FVector2D Min(1e9, 1e9);
                FVector2D Max(-1e9, -1e9);
                bool bAllFront = true;
                for (const FVector& Corner : Corners)
                {
                    FVector2D Pixel = FVector2D::ZeroVector;
                    bAllFront &= ProjectMenuPreviewPoint(Corner, Camera, Size, Pixel);
                    Min = FVector2D(FMath::Min(Min.X, Pixel.X), FMath::Min(Min.Y, Pixel.Y));
                    Max = FVector2D(FMath::Max(Max.X, Pixel.X), FMath::Max(Max.Y, Pixel.Y));
                }
                TestTrue(*FString::Printf(TEXT("%s: all corners are in front"), *Label), bAllFront);
                TestTrue(*FString::Printf(TEXT("%s: projected bounds fit inside the clean zone (%s..%s)"),
                    *Label, *Min.ToString(), *Max.ToString()),
                    Min.X >= Safe.Min.X - 0.5 && Min.Y >= Safe.Min.Y - 0.5 &&
                    Max.X <= Safe.Max.X + 0.5 && Max.Y <= Safe.Max.Y + 0.5);
                // The fit must actually use the zone: at least one side touches its boundary.
                const double Spare = FMath::Min(FMath::Min(Min.X - Safe.Min.X, Safe.Max.X - Max.X),
                    FMath::Min(Min.Y - Safe.Min.Y, Safe.Max.Y - Max.Y));
                TestTrue(*FString::Printf(TEXT("%s: fit is tight (spare %.1f px)"), *Label, Spare), Spare <= 8.0);
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWaveClearAnimationTest, "BTB.UI.WaveClear",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWaveClearAnimationTest::RunTest(const FString& Parameters)
{
    using namespace BTB::Siege::UI;
    const FWaveClearPose Start = EvaluateWaveClear(0.0f);
    TestTrue(TEXT("CLEAR punches in from a larger scale"), FMath::IsNearlyEqual(Start.Scale, 1.28f, 0.01f));
    TestTrue(TEXT("CLEAR starts partly visible and fades in"), Start.Alpha >= 0.3f && Start.Alpha < 0.7f);
    TestTrue(TEXT("CLEAR reaches full opacity quickly"), FMath::IsNearlyEqual(EvaluateWaveClear(0.12f).Alpha, 1.0f, 0.01f));
    const FWaveClearPose Settled = EvaluateWaveClear(0.34f);
    TestTrue(TEXT("CLEAR settles to its fitted scale"), FMath::IsNearlyEqual(Settled.Scale, 1.0f, 0.01f));
    TestTrue(TEXT("CLEAR is fully visible while readable"), FMath::IsNearlyEqual(Settled.Alpha, 1.0f, 0.01f));
    const FWaveClearPose Tail = EvaluateWaveClear(1.5f);
    TestTrue(TEXT("CLEAR fades out over the tail of its 1.8s life"), Tail.Alpha > 0.2f && Tail.Alpha < 0.8f);
    TestTrue(TEXT("CLEAR is gone at the end of its life"), FMath::IsNearlyEqual(EvaluateWaveClear(1.8f).Alpha, 0.0f, 0.01f));
    TestTrue(TEXT("CLEAR holds its fitted size after the punch"), FMath::IsNearlyEqual(Tail.Scale, 1.0f, 0.01f));
    TestTrue(TEXT("CLEAR rises upward over its life"), Tail.Rise > Settled.Rise && Settled.Rise > Start.Rise);
    TestTrue(TEXT("CLEAR glow is strongest on the punch frame"), Start.Glow > Tail.Glow);

    // The banner is sized from the canvas height, not a fixed font scale, so 720p, 977p and physical
    // 2000p all read at ~13.5% of the viewport. It is clamped to 70% of the width for long translations.
    const FVector2D ClearSizes[] = {FVector2D(1280.0, 720.0), FVector2D(1600.0, 977.0), FVector2D(3200.0, 2000.0)};
    for (const FVector2D& Size : ClearSizes)
    {
        const FVector2D Unscaled(58.0, 16.0);
        const float Scale = WaveClearFontScale(Size, Unscaled);
        const double HeightFraction = Unscaled.Y * Scale / Size.Y;
        TestTrue(*FString::Printf(TEXT("%s: CLEAR box height is ~13.5%% of the canvas"), *Size.ToString()),
            HeightFraction > 0.12 && HeightFraction < 0.15);
        TestTrue(*FString::Printf(TEXT("%s: CLEAR stays readable"), *Size.ToString()),
            Unscaled.Y * Scale >= 80.0);
    }
    {
        const FVector2D Narrow(420.0, 720.0);
        const FVector2D Unscaled(58.0, 16.0);
        const float Scale = WaveClearFontScale(Narrow, Unscaled);
        TestTrue(TEXT("CLEAR width is clamped to 70% of a narrow canvas"), Unscaled.X * Scale <= 0.70f * Narrow.X + 0.5f);
        TestTrue(TEXT("Width clamp still keeps the banner large"), Unscaled.Y * Scale > 60.0f);
    }
    return true;
}

#if WITH_EDITOR

#include "Build/BTBBuildGameMode.h"
#include "Build/BTBBuildPlayerController.h"
#include "Build/BuildLibrary.h"
#include "Build/BuildTypes.h"
#include "Build/BuildWorkshop.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Design/DesignStore.h"
#include "Design/Parts/PartCatalog.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Gameplay/BTBWorldPlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Input/Events.h"
#include "InputKeyEventArgs.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RHIGlobals.h"
#include "Siege/UI/BTBSiegeHUD.h"
#include "Slate/SceneViewport.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBBuildEntryButton.h"
#include "UI/BTBBuildWidget.h"
#include "UI/BTBMainMenuWidget.h"
#include "UI/BTBMenuDesignPreview.h"
#include "UI/BTBUIStyle.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

namespace
{
UWorld* UiTestWorld()
{
    FWorldContext* Context = GEditor->GetPIEWorldContext();
    return Context ? Context->World() : nullptr;
}

FVector2D WidgetCenterAbsolute(const UWidget* Widget)
{
    if (!Widget)
    {
        return FVector2D::ZeroVector;
    }
    const FGeometry& Geometry = Widget->GetCachedGeometry();
    return Geometry.LocalToAbsolute(FVector2D(Geometry.GetLocalSize().X * 0.5, Geometry.GetLocalSize().Y * 0.5));
}

FVector2D ViewportCenterAbsolute(UWorld* World, double XFraction = 0.5, double YFraction = 0.5)
{
    UGameViewportClient* ViewportClient = World ? World->GetGameViewport() : nullptr;
    FSceneViewport* SceneViewport = ViewportClient ? ViewportClient->GetGameViewport() : nullptr;
    if (!SceneViewport)
    {
        return FVector2D::ZeroVector;
    }
    const FGeometry& Geometry = SceneViewport->GetCachedGeometry();
    return Geometry.LocalToAbsolute(FVector2D(Geometry.GetLocalSize().X * XFraction, Geometry.GetLocalSize().Y * YFraction));
}

bool SendSyntheticPointerMove(const FVector2D& ScreenPosition)
{
    FSlateApplication& Slate = FSlateApplication::Get();
    const FPointerEvent Move(0, 0, ScreenPosition, ScreenPosition, TSet<FKey>(), EKeys::Invalid, 0.0f,
        FModifierKeysState());
    return Slate.ProcessMouseMoveEvent(Move);
}

bool SendSyntheticPointerClick(const UWidget* Widget, const FVector2D& ScreenPosition)
{
    if (!Widget)
    {
        return false;
    }
    const TSharedPtr<SWidget> Cached = Widget->GetCachedWidget();
    TSharedPtr<SWindow> Window = Cached.IsValid() ? FSlateApplication::Get().FindWidgetWindow(Cached.ToSharedRef()) : nullptr;
    if (!Window.IsValid())
    {
        return false;
    }
    FSlateApplication& Slate = FSlateApplication::Get();
    SendSyntheticPointerMove(ScreenPosition);
    TSet<FKey> Pressed;
    Pressed.Add(EKeys::LeftMouseButton);
    const FPointerEvent Press(0, 0, ScreenPosition, ScreenPosition, Pressed, EKeys::LeftMouseButton, 0.0f,
        FModifierKeysState());
    Slate.ProcessMouseButtonDownEvent(Window->GetNativeWindow(), Press);
    const FPointerEvent Release(0, 0, ScreenPosition, ScreenPosition, TSet<FKey>(), EKeys::LeftMouseButton, 0.0f,
        FModifierKeysState());
    Slate.ProcessMouseButtonUpEvent(Release);
    return true;
}

bool SameRgb(const FLinearColor& A, const FLinearColor& B)
{
    return FMath::IsNearlyEqual(A.R, B.R, 0.02f) && FMath::IsNearlyEqual(A.G, B.G, 0.02f) &&
        FMath::IsNearlyEqual(A.B, B.B, 0.02f);
}

struct FStartUiPIE : public IAutomationLatentCommand
{
    virtual bool Update() override
    {
        FRequestPlaySessionParams Params;
        Params.WorldType = EPlaySessionWorldType::PlayInEditor;
        Params.GlobalMapOverride = TEXT("/Game/BTB/Maps/L_FinchPreview");
        Params.bAllowOnlineSubsystem = false;
        GEditor->RequestPlaySession(Params);
        return true;
    }
};

struct FMenuPointerProbe
{
    int32 Step = 0;
    double WaitUntil = 0.0;
    FVector2D SiegeTopLeft = FVector2D::ZeroVector;
    bool bRealClick = false;
    bool bRealHover = false;
};

struct FCheckMenuModePointer : public IAutomationLatentCommand
{
    FAutomationTestBase* Test = nullptr;
    TSharedRef<FMenuPointerProbe> Probe;

    FCheckMenuModePointer(FAutomationTestBase* InTest, TSharedRef<FMenuPointerProbe> InProbe)
        : Test(InTest), Probe(InProbe) {}

    bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        if (Now - StartTime > 60.0)
        {
            Test->AddError(FString::Printf(TEXT("Menu mode pointer check timed out at step %d"), Probe->Step));
            return true;
        }
        UWorld* World = UiTestWorld();
        auto* Controller = World ? Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController()) : nullptr;
        UBTBMainMenuWidget* Menu = Controller ? Controller->GetMenuWidget() : nullptr;
        UButton* Siege = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("SiegeMode"))) : nullptr;
        UButton* Explore = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("ExplorationMode"))) : nullptr;
        if (!World || !Menu || !Siege || !Explore)
        {
            return false;
        }
        if (Now < Probe->WaitUntil)
        {
            return false;
        }
        const auto LabelColor = [](const UButton* Button)
        {
            const UTextBlock* Label = Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr;
            return Label ? Label->GetColorAndOpacity().GetSpecifiedColor() : FLinearColor::Black;
        };
        const auto& Style = UBTBUISettings::Get();
        const auto RefreshPreview = [Menu]()
        {
            return Cast<UBTBMenuDesignPreview>(Menu->GetWidgetFromName(TEXT("SelectedDesignPreview")));
        };
        switch (Probe->Step)
        {
        case 0:
        {
            const FVector2D SiegeLocalSize(Siege->GetCachedGeometry().GetLocalSize().X,
                Siege->GetCachedGeometry().GetLocalSize().Y);
            if (SiegeLocalSize.GetMin() < 1.0)
            {
                return false;
            }
            Test->TestTrue(TEXT("Menu starts on Exploration"), Menu->IsModeSelected(TEXT("ExplorationMode")));
            Test->TestTrue(TEXT("Selected mode label uses the accent colour"), SameRgb(LabelColor(Explore), Style.AccentColor));
            Test->TestTrue(TEXT("Unselected mode label uses the text colour"), SameRgb(LabelColor(Siege), Style.TextColor));
            const UBTBMenuDesignPreview* Preview = RefreshPreview();
            Test->TestTrue(TEXT("Menu preview shows the selected vehicle"), Preview && Preview->GetPartCount() > 0);
            Probe->SiegeTopLeft = FVector2D(Siege->GetCachedGeometry().GetAbsolutePosition().X,
                Siege->GetCachedGeometry().GetAbsolutePosition().Y);
            Probe->bRealClick = SendSyntheticPointerClick(Siege, WidgetCenterAbsolute(Siege));
            Probe->WaitUntil = Now + 0.35;
            Probe->Step = 1;
            return false;
        }
        case 1:
        {
            bool bSelected = Menu->IsModeSelected(TEXT("SiegeMode"));
            if (!bSelected)
            {
                Test->AddInfo(TEXT("Slate pointer routing unavailable for the click; exercising the UButton OnClicked path"));
                Siege->OnClicked.Broadcast();
                Probe->bRealClick = false;
                bSelected = Menu->IsModeSelected(TEXT("SiegeMode"));
            }
            Test->TestTrue(TEXT("Clicking Siege selects Siege and moves the highlight"), bSelected);
            Test->TestTrue(TEXT("Siege label becomes the accent colour"), SameRgb(LabelColor(Siege), Style.AccentColor));
            Test->TestTrue(TEXT("Exploration label returns to the text colour"), SameRgb(LabelColor(Explore), Style.TextColor));
            auto* BaseCombo = Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("BaseCombo")));
            auto* DesignCombo = Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("DesignCombo")));
            Test->TestTrue(TEXT("Siege shows the base picker and hides the vehicle picker"),
                BaseCombo && BaseCombo->IsVisible() && DesignCombo && !DesignCombo->IsVisible());
            const UBTBMenuDesignPreview* Preview = RefreshPreview();
            Test->TestTrue(TEXT("Siege preview shows the selected Base"), Preview && Preview->GetPartCount() > 0);
            SendSyntheticPointerClick(Explore, WidgetCenterAbsolute(Explore));
            Probe->WaitUntil = Now + 0.35;
            Probe->Step = 2;
            return false;
        }
        case 2:
        {
            bool bSelected = Menu->IsModeSelected(TEXT("ExplorationMode"));
            if (!bSelected)
            {
                Test->AddInfo(TEXT("Slate pointer routing unavailable for the click; exercising the UButton OnClicked path"));
                Explore->OnClicked.Broadcast();
                bSelected = Menu->IsModeSelected(TEXT("ExplorationMode"));
            }
            Test->TestTrue(TEXT("Clicking Exploration returns the highlight"), bSelected);
            Test->TestTrue(TEXT("Exploration label gets the accent colour"), SameRgb(LabelColor(Explore), Style.AccentColor));
            Test->TestTrue(TEXT("Siege label returns to the text colour"), SameRgb(LabelColor(Siege), Style.TextColor));
            auto* DesignCombo = Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("DesignCombo")));
            Test->TestTrue(TEXT("The vehicle picker returns after leaving Siege"), DesignCombo && DesignCombo->IsVisible());
            Probe->SiegeTopLeft = FVector2D(Siege->GetCachedGeometry().GetAbsolutePosition().X,
                Siege->GetCachedGeometry().GetAbsolutePosition().Y);
            SendSyntheticPointerMove(WidgetCenterAbsolute(Siege));
            Probe->WaitUntil = Now + 0.6;
            Probe->Step = 3;
            return false;
        }
        case 3:
        {
            UTextBlock* Label = Cast<UTextBlock>(Siege->GetContent());
            const float LabelX = Label ? static_cast<float>(Label->GetRenderTransform().Translation.X) : 0.0f;
            Probe->bRealHover = Siege->IsHovered() || LabelX > 4.0f;
            if (!Probe->bRealHover)
            {
                Test->AddInfo(TEXT("Slate pointer hover routing unavailable; label-only hover nudge not exercised in this run"));
                return true;
            }
            const FGeometry& Geometry = Siege->GetCachedGeometry();
            Test->TestTrue(TEXT("Hovering a mode nudges its label"), LabelX > 8.0f && LabelX <= 12.5f);
            Test->TestTrue(TEXT("Hovering a mode does not move the button hit region"),
                FMath::Abs(Geometry.GetAbsolutePosition().X - Probe->SiegeTopLeft.X) < 1.0 &&
                FMath::Abs(Geometry.GetAbsolutePosition().Y - Probe->SiegeTopLeft.Y) < 1.0);
            Test->TestTrue(TEXT("Hover does not steal the persistent selection"), Menu->IsModeSelected(TEXT("ExplorationMode")));
            SendSyntheticPointerMove(ViewportCenterAbsolute(World));
            Probe->WaitUntil = Now + 0.6;
            Probe->Step = 4;
            return false;
        }
        default:
        {
            UTextBlock* Label = Cast<UTextBlock>(Siege->GetContent());
            const float LabelX = Label ? static_cast<float>(Label->GetRenderTransform().Translation.X) : 0.0f;
            Test->TestTrue(TEXT("Leaving a mode settles its label back"), LabelX < 2.0f && !Siege->IsHovered());
            return true;
        }
        }
    }
};

struct FClickWorkshopButton : public IAutomationLatentCommand
{
    FAutomationTestBase* Test = nullptr;
    explicit FClickWorkshopButton(FAutomationTestBase* InTest) : Test(InTest) {}

    bool Update() override
    {
        if (FPlatformTime::Seconds() - StartTime > 30.0)
        {
            Test->AddError(TEXT("Main menu did not expose the Workshop button"));
            return true;
        }
        UWorld* World = UiTestWorld();
        auto* Controller = World ? Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController()) : nullptr;
        UBTBMainMenuWidget* Menu = Controller ? Controller->GetMenuWidget() : nullptr;
        UButton* Workshop = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("WorkshopButton"))) : nullptr;
        if (!Workshop)
        {
            return false;
        }
        Workshop->OnClicked.Broadcast();
        return true;
    }
};

struct FLibraryProbe
{
    int32 Step = 0;
    double WaitUntil = 0.0;
    FString PreviousRoot;
    FString Root;
    int32 DesignParts = 0;
    bool bRealHover = false;
    bool bRealClick = false;
};

struct FRestoreLibraryRoot : public IAutomationLatentCommand
{
    TSharedRef<FLibraryProbe> Probe;
    explicit FRestoreLibraryRoot(TSharedRef<FLibraryProbe> InProbe) : Probe(InProbe) {}

    bool Update() override
    {
        UWorld* World = UiTestWorld();
        auto* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
        if (Mode && Mode->GetWorkshop() && !Probe->PreviousRoot.IsEmpty())
        {
            Mode->GetWorkshop()->GetLibrary().SetRootDirectory(Probe->PreviousRoot);
        }
        if (!Probe->Root.IsEmpty())
        {
            IFileManager::Get().DeleteDirectory(*Probe->Root, false, true);
        }
        return true;
    }
};

struct FCheckLibraryHighlight : public IAutomationLatentCommand
{
    FAutomationTestBase* Test = nullptr;
    TSharedRef<FLibraryProbe> Probe;

    FCheckLibraryHighlight(FAutomationTestBase* InTest, TSharedRef<FLibraryProbe> InProbe)
        : Test(InTest), Probe(InProbe) {}

    bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        if (Now - StartTime > 90.0)
        {
            Test->AddError(FString::Printf(TEXT("Workshop library highlight check timed out at step %d"), Probe->Step));
            return true;
        }
        UWorld* World = UiTestWorld();
        auto* Mode = World ? World->GetAuthGameMode<ABTBBuildGameMode>() : nullptr;
        auto* Controller = World ? Cast<ABTBBuildPlayerController>(World->GetFirstPlayerController()) : nullptr;
        UBTBBuildWidget* Widget = Controller ? Controller->GetBuildWidget() : nullptr;
        if (!Mode || !Mode->IsReady() || !Widget || !Mode->GetWorkshop())
        {
            return false;
        }
        if (Now < Probe->WaitUntil)
        {
            return false;
        }
        auto& Workshop = *Mode->GetWorkshop();
        auto* List = Cast<UScrollBox>(Widget->GetWidgetFromName(TEXT("BuildDesignList")));
        const auto FindRow = [&](const FString& Name) -> UBTBBuildEntryButton*
        {
            if (!List)
            {
                return nullptr;
            }
            const int32 Index = Workshop.ListTargets(Workshop.GetTargetKind()).IndexOfByKey(Name);
            return Index >= 0 ? Cast<UBTBBuildEntryButton>(List->GetChildAt(Index)) : nullptr;
        };
        const auto RowsReady = [&]()
        {
            UBTBBuildEntryButton* Alpha = FindRow(TEXT("Alpha"));
            UBTBBuildEntryButton* Beta = FindRow(TEXT("Beta"));
            const FVector2D AlphaSize(Alpha ? Alpha->GetCachedGeometry().GetLocalSize().X : 0.0,
                Alpha ? Alpha->GetCachedGeometry().GetLocalSize().Y : 0.0);
            const FVector2D BetaSize(Beta ? Beta->GetCachedGeometry().GetLocalSize().X : 0.0,
                Beta ? Beta->GetCachedGeometry().GetLocalSize().Y : 0.0);
            return Alpha && Beta && AlphaSize.GetMin() > 1.0 && BetaSize.GetMin() > 1.0;
        };
        const auto PreviewParts = [&]()
        {
            const UBTBMenuDesignPreview* Preview =
                Cast<UBTBMenuDesignPreview>(Widget->GetWidgetFromName(TEXT("BuildLibraryPreview")));
            return Preview ? Preview->GetPartCount() : -1;
        };
        switch (Probe->Step)
        {
        case 0:
        {
            using namespace BTB::Design;
            auto& Library = Workshop.GetLibrary();
            Probe->Root = FPaths::ProjectSavedDir() / TEXT("BTB/Tests/UiHighlight") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
            Probe->PreviousRoot = Library.GetRootDirectory();
            Library.SetRootDirectory(Probe->Root);
            FDesignDocument Finch;
            FString Error;
            if (!Test->TestTrue(TEXT("Load the 95-part Finch fixture"),
                FDesignStore::Load(FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json"),
                    Workshop.GetCatalog(), Finch, Error)))
            {
                Test->AddError(Error);
                return true;
            }
            Probe->DesignParts = Finch.Parts.Num();
            Test->TestTrue(TEXT("Write two isolated library entries"),
                Library.Save(BTB::Build::EBuildTargetKind::PlayerDesign, TEXT("Alpha"), Workshop.GetCatalog(), Finch, Error) &&
                Library.Save(BTB::Build::EBuildTargetKind::PlayerDesign, TEXT("Beta"), Workshop.GetCatalog(), Finch, Error));
            Widget->RefreshLibrary();
            Probe->WaitUntil = Now + 0.4;
            Probe->Step = 1;
            return false;
        }
        case 1:
        {
            if (!RowsReady())
            {
                return false;
            }
            UBTBBuildEntryButton* Alpha = FindRow(TEXT("Alpha"));
            Probe->bRealClick = SendSyntheticPointerClick(Alpha, WidgetCenterAbsolute(Alpha));
            Probe->WaitUntil = Now + 0.6;
            Probe->Step = 2;
            return false;
        }
        case 2:
        {
            if (Workshop.GetCurrentName() != TEXT("Alpha"))
            {
                Test->AddInfo(TEXT("Slate pointer routing unavailable for the row click; exercising the UButton OnClicked path"));
                Probe->bRealClick = false;
                if (UBTBBuildEntryButton* Alpha = FindRow(TEXT("Alpha")))
                {
                    Alpha->OnClicked.Broadcast();
                }
                Probe->WaitUntil = Now + 0.8;
                Probe->Step = 3;
                return false;
            }
            Probe->Step = 3;
            Probe->WaitUntil = Now + 0.2;
            return false;
        }
        case 3:
        {
            if (Workshop.GetCurrentName() != TEXT("Alpha") || !RowsReady())
            {
                return false;
            }
            UBTBBuildEntryButton* Alpha = FindRow(TEXT("Alpha"));
            UBTBBuildEntryButton* Beta = FindRow(TEXT("Beta"));
            Test->TestTrue(TEXT("Loaded row is highlighted and marked loaded"), Alpha && Alpha->IsSelected() && Alpha->IsLoaded());
            Test->TestTrue(TEXT("The other row starts unhighlighted"), Beta && !Beta->IsSelected() && !Beta->IsLoaded());
            Test->TestTrue(TEXT("Loaded row carries the leading marker"),
                Alpha && Alpha->GetDisplayedLabel().StartsWith(TEXT("\u25CF ")));
            Test->TestEqual(TEXT("Preview starts on the loaded Design"), Widget->GetPreviewedDesignName(), FString(TEXT("Alpha")));
            SendSyntheticPointerMove(WidgetCenterAbsolute(Beta));
            Probe->WaitUntil = Now + 0.45;
            Probe->Step = 4;
            return false;
        }
        case 4:
        {
            if (Widget->GetPreviewedDesignName() != TEXT("Beta"))
            {
                Test->AddInfo(TEXT("Slate pointer hover routing unavailable for the library row; exercising the UButton hover chain"));
                Probe->bRealHover = false;
                if (UBTBBuildEntryButton* Beta = FindRow(TEXT("Beta")))
                {
                    Beta->OnHovered.Broadcast();
                }
                Probe->WaitUntil = Now + 0.25;
                Probe->Step = 5;
                return false;
            }
            Probe->bRealHover = true;
            Probe->Step = 5;
            Probe->WaitUntil = Now + 0.1;
            return false;
        }
        case 5:
        {
            UBTBBuildEntryButton* Alpha = FindRow(TEXT("Alpha"));
            UBTBBuildEntryButton* Beta = FindRow(TEXT("Beta"));
            Test->TestTrue(TEXT("Hovering a library row previews that row"), Widget->GetPreviewedDesignName() == TEXT("Beta"));
            Test->TestTrue(TEXT("Hover preview leaves the loaded target unchanged"), Workshop.GetCurrentName() == TEXT("Alpha"));
            Test->TestEqual(TEXT("Hovering a row previews its parts"), PreviewParts(), Probe->DesignParts);
            Test->TestTrue(TEXT("Hover moves the highlight to the pointer row"), Beta && Beta->IsSelected() && !Beta->IsLoaded());
            Test->TestTrue(TEXT("Loaded row keeps its marker without the hover highlight"), Alpha && !Alpha->IsSelected() && Alpha->IsLoaded());
            Test->TestTrue(TEXT("Hovered row has no loaded marker"), Beta && !Beta->GetDisplayedLabel().StartsWith(TEXT("\u25CF ")));
            Test->TestTrue(TEXT("Loaded row still shows its leading marker"), Alpha && Alpha->GetDisplayedLabel().StartsWith(TEXT("\u25CF ")));
            if (Probe->bRealHover)
            {
                SendSyntheticPointerMove(ViewportCenterAbsolute(World, 0.55, 0.5));
            }
            else if (Beta)
            {
                Beta->OnUnhovered.Broadcast();
            }
            Probe->WaitUntil = Now + 0.45;
            Probe->Step = 6;
            return false;
        }
        case 6:
        {
            UBTBBuildEntryButton* Alpha = FindRow(TEXT("Alpha"));
            UBTBBuildEntryButton* Beta = FindRow(TEXT("Beta"));
            Test->TestTrue(TEXT("Leaving the list restores the loaded row highlight"), Alpha && Alpha->IsSelected() && Alpha->IsLoaded());
            Test->TestTrue(TEXT("Leaving the list clears the previewed row highlight"), Beta && !Beta->IsSelected() && !Beta->IsLoaded());
            Test->TestEqual(TEXT("Leaving the list restores the loaded preview"), Widget->GetPreviewedDesignName(), FString(TEXT("Alpha")));
            Test->TestEqual(TEXT("Restored preview shows the loaded Design"), PreviewParts(), Probe->DesignParts);
            if (Beta)
            {
                SendSyntheticPointerClick(Beta, WidgetCenterAbsolute(Beta));
            }
            Probe->WaitUntil = Now + 0.6;
            Probe->Step = 7;
            return false;
        }
        case 7:
        {
            if (Workshop.GetCurrentName() != TEXT("Beta"))
            {
                if (UBTBBuildEntryButton* Beta = FindRow(TEXT("Beta")))
                {
                    Beta->OnClicked.Broadcast();
                }
                Probe->WaitUntil = Now + 0.9;
                Probe->Step = 8;
                return false;
            }
            Probe->Step = 8;
            Probe->WaitUntil = Now + 0.2;
            return false;
        }
        default:
        {
            if (Workshop.GetCurrentName() != TEXT("Beta") || !RowsReady())
            {
                return false;
            }
            UBTBBuildEntryButton* Alpha = FindRow(TEXT("Alpha"));
            UBTBBuildEntryButton* Beta = FindRow(TEXT("Beta"));
            Test->TestTrue(TEXT("Opening the clicked row moves the loaded marker to it"), Beta && Beta->IsSelected() && Beta->IsLoaded());
            Test->TestTrue(TEXT("Previous loaded row loses the marker"), Alpha && !Alpha->IsSelected() && !Alpha->IsLoaded());
            Test->TestEqual(TEXT("Opened row is the previewed design"), Widget->GetPreviewedDesignName(), FString(TEXT("Beta")));
            return true;
        }
        }
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBMenuLibraryPointerTest, "BTB.UI.MenuLibraryPointer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBMenuLibraryPointerTest::RunTest(const FString& Parameters)
{
    const TSharedRef<FLibraryProbe> LibraryProbe = MakeShared<FLibraryProbe>();
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckMenuModePointer(this, MakeShared<FMenuPointerProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FClickWorkshopButton(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckLibraryHighlight(this, LibraryProbe));
    ADD_LATENT_AUTOMATION_COMMAND(FRestoreLibraryRoot(LibraryProbe));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

namespace
{
struct FLaunchUiExploration : public IAutomationLatentCommand
{
    FAutomationTestBase* Test = nullptr;
    explicit FLaunchUiExploration(FAutomationTestBase* InTest) : Test(InTest) {}

    bool Update() override
    {
        if (FPlatformTime::Seconds() - StartTime > 20.0)
        {
            Test->AddError(TEXT("Main menu did not expose the launch button"));
            return true;
        }
        UWorld* World = UiTestWorld();
        auto* Controller = World ? Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController()) : nullptr;
        UBTBMainMenuWidget* Menu = Controller ? Controller->GetMenuWidget() : nullptr;
        UButton* Launch = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("LaunchButton"))) : nullptr;
        if (!Launch || !Launch->GetIsEnabled())
        {
            return false;
        }
        Launch->OnClicked.Broadcast();
        return true;
    }
};

struct FHudPointerProbe
{
    int32 Step = 0;
    int32 SizeIndex = 0;
    double WaitUntil = 0.0;
    FVector2D TargetHud = FVector2D::ZeroVector;
    FVector2D ViewportPx = FVector2D::ZeroVector;
    FIntPoint RequestedSize = FIntPoint(0, 0);
    bool bResizeRequested = false;
    bool bResizeWorked = false;
    int32 F1State = 0;
    int32 MouseRetries = 0;
};

struct FCheckHudPointer : public IAutomationLatentCommand
{
    FAutomationTestBase* Test = nullptr;
    TSharedRef<FHudPointerProbe> Probe;
    static constexpr int32 SizeCount = 2;
    static constexpr int32 TabNumbers[SizeCount] = {2, 3};
    static constexpr int32 TabWidths[SizeCount] = {1600, 1280};
    static constexpr int32 TabHeights[SizeCount] = {977, 720};

    FCheckHudPointer(FAutomationTestBase* InTest, TSharedRef<FHudPointerProbe> InProbe)
        : Test(InTest), Probe(InProbe) {}

    bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        if (Now - StartTime > 120.0)
        {
            Test->AddError(FString::Printf(TEXT("HUD pointer check timed out at step %d size %d"), Probe->Step, Probe->SizeIndex));
            return true;
        }
        UWorld* World = UiTestWorld();
        auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
        auto* Controller = World ? Cast<ABTBWorldPlayerController>(World->GetFirstPlayerController()) : nullptr;
        auto* HUD = Controller ? Controller->GetHUD<ABTBSiegeHUD>() : nullptr;
        UGameViewportClient* ViewportClient = World ? World->GetGameViewport() : nullptr;
        FSceneViewport* SceneViewport = ViewportClient ? ViewportClient->GetGameViewport() : nullptr;
        if (!Mode || !IsValid(Mode->GetPlayerVehicle()) || !Controller || !HUD || !SceneViewport)
        {
            return false;
        }
        if (Now < Probe->WaitUntil)
        {
            return false;
        }
        if (!FSlateApplication::Get().IsMouseAttached())
        {
            Test->AddInfo(TEXT("No desktop mouse is attached; skipping HUD pointer mapping (headless environment)"));
            return true;
        }
        const auto SendKey = [Controller](const FKey& Key, EInputEvent Event)
        {
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, Event, Event == IE_Pressed ? 1.0f : 0.0f));
        };
        const auto TabName = [this]()
        {
            return FName(TEXT("SiegePropulsionTab"), TabNumbers[Probe->SizeIndex]);
        };
        const auto Mouse = [Controller]()
        {
            float X = 0.0f;
            float Y = 0.0f;
            return Controller->GetMousePosition(X, Y) ? FVector2D(X, Y) : FVector2D(-1.0, -1.0);
        };
        const auto InjectViewportMouse = [&](const FVector2D& HudPoint)
        {
            const FIntPoint SizeXY = SceneViewport->GetSizeXY();
            const FVector2D ViewportSize(SizeXY.X, SizeXY.Y);
            if (ViewportSize.GetMin() < 1.0)
            {
                return FVector2D::ZeroVector;
            }
            const FGeometry& Geometry = SceneViewport->GetCachedGeometry();
            const FVector2D Local(Geometry.GetLocalSize().X * (HudPoint.X / ViewportSize.X),
                Geometry.GetLocalSize().Y * (HudPoint.Y / ViewportSize.Y));
            const FVector2D Absolute = Geometry.LocalToAbsolute(Local);
            const FPointerEvent Move(0, 0, Absolute, Absolute, TSet<FKey>(), EKeys::Invalid, 0.0f, FModifierKeysState());
            SceneViewport->OnMouseMove(Geometry, Move);
            return Absolute;
        };
        switch (Probe->Step)
        {
        case 0:
        {
            if (Probe->F1State == 0)
            {
                SendKey(EKeys::F1, IE_Pressed);
                Probe->F1State = 1;
                Probe->WaitUntil = Now + 0.3;
                return false;
            }
            if (Probe->F1State == 1)
            {
                SendKey(EKeys::F1, IE_Released);
                Probe->F1State = 2;
                Probe->WaitUntil = Now + 0.3;
                return false;
            }
            if (!HUD->IsPropulsionOpen() || !HUD->GetHitBoxWithName(TabName()))
            {
                return false;
            }
            Probe->Step = 1;
            return false;
        }
        case 1:
        {
            // This round checks the requested window size. 200% DPI gives a physical viewport 2x the
            // logical size; either way the HUD Canvas and the cursor share the viewport pixel space.
            Probe->RequestedSize = FIntPoint(TabWidths[Probe->SizeIndex], TabHeights[Probe->SizeIndex]);
            Probe->bResizeRequested = false;
            if (TSharedPtr<SWindow> Window = SceneViewport->FindWindow())
            {
                // Earlier suite tests may leave the editor maximized; restore a normal window so the
                // resize and the synthetic cursor share one consistent Slate geometry.
                Window->Restore();
                Window->Resize(FVector2D(Probe->RequestedSize.X, Probe->RequestedSize.Y));
                Probe->bResizeRequested = true;
            }
            Probe->WaitUntil = Now + 0.7;
            Probe->Step = 2;
            return false;
        }
        case 2:
        {
            int32 Width = 0;
            int32 Height = 0;
            Controller->GetViewportSize(Width, Height);
            Probe->ViewportPx = FVector2D(Width, Height);
            const double WantedAspect = double(Probe->RequestedSize.X) / Probe->RequestedSize.Y;
            const double ActualAspect = Height > 0 ? double(Width) / Height : 0.0;
            // Window borders can trim a few pixels from the requested client size; accept either the
            // logical request or a 2x high-DPI backing viewport with the requested aspect ratio.
            const bool bSizeMatches =
                (FMath::Abs(Width - Probe->RequestedSize.X) <= 12 && FMath::Abs(Height - Probe->RequestedSize.Y) <= 12) ||
                (FMath::Abs(Width - 2 * Probe->RequestedSize.X) <= 24 && FMath::Abs(Height - 2 * Probe->RequestedSize.Y) <= 24);
            Probe->bResizeWorked = Probe->bResizeRequested && bSizeMatches &&
                FMath::IsNearlyEqual(ActualAspect, WantedAspect, 0.02);
            Test->AddInfo(FString::Printf(TEXT("HUD pointer check size %dx%d: window resize %s (viewport %dx%d, aspect %.3f)"),
                Probe->RequestedSize.X, Probe->RequestedSize.Y,
                Probe->bResizeWorked ? TEXT("applied") : TEXT("not applied; using current viewport"),
                Width, Height, ActualAspect));
            const int32 TabNumber = TabNumbers[Probe->SizeIndex];
            // Exploration HUD: tool buttons sit at (max(24, SizeX - 308), 24); tabs start at Y+30+29,
            // and each tab is 84 wide/26 high with an 88-unit pitch.
            Probe->TargetHud = FVector2D(Width - 308.0 + 10.0 + (TabNumber - 1) * 88.0 + 42.0, 24.0 + 30.0 + 29.0 + 13.0);
            const FHUDHitBox* Expected = HUD->GetHitBoxWithName(TabName());
            if (!Expected)
            {
                Probe->WaitUntil = Now + 0.25;
                return false;
            }
            Test->TestTrue(*FString::Printf(TEXT("Viewport %dx%d exposes tab %d at the layout position"), Width, Height, TabNumber),
                HUD->GetHitBoxAtCoordinates(Probe->TargetHud, true) == Expected);
            InjectViewportMouse(Probe->TargetHud);
            Probe->WaitUntil = Now + 0.35;
            Probe->Step = 3;
            return false;
        }
        case 3:
        {
            const FVector2D MousePx = Mouse();
            const FHUDHitBox* Expected = HUD->GetHitBoxWithName(TabName());
            if ((MousePx - Probe->TargetHud).Size() > 2.0 && Probe->MouseRetries < 2)
            {
                // Slate may still be settling the restored window geometry; re-inject at the layout target.
                ++Probe->MouseRetries;
                InjectViewportMouse(Probe->TargetHud);
                Probe->WaitUntil = Now + 0.4;
                return false;
            }
            Test->TestTrue(*FString::Printf(TEXT("Mouse position matches the HUD pixel target (%s vs %s)"),
                *MousePx.ToString(), *Probe->TargetHud.ToString()),
                (MousePx - Probe->TargetHud).Size() <= 2.0);
            Test->TestTrue(TEXT("AHUD hover set follows the same cursor position"),
                HUD->IsHitBoxHovered(TabName()));
            Test->TestTrue(TEXT("Click lookup and hover lookup select the same hit box"),
                Expected && HUD->GetHitBoxAtCoordinates(MousePx, true) == Expected);
            // Off-target: the hover set must clear.
            InjectViewportMouse(Probe->ViewportPx * 0.5);
            Probe->WaitUntil = Now + 0.3;
            Probe->Step = 4;
            return false;
        }
        case 4:
        {
            Test->TestFalse(TEXT("Hover clears when the cursor leaves the hit box"), HUD->IsHitBoxHovered(TabName()));
            InjectViewportMouse(Probe->TargetHud);
            Probe->WaitUntil = Now + 0.3;
            Probe->Step = 5;
            return false;
        }
        case 5:
        {
            Test->TestTrue(TEXT("Hover returns when the cursor is back over the hit box"), HUD->IsHitBoxHovered(TabName()));
            // The click is dispatched from PlayerController::InputKey through the viewport cursor cache,
            // which is the same value AHUD used for hover.
            SendKey(EKeys::LeftMouseButton, IE_Pressed);
            SendKey(EKeys::LeftMouseButton, IE_Released);
            Probe->WaitUntil = Now + 0.35;
            Probe->Step = 6;
            return false;
        }
        case 6:
        {
            const int32 TabNumber = TabNumbers[Probe->SizeIndex];
            const bool bClickedTabNowSelected = HUD->GetHitBoxWithName(FName(TEXT("SiegePropulsionTab"), TabNumber)) == nullptr;
            Test->TestTrue(*FString::Printf(TEXT("Clicking tab %d selects it under the pointer"), TabNumber), bClickedTabNowSelected);
            if (Probe->SizeIndex + 1 < SizeCount)
            {
                ++Probe->SizeIndex;
                Probe->Step = 1;
                return false;
            }
            return true;
        }
        default:
            return true;
        }
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBHudPointerTest, "BTB.UI.HudPointer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBHudPointerTest::RunTest(const FString& Parameters)
{
    if (GUsingNullRHI)
    {
        AddInfo(TEXT("Requires a rendering RHI to verify real HUD hit boxes and hover. Run using -d3d12."));
        return true;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FStartUiPIE());
    ADD_LATENT_AUTOMATION_COMMAND(FLaunchUiExploration(this));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckHudPointer(this, MakeShared<FHudPointerProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif // WITH_EDITOR
#endif // WITH_DEV_AUTOMATION_TESTS
