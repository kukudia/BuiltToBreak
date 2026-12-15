// Exercises an actual Siege return whose straight-line cruise is blocked by a tall tower and whose
// approach column is covered by a near-hangar overhang. The defender must climb, detour, descend
// and dock under powered guidance rather than stalling out or using the fixture dock assist.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gameplay/BTBPlayablePlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Misc/AutomationTest.h"
#include "Siege/BTBSiegeStage.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "Tests/AutomationEditorCommon.h"
#include "UI/BTBMainMenuWidget.h"

namespace
{
constexpr double OverhangBottomAboveApproachCm = 1200.0;

struct FRecoveryAvoidanceProbe
{
    int32 Step = 0;
    int32 Slot = INDEX_NONE;
    FVector Start = FVector::ZeroVector;
    FVector Approach = FVector::ZeroVector;
    FVector Outward = FVector::ZeroVector;
    double BlockerTopCm = 0.0;
    double OverhangTopCm = 0.0;
    TWeakObjectPtr<AActor> TallBlocker;
    TWeakObjectPtr<AActor> Overhang;
    TArray<FVector> ObservedRoute;
    double ObservedCruiseZ = 0.0;
    int32 PlanCountAtReturn = 0;
    double StepEnteredAt = 0.0;
    bool bStartClear = false;
    bool bChecked = false;
};

FString SelectOption(UComboBoxString& Combo, const TArray<FString>& Preferred)
{
    if (Combo.GetOptionCount() <= 0)
    {
        return FString();
    }
    for (const FString& Needle : Preferred)
    {
        for (int32 Index = 0; Index < Combo.GetOptionCount(); ++Index)
        {
            const FString Option = Combo.GetOptionAtIndex(Index);
            if (Option.Contains(Needle))
            {
                return Option;
            }
        }
    }
    return Combo.GetOptionAtIndex(0);
}

AActor* SpawnBlockingBox(UWorld& World, const FVector& Center, const FVector& HalfExtents, const FString& Name)
{
    AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), Center, FRotator::ZeroRotator);
    if (!Actor)
    {
        return nullptr;
    }
    UBoxComponent* Box = NewObject<UBoxComponent>(Actor, *Name);
    Actor->SetRootComponent(Box);
    Box->InitBoxExtent(HalfExtents);
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->SetGenerateOverlapEvents(false);
    Box->RegisterComponent();
    Box->SetWorldLocation(Center);
    return Actor;
}

bool IsHullBoxClear(const UWorld& World, const FVector& Location, const AActor* Ignore)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBRecoveryAvoidanceStart), false, Ignore);
    // Conservative hull footprint so the teleported ship never starts inside base geometry.
    return !World.OverlapBlockingTestByProfile(Location, FQuat::Identity, TEXT("PhysicsActor"),
        FCollisionShape::MakeBox(FVector(900.0, 900.0, 550.0)), Query);
}

bool ChooseStartLocation(const UWorld& World, const ABTBVehicle& Defender, const FVector& StageOrigin,
    const FVector& Approach, const FVector& Outward, FVector& OutStart)
{
    const FVector2D FromOrigin(Approach.X - StageOrigin.X, Approach.Y - StageOrigin.Y);
    const double BaseDistance = FromOrigin.Size();
    if (BaseDistance <= 1.0)
    {
        return false;
    }
    const FVector Opposite2D(-FromOrigin.X / BaseDistance, -FromOrigin.Y / BaseDistance, 0.0);
    const FVector Outward2D(Outward.X, Outward.Y, 0.0);
    // First try the far side of the base so the route has to cross the defended structure; if that
    // is not clear, fall back to open air beyond the approach. The reflection of the approach across
    // the base centre sits just outside the far perimeter, so the route crosses the whole base and
    // the symmetric path blocker sits on the straight line.
    constexpr double FarSideScale = 1.0;
    for (const double Extra : {0.0, 3000.0, 6000.0})
    {
        for (const double Height : {1400.0, 2400.0, 3400.0})
        {
            const FVector Candidate(StageOrigin.X + Opposite2D.X * (FarSideScale * BaseDistance + Extra),
                StageOrigin.Y + Opposite2D.Y * (FarSideScale * BaseDistance + Extra), Approach.Z + Height);
            if (IsHullBoxClear(World, Candidate, &Defender))
            {
                OutStart = Candidate;
                return true;
            }
        }
    }
    for (const double Out : {6000.0, 9000.0, 12000.0})
    {
        for (const double Height : {1400.0, 2400.0, 3400.0})
        {
            const FVector Candidate(Approach.X + Outward2D.X * Out, Approach.Y + Outward2D.Y * Out,
                Approach.Z + Height);
            if (IsHullBoxClear(World, Candidate, &Defender))
            {
                OutStart = Candidate;
                return true;
            }
        }
    }
    return false;
}

bool FinishRecoveryCheck(FAutomationTestBase& Test, const ABTBSiegeStage& Stage, FRecoveryAvoidanceProbe& Probe)
{
    if (Probe.bChecked)
    {
        return true;
    }
    Probe.bChecked = true;
    const TArray<FString>& Milestones = Stage.GetMilestones();
    const auto HasMilestone = [&Milestones](const TCHAR* Needle)
    {
        return Milestones.ContainsByPredicate([Needle](const FString& Line) { return Line.Contains(Needle); });
    };
    Test.TestFalse(TEXT("The returning defender was not scrapped by the stall clock"),
        HasMilestone(TEXT("Recovery stalled")));
    Test.TestFalse(TEXT("The returning defender was not aborted by navigation timeout"),
        HasMilestone(TEXT("aborted in")));
    Test.TestFalse(TEXT("The fixture dock assist did not carry the return"),
        HasMilestone(TEXT("via recovery assist")));
    Test.TestFalse(TEXT("The returning defender was not retired beyond the island"),
        HasMilestone(TEXT("fell beyond the island")));
    Test.TestTrue(TEXT("The returning defender docked at its own berth"),
        Stage.GetDeployedCount() == 1 && Stage.GetDockedCount() == Stage.GetDeployedCount());
    Test.TestTrue(TEXT("The return settled exactly once"), Stage.GetReturnSettlements() == 1);
    Test.TestTrue(TEXT("The swept route planner produced the return route"), Probe.PlanCountAtReturn >= 1);

    double MaxWaypointZ = -1.0e9;
    bool bThereIsAGate = false;
    for (const FVector& Point : Probe.ObservedRoute)
    {
        MaxWaypointZ = FMath::Max(MaxWaypointZ, Point.Z);
        if (Point.Z < Probe.Approach.Z + 1500.0 && FVector::Dist2D(Point, Probe.Approach) > 600.0 &&
            FVector::Dist(Point, Probe.Approach) < 8000.0)
        {
            bThereIsAGate = true;
        }
    }
    Test.TestTrue(TEXT("The return route contains a cruise leg and an approach descent"),
        Probe.ObservedRoute.Num() >= 3);
    Test.TestTrue(TEXT("The last route waypoint is the bay approach point"),
        Probe.ObservedRoute.Num() > 0 && Probe.ObservedRoute.Last().Equals(Probe.Approach, 5.0));
    Test.TestTrue(TEXT("The cruise climbed above the blocker that sat on the straight-line path"),
        Probe.BlockerTopCm > 0.0 && Probe.ObservedCruiseZ > Probe.BlockerTopCm + 200.0 &&
        MaxWaypointZ > Probe.BlockerTopCm + 200.0);
    Test.TestTrue(TEXT("The descent happened away from the approach overhang before entering the bay"),
        bThereIsAGate);
    if (Probe.Start.Z > Probe.Approach.Z + 1000.0)
    {
        Test.AddInfo(FString::Printf(
            TEXT("Recovery avoidance: start=(%.0f,%.0f,%.0f) approach=(%.0f,%.0f,%.0f) blockerTop=%.0f overhangTop=%.0f cruise=%.0f route=%d"),
            Probe.Start.X, Probe.Start.Y, Probe.Start.Z, Probe.Approach.X, Probe.Approach.Y, Probe.Approach.Z,
            Probe.BlockerTopCm, Probe.OverhangTopCm, Probe.ObservedCruiseZ, Probe.ObservedRoute.Num()));
    }
    return true;
}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckRecoveryAvoidance, FAutomationTestBase*, Test,
    TSharedRef<FRecoveryAvoidanceProbe>, Probe);

bool FCheckRecoveryAvoidance::Update()
{
    using BTB::Siege::EPhase;
    if (FPlatformTime::Seconds() - StartTime > 160.0)
    {
        Test->AddError(FString::Printf(TEXT("Recovery avoidance fixture timed out at step %d"), Probe->Step));
        return true;
    }
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    if (!World)
    {
        return false;
    }

    if (Probe->Step == 0)
    {
        auto* PC = Cast<ABTBPlayablePlayerController>(World->GetFirstPlayerController());
        auto* Menu = PC ? PC->GetMenuWidget() : nullptr;
        auto* Base = Menu ? Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("BaseCombo"))) : nullptr;
        auto* Design = Menu ? Cast<UComboBoxString>(Menu->GetWidgetFromName(TEXT("DesignCombo"))) : nullptr;
        auto* Entry = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("SiegeButton"))) : nullptr;
        if (!Base || !Entry || Base->GetOptionCount() <= 0)
        {
            return false;
        }
        // Scan options so renamed or reordered base/design examples keep this fixture valid.
        const FString BaseLabel = SelectOption(*Base, {TEXT("Citadel"), TEXT("4 bays"), TEXT("Harbor"), TEXT("2 bays")});
        Base->SetSelectedOption(BaseLabel);
        FString DesignLabel;
        if (Design && Design->GetOptionCount() > 0)
        {
            DesignLabel = SelectOption(*Design, {TEXT("Swift"), TEXT("Vanguard"), TEXT("Finch")});
            Design->SetSelectedOption(DesignLabel);
        }
        if (!Test->TestTrue(FString::Printf(TEXT("Formal entry is enabled for %s / %s"), *BaseLabel, *DesignLabel),
            Entry->GetIsEnabled()))
        {
            return true;
        }
        Entry->OnClicked.Broadcast();
        ++Probe->Step;
        return false;
    }

    auto* Mode = World->GetAuthGameMode<ABTBWorldGameMode>();
    auto* Stage = Mode ? Mode->GetSiegeStage() : nullptr;
    if (!Stage || !Stage->IsStageReady())
    {
        return false;
    }

    if (Probe->Step == 1)
    {
        // Fixture controls: keep the wave alive until the defender is placed, disable combat so base
        // emplacements cannot end the battle first, and keep the dock assist off for the real check.
        Stage->SetDefenderShipAIEnabled(false);
        Stage->SetShipCombatEnabled(false);
        Stage->SetSalvageEnabled(false);
        Stage->SetRecoveryDockAssistEnabled(false);
        Stage->bAutoAdvanceWaves = false;
        Stage->WaveWeatherChance = 0.0f;
        int32 Chosen = INDEX_NONE;
        FString Status;
        for (int32 Slot = 0; Slot < Stage->GetHangarCount(); ++Slot)
        {
            if (Stage->IsBayRoofEntranceForTest(Slot))
            {
                continue;
            }
            if (Stage->DeployDefender(Slot, Status))
            {
                Chosen = Slot;
                break;
            }
        }
        if (!Test->TestTrue(TEXT("Deploy a defender in a front hangar"), Chosen != INDEX_NONE))
        {
            Test->AddInfo(Status);
            return true;
        }
        Probe->Slot = Chosen;
        Probe->Approach = Stage->GetBayApproachForTest(Chosen);
        const FVector Outward = Stage->GetBayOutwardForTest(Chosen);
        Probe->Outward = FVector(Outward.X, Outward.Y, 0.0).GetSafeNormal();
        if (!Test->TestTrue(TEXT("The fixture hangar exposes its approach point and entrance direction"),
            !Probe->Approach.IsNearlyZero() && !Probe->Outward.IsNearlyZero()))
        {
            return true;
        }
        if (!Test->TestTrue(TEXT("Begin the production wave"), Stage->BeginWave(Status)))
        {
            Test->AddInfo(Status);
            return true;
        }
        Probe->StepEnteredAt = FPlatformTime::Seconds();
        ++Probe->Step;
        return false;
    }

    const FVector StageOrigin = Stage->GetActorLocation();

    if (Probe->Step == 2)
    {
        if (FPlatformTime::Seconds() - Probe->StepEnteredAt > 60.0)
        {
            Test->AddError(FString::Printf(TEXT("The defender did not launch in time (leg %d, docked %d)"),
                Stage->GetBayRouteLegForTest(Probe->Slot), Stage->GetDockedCount()));
            return true;
        }
        if (Stage->GetLaunchedCount() < 1 || Stage->GetBayRouteLegForTest(Probe->Slot) != 2)
        {
            return false;
        }
        if (Stage->GetMatch().GetPhase() != EPhase::Battle)
        {
            Test->AddError(TEXT("The wave ended before the defender could be placed for its return"));
            return true;
        }
        ABTBVehicle* Defender = Stage->GetBayDefenderForTest(Probe->Slot);
        if (!Test->TestNotNull(TEXT("The deployed defender actor exists"), Defender))
        {
            return true;
        }
        Probe->bStartClear = ChooseStartLocation(*World, *Defender, StageOrigin, Probe->Approach, Probe->Outward,
            Probe->Start);
        if (!Test->TestTrue(TEXT("Found clear air for the returning start position"), Probe->bStartClear))
        {
            return true;
        }
        if (!Test->TestTrue(TEXT("Teleport the defender to the far side of the base"),
            Stage->TeleportDefenderForTest(Probe->Slot, Probe->Start)))
        {
            return true;
        }
        // Taller than the legacy bay-roof cruise so the old straight line is provably blocked. A
        // near-hangar overhang then covers the approach column, forcing a descent gate outside it.
        const double RoofZ = Stage->GetBayHangarRoofZForTest(Probe->Slot);
        const double LegacyCruiseZ = FMath::Max3(Probe->Start.Z, Probe->Approach.Z,
            RoofZ + FMath::Max(0.0, -Defender->GetAssembly().BoundsCm.Min.Z) + 400.0);
        Probe->BlockerTopCm = FMath::Max(6000.0, LegacyCruiseZ + 2000.0);
        Probe->OverhangTopCm = FMath::Max(Probe->Approach.Z + 5000.0, LegacyCruiseZ + 1500.0);
        const FVector Midpoint(0.5 * (Probe->Start.X + Probe->Approach.X),
            0.5 * (Probe->Start.Y + Probe->Approach.Y), 0.0);
        Probe->TallBlocker = SpawnBlockingBox(*World, FVector(Midpoint.X, Midpoint.Y, 0.5 * Probe->BlockerTopCm),
            FVector(900.0, 900.0, 0.5 * Probe->BlockerTopCm), TEXT("RecoveryTallBlocker"));
        const double OverhangBottom = Probe->Approach.Z + OverhangBottomAboveApproachCm;
        const double OverhangTop = Probe->OverhangTopCm;
        // Starts 4 m beyond the approach point so it covers the outer half of the approach column
        // and blocks the direct descent, while leaving a descent column just outside the hangar mouth.
        const FVector OverhangCenter(Probe->Approach.X + Probe->Outward.X * 700.0,
            Probe->Approach.Y + Probe->Outward.Y * 700.0, 0.5 * (OverhangBottom + OverhangTop));
        Probe->Overhang = SpawnBlockingBox(*World, OverhangCenter,
            FVector(1100.0, 1100.0, 0.5 * (OverhangTop - OverhangBottom)), TEXT("RecoveryApproachOverhang"));
        UE_LOG(LogTemp, Display,
            TEXT("Recovery avoidance fixture: start=(%.0f,%.0f,%.0f) approach=(%.0f,%.0f,%.0f) outward=(%.2f,%.2f,%.2f) "
                "blockerTop=%.0f overhang=(%.0f,%.0f,%.0f) top=%.0f hull=(%.0f..%.0f,%.0f..%.0f,%.0f..%.0f) parts=%d"),
            Probe->Start.X, Probe->Start.Y, Probe->Start.Z, Probe->Approach.X, Probe->Approach.Y, Probe->Approach.Z,
            Probe->Outward.X, Probe->Outward.Y, Probe->Outward.Z, Probe->BlockerTopCm, OverhangCenter.X,
            OverhangCenter.Y, OverhangCenter.Z, OverhangTop, Defender->GetAssembly().BoundsCm.Min.X,
            Defender->GetAssembly().BoundsCm.Max.X, Defender->GetAssembly().BoundsCm.Min.Y,
            Defender->GetAssembly().BoundsCm.Max.Y, Defender->GetAssembly().BoundsCm.Min.Z,
            Defender->GetAssembly().BoundsCm.Max.Z, Defender->GetAssembly().Parts.Num());
        if (!Test->TestTrue(TEXT("Recovery blockers were spawned"),
            Probe->TallBlocker.IsValid() && Probe->Overhang.IsValid()))
        {
            return true;
        }
        Probe->StepEnteredAt = FPlatformTime::Seconds();
        ++Probe->Step;
        return false;
    }

    if (Probe->Step == 3)
    {
        if (Stage->GetMatch().GetPhase() == EPhase::Battle)
        {
            if (FPlatformTime::Seconds() - Probe->StepEnteredAt > 50.0)
            {
                Test->AddError(TEXT("The wave did not clear after the scripted attacker kills"));
                return true;
            }
            // Kill each attacker the moment it spawns; base emplacements are disabled for the fixture.
            if (Stage->GetAliveAttackerCount() > 0)
            {
                Stage->DestroyAttackers();
            }
            return false;
        }
        if (Stage->GetMatch().GetPhase() != EPhase::Returning && Stage->GetMatch().GetPhase() != EPhase::Intermission)
        {
            Test->AddError(TEXT("The fixture did not reach Returning"));
            return true;
        }
        Probe->ObservedRoute = Stage->GetBayRouteForTest(Probe->Slot);
        Probe->ObservedCruiseZ = Stage->GetBayCruiseZForTest(Probe->Slot);
        Probe->PlanCountAtReturn = Stage->GetBayRecoveryPlanCountForTest(Probe->Slot);
        Probe->StepEnteredAt = FPlatformTime::Seconds();
        ++Probe->Step;
        return false;
    }

    if (Probe->Step == 4)
    {
        // The route is cleared when the final approach waypoint is reached; capture it if the first
        // Returning poll ran before the transition tick planned it.
        if (Probe->ObservedRoute.Num() == 0)
        {
            const TArray<FVector> Route = Stage->GetBayRouteForTest(Probe->Slot);
            if (Route.Num() > 0)
            {
                Probe->ObservedRoute = Route;
                Probe->ObservedCruiseZ = Stage->GetBayCruiseZForTest(Probe->Slot);
                Probe->PlanCountAtReturn = Stage->GetBayRecoveryPlanCountForTest(Probe->Slot);
            }
        }
        const EPhase Phase = Stage->GetMatch().GetPhase();
        if ((Phase == EPhase::Returning || Phase == EPhase::Intermission) &&
            Stage->GetDeployedCount() > 0 && Stage->GetDockedCount() >= Stage->GetDeployedCount() &&
            (Phase == EPhase::Intermission || Stage->GetReturnSettlements() >= 1))
        {
            return FinishRecoveryCheck(*Test, *Stage, *Probe);
        }
        if (FPlatformTime::Seconds() - Probe->StepEnteredAt > 110.0)
        {
            Test->AddError(FString::Printf(
                TEXT("The return did not dock (phase %d, leg %d, route %d, cruise %.0f, docked %d/%d)"),
                static_cast<int32>(Phase), Stage->GetBayRouteLegForTest(Probe->Slot),
                Stage->GetBayRouteForTest(Probe->Slot).Num(), Stage->GetBayCruiseZForTest(Probe->Slot),
                Stage->GetDockedCount(), Stage->GetDeployedCount()));
            return true;
        }
        return false;
    }
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBRecoveryAvoidanceTest, "BTB.Editor.SiegeRecoveryAvoidance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBRecoveryAvoidanceTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_FinchPreview")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckRecoveryAvoidance(this, MakeShared<FRecoveryAvoidanceProbe>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
