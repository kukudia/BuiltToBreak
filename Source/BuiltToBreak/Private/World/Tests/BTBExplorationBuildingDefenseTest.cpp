// Proves streamed exploration buildings defend themselves, including examples without a garrison.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "Siege/BTBStructureActor.h"
#include "Tests/AutomationEditorCommon.h"
#include "VFX/BTBLaserEffects.h"
#include "VFX/BTBWorldVfx.h"
#include "World/BTBWorldStage.h"
#include "World/WorldBuildingSites.h"

namespace
{
struct FExplorationDefenseSample
{
    bool bPrepared = false;
    bool bBuildingReady = false;
    bool bFoundNonOutpost = false;
    bool bOutpost = false;
    bool bSawBeam = false;
    bool bSawHitTracking = false;
    FIntPoint Column = FIntPoint::ZeroValue;
    FVector SiteCenter = FVector::ZeroVector;
    FVector PlayerPose = FVector::ZeroVector;
    FString BuildingName;
    int32 Emplacements = 0;
    float DurabilityBefore = 0.0f;
    int32 VolleysBefore = 0;
    double PreparedAt = 0.0;
};

bool IsHostileEmplacementColor(const FLinearColor& Color)
{
    return FMath::IsNearlyEqual(Color.R, 1.0f, 0.001f) && FMath::IsNearlyEqual(Color.G, 0.32f, 0.001f) &&
        FMath::IsNearlyEqual(Color.B, 0.1f, 0.001f);
}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckExplorationBuildingDefense, FAutomationTestBase*, Test,
    TSharedRef<FExplorationDefenseSample>, Sample);

bool FCheckExplorationBuildingDefense::Update()
{
    const bool bStartupTimeout = FPlatformTime::Seconds() - StartTime > 45.0;
    const FWorldContext* Context = GEditor->GetPIEWorldContext();
    UWorld* World = Context ? Context->World() : nullptr;
    auto* Mode = World ? World->GetAuthGameMode<ABTBWorldGameMode>() : nullptr;
    auto* Stage = Mode ? Mode->GetStage() : nullptr;
    auto* Player = Mode ? Mode->GetPlayerVehicle() : nullptr;
    if (!IsValid(Stage) || !IsValid(Player) || !World->GetFirstPlayerController())
    {
        if (bStartupTimeout)
        {
            Test->AddError(TEXT("Formal Exploration did not load a stage, controller and player ship"));
        }
        return bStartupTimeout;
    }

    if (!Sample->bPrepared)
    {
        const auto& Settings = Stage->GetSettings();
        const auto& Templates = Stage->GetBuildingLibrary().GetTemplates();
        const BTB::World::FWorldBuildingSites Planner(Settings, Templates);
        TOptional<BTB::World::FWorldBuildingSite> Nearest;
        TOptional<BTB::World::FWorldBuildingSite> NearestNonOutpost;
        FIntPoint NearestColumn = FIntPoint::ZeroValue;
        FIntPoint NonOutpostColumn = FIntPoint::ZeroValue;
        // Large V4 buildings widen the site spacing (7 chunks), so the nearest site is at radius 7 and
        // the next ring is 14; search both rings and prefer an emplacement-armed example without a garrison.
        const int32 MaxRadius = FMath::Min(Settings.WorldRadiusInChunks, 14);
        for (int32 Radius = 1; Radius <= MaxRadius; ++Radius)
        {
            for (int32 Y = -Radius; Y <= Radius; ++Y)
            {
                for (int32 X = -Radius; X <= Radius; ++X)
                {
                    if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Radius)
                    {
                        continue;
                    }
                    const FIntPoint Column(X, Y);
                    const auto Site = Planner.Select(Column);
                    if (!Site)
                    {
                        continue;
                    }
                    const auto& Design = Templates[Site->TemplateIndex].Design;
                    if (!Design.Parts.ContainsByPredicate([](const auto& Part) { return Part.bTurret; }))
                    {
                        continue;
                    }
                    if (!Nearest.IsSet())
                    {
                        Nearest = Site;
                        NearestColumn = Column;
                    }
                    if (!NearestNonOutpost.IsSet() && !Design.bOutpost)
                    {
                        NearestNonOutpost = Site;
                        NonOutpostColumn = Column;
                    }
                }
            }
            if (NearestNonOutpost.IsSet())
            {
                break;
            }
        }
        if (!Test->TestTrue(TEXT("Exploration generated an emplacement-armed building site"),
            Nearest.IsSet() || NearestNonOutpost.IsSet()))
        {
            return true;
        }
        const bool bUseNonOutpost = NearestNonOutpost.IsSet();
        const TOptional<BTB::World::FWorldBuildingSite> Chosen = bUseNonOutpost ? NearestNonOutpost : Nearest;
        const FIntPoint ChosenColumn = bUseNonOutpost ? NonOutpostColumn : NearestColumn;
        const auto& Design = Templates[Chosen->TemplateIndex].Design;
        Sample->bFoundNonOutpost = bUseNonOutpost;
        Sample->bOutpost = Design.bOutpost;
        Sample->Column = ChosenColumn;
        Sample->BuildingName = Design.Id;
        Sample->SiteCenter = Chosen->FootprintCm.GetCenter();
        // Hover above the site centre: every turret on the building is inside the 65 m envelope
        // and clear of the structure, and the streaming focus follows the player's column.
        Sample->PlayerPose = Sample->SiteCenter + FVector(0, 0, 5800);
        World->GetFirstPlayerController()->SetActorTickEnabled(false);
        if (UBTBHullBody* Hull = Player->GetHull())
        {
            Hull->SetSimulatePhysics(false);
            Hull->SetPhysicsLinearVelocity(FVector::ZeroVector);
            Hull->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        }
        Player->SetHoverRequested(false);
        Player->SetActorLocationAndRotation(Sample->PlayerPose, FRotator::ZeroRotator, false, nullptr,
            ETeleportType::TeleportPhysics);
        Stage->SetFocus(Sample->SiteCenter);
        Sample->PreparedAt = FPlatformTime::Seconds();
        Sample->bPrepared = true;
        return false;
    }

    const bool bDeadline = FPlatformTime::Seconds() - Sample->PreparedAt > 30.0;
    Stage->SetFocus(Sample->SiteCenter);
    Player->SetActorLocationAndRotation(Sample->PlayerPose, FRotator::ZeroRotator, false, nullptr,
        ETeleportType::TeleportPhysics);
    ABTBStructureActor* Building = Stage->FindStreamedBuilding(Sample->Column);
    if (!Building)
    {
        if (bDeadline)
        {
            Test->AddError(FString::Printf(TEXT("Building site %s did not stream within the deadline"),
                *Sample->BuildingName));
            return true;
        }
        return false;
    }
    if (!Sample->bBuildingReady)
    {
        Sample->bBuildingReady = true;
        Sample->Emplacements = Building->GetEmplacementCount();
        Sample->DurabilityBefore = Player->GetDamageModel().GetTotalDurability();
        Sample->VolleysBefore = Building->GetEmplacementVolleyCount();
        Test->TestTrue(FString::Printf(TEXT("Streamed building %s registers its powered emplacements"),
            *Sample->BuildingName), Sample->Emplacements > 0);
        Test->TestTrue(TEXT("Exploration building emplacements stay hostile"), !Building->IsEmplacementFriendly() &&
            IsHostileEmplacementColor(Building->GetEmplacementLaserColor()));
        Test->AddInfo(FString::Printf(TEXT("Defense probe: building=%s outpost=%d emplacements=%d pose=%s"),
            *Sample->BuildingName, Sample->bOutpost ? 1 : 0, Sample->Emplacements, *Sample->PlayerPose.ToString()));
    }

    auto* LaserEffects = World->GetSubsystem<UBTBLaserEffects>();
    if (LaserEffects && FApp::CanEverRender())
    {
        Sample->bSawBeam |= LaserEffects->GetActiveCount() > 0;
        for (int32 Index = 0; Index < LaserEffects->GetPoolSize(); ++Index)
        {
            const FBTBLaserPresentation* Shot = LaserEffects->GetShot(Index);
            if (Shot && Shot->Remaining > 0.0f && Shot->Shooter.Get() == nullptr && Shot->bHit &&
                Shot->Surface.IsValid() && Shot->Surface->GetOwner() == Player)
            {
                Sample->bSawHitTracking = true;
                break;
            }
        }
    }

    const float Durability = Player->GetDamageModel().GetTotalDurability();
    const int32 Volleys = Building->GetEmplacementVolleyCount();
    const bool bFired = Volleys > Sample->VolleysBefore;
    const bool bDamaged = Durability < Sample->DurabilityBefore;
    if (bFired || bDamaged)
    {
        Test->TestTrue(FString::Printf(TEXT("Building %s fires its emplacements in exploration"), *Sample->BuildingName),
            bFired);
        Test->TestTrue(TEXT("Building emplacements damage the player through the shared impact path"), bDamaged);
        const FBTBEmplacementShot& Shot = Building->GetLastEmplacementShot();
        Test->TestTrue(TEXT("The building shot targets the player vehicle"), Shot.Target.Get() == Player);
        Test->TestTrue(TEXT("The building shot uses the hostile orange-red faction color"),
            IsHostileEmplacementColor(Shot.Color));
        Test->TestTrue(TEXT("The building shot carries the full vehicle laser damage"),
            FMath::IsNearlyEqual(Shot.Damage, 12.0f, 0.01f));
        if (Sample->bFoundNonOutpost)
        {
            Test->TestFalse(TEXT("The exercised example has no garrison (the previously silent case)"),
                Sample->bOutpost);
        }
        if (LaserEffects && FApp::CanEverRender())
        {
            Test->TestTrue(TEXT("Building emplacements present live laser beams in the shared VFX pool"),
                Sample->bSawBeam);
            Test->TestTrue(TEXT("Building laser endpoints track the real player hull hit"), Sample->bSawHitTracking);
        }
        Test->AddInfo(FString::Printf(TEXT("Defense observed: volleys %d -> %d, player durability %.1f -> %.1f"),
            Sample->VolleysBefore, Volleys, Sample->DurabilityBefore, Durability));
        return true;
    }
    if (bDeadline)
    {
        Test->AddError(FString::Printf(
            TEXT("Building %s did not engage the player: emplacements=%d volleys=%d durability %.1f -> %.1f"),
            *Sample->BuildingName, Sample->Emplacements, Volleys, Sample->DurabilityBefore, Durability));
        return true;
    }
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBExplorationBuildingDefenseTest, "BTB.Editor.ExplorationBuildingDefense",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBExplorationBuildingDefenseTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/BTB/Maps/L_Exploration")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckExplorationBuildingDefense(this, MakeShared<FExplorationDefenseSample>()));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
