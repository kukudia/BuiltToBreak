// Verifies Building/Base emplacements reuse the vehicle laser, respect power and stagger their volleys.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/StaticMeshComponent.h"
#include "Design/Parts/PartCatalog.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Power/PowerTypes.h"
#include "Salvage/BTBSalvageSession.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "Siege/BTBStructureActor.h"
#include "Siege/BTBStructureEmplacements.h"
#include "VFX/BTBLaserEffects.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"

namespace
{
bool MatchesLaserColor(const FLinearColor& Color, float Red, float Green, float Blue)
{
    return FMath::IsNearlyEqual(Color.R, Red, 0.001f) && FMath::IsNearlyEqual(Color.G, Green, 0.001f) &&
        FMath::IsNearlyEqual(Color.B, Blue, 0.001f);
}

bool IsHostileLaserColor(const FLinearColor& Color)
{
    return MatchesLaserColor(Color, 1.0f, 0.32f, 0.1f);
}

bool IsFriendlyLaserColor(const FLinearColor& Color)
{
    return MatchesLaserColor(Color, 0.1f, 0.85f, 1.0f);
}

struct FDefenseFixtureParts
{
    const BTB::Design::FDesignPartDefinition* Generator = nullptr;
    const BTB::Design::FDesignPartDefinition* Relay = nullptr;
    const BTB::Design::FDesignPartDefinition* Turret = nullptr;
    const BTB::Design::FDesignPartDefinition* Cockpit = nullptr;
};

bool FindDefenseFixtureParts(const BTB::Design::FDesignCatalog& Catalog, FDefenseFixtureParts& Out)
{
    Out.Generator = Catalog.FindByPredicate([](const auto& Entry)
    {
        return Entry.Power.IsSet() && Entry.Power->Role == BTB::Power::EPowerRole::Generator;
    });
    Out.Relay = Catalog.FindByPredicate([](const auto& Entry)
    {
        return Entry.Power.IsSet() && Entry.Power->Role == BTB::Power::EPowerRole::Relay;
    });
    Out.Turret = Catalog.FindByPredicate([](const auto& Entry)
    {
        return Entry.bTurret && Entry.UnityPath.EndsWith(TEXT("/Blocks/Turret.prefab"));
    });
    Out.Cockpit = Catalog.FindByPredicate([](const auto& Entry) { return Entry.bCockpit; });
    return Out.Generator && Out.Relay && Out.Turret && Out.Cockpit;
}

int32 AddFixturePart(BTB::Design::FDesignDocument& Design, const BTB::Design::FDesignPartDefinition& Definition,
    const FString& Id, const FVector& LocationCm)
{
    BTB::Design::FDesignPart& Part = Design.Parts.AddDefaulted_GetRef();
    Part.Id = Id;
    Part.TypeId = Definition.Id;
    Part.ResourcePath = Definition.UnityPath;
    Part.bTurret = Definition.bTurret;
    Part.LocalTransform = FTransform(FRotator::ZeroRotator, LocationCm, FVector(Definition.GridSizeCells));
    return Design.Parts.Num() - 1;
}

ABTBStructureActor* SpawnFixtureStructure(UWorld& World, const BTB::Design::FDesignCatalog& Catalog,
    const BTB::Design::FDesignDocument& Design, UStaticMesh& Mesh, UMaterialInterface* Material, FString& OutError)
{
    ABTBStructureActor* Structure = World.SpawnActor<ABTBStructureActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    if (!Structure)
    {
        OutError = TEXT("The structure fixture could not spawn.");
        return nullptr;
    }
    for (const BTB::Design::FDesignPart& Part : Design.Parts)
    {
        Structure->AddModule(Part.LocalTransform, 1000.0f, false, Mesh, Material, Part.MaterialId);
    }
    if (!Structure->ConfigureRepairBays(Design, Catalog, nullptr, OutError))
    {
        Structure->Destroy();
        return nullptr;
    }
    return Structure;
}

ABTBVehicle* SpawnCockpitTarget(UWorld& World, const BTB::Design::FDesignCatalog& Catalog,
    const BTB::Design::FDesignPartDefinition& Cockpit, const FVector& Location, FString& OutError)
{
    // A single cockpit is a valid non-hover target: it provides the real hull collision, cockpit
    // location and durability while keeping the automation fixture fast and its damage exact.
    BTB::Design::FDesignDocument TargetDesign;
    BTB::Design::FDesignPart& Part = TargetDesign.Parts.AddDefaulted_GetRef();
    Part.Id = TEXT("target-cockpit");
    Part.TypeId = Cockpit.Id;
    Part.ResourcePath = Cockpit.UnityPath;
    Part.LocalTransform = FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(Cockpit.GridSizeCells));
    ABTBVehicle* Ship = World.SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), Location, FRotator::ZeroRotator);
    if (!Ship)
    {
        OutError = TEXT("The target vehicle could not spawn.");
        return nullptr;
    }
    Ship->bIsPlayerVehicle = false;
    if (!Ship->InitializeFromDesign(TargetDesign, Catalog, OutError))
    {
        Ship->Destroy();
        return nullptr;
    }
    if (UBTBHullBody* Hull = Ship->GetHull())
    {
        Hull->SetSimulatePhysics(false);
    }
    Ship->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
    return Ship;
}

const FBTBLaserPresentation* FindActiveStructureShot(const UBTBLaserEffects& Effects, const FVector& Muzzle)
{
    for (int32 Index = 0; Index < Effects.GetPoolSize(); ++Index)
    {
        const FBTBLaserPresentation* Shot = Effects.GetShot(Index);
        if (Shot && Shot->Remaining > 0.0f && Shot->Shooter.Get() == nullptr && Shot->Mount >= 0 &&
            Shot->Start.Equals(Muzzle, 1.0))
        {
            return Shot;
        }
    }
    return nullptr;
}

const TCHAR* ExampleFolder(bool bBase)
{
    return bBase ? TEXT("Bases") : TEXT("Buildings");
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBStructureEmplacementDefenseTest, "BTB.Editor.StructureEmplacementDefense",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBStructureEmplacementDefenseTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("The emplacement test world"), World))
    {
        return false;
    }
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        if (World->HasBegunPlay())
        {
            World->EndPlay(EEndPlayReason::EndPlayInEditor);
        }
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();

    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!TestTrue(TEXT("Load the production part catalog"), BTB::Design::LoadPartCatalog(Catalog, Error)))
    {
        AddError(Error);
        return false;
    }
    FDefenseFixtureParts Parts;
    if (!TestTrue(TEXT("Catalog provides the fixture generator, relay, laser turret and cockpit"),
        FindDefenseFixtureParts(Catalog, Parts)))
    {
        return false;
    }
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!TestNotNull(TEXT("The fixture cube loads"), Mesh) || !TestNotNull(TEXT("The fixture material loads"), Material))
    {
        return false;
    }
    auto* LaserEffects = World->GetSubsystem<UBTBLaserEffects>();
    const UBTBVfxProfile* Profile = World->GetSubsystem<UBTBWorldVfx>() ?
        World->GetSubsystem<UBTBWorldVfx>()->GetProfile() : nullptr;
    const bool bRenderLasers = FApp::CanEverRender() && Profile && Profile->LaserBeamMesh && Profile->LaserContactMesh &&
        LaserEffects;
    AddInfo(FString::Printf(TEXT("Laser pool budget %d, rendering %s"), Profile ? Profile->LaserPoolBudget : 0,
        bRenderLasers ? TEXT("enabled") : TEXT("skipped (no renderer)")));

    // Block 1: three emplacements on one structure. Each fresh cockpit target receives exactly one
    // volley, so damage is exact and no target is destroyed by the later stagger checks.
    {
        BTB::Design::FDesignDocument Design;
        AddFixturePart(Design, *Parts.Generator, TEXT("generator"), FVector(-300, 0, 0));
        AddFixturePart(Design, *Parts.Relay, TEXT("relay"), FVector(0, 0, 0));
        AddFixturePart(Design, *Parts.Turret, TEXT("turret-a"), FVector(300, 0, 0));
        AddFixturePart(Design, *Parts.Turret, TEXT("turret-b"), FVector(0, 300, 0));
        AddFixturePart(Design, *Parts.Turret, TEXT("turret-c"), FVector(0, -300, 0));
        ABTBStructureActor* Structure = SpawnFixtureStructure(*World, Catalog, Design, *Mesh, Material, Error);
        if (!TestNotNull(TEXT("The three-turret structure spawns and configures power"), Structure))
        {
            AddError(Error);
            return false;
        }
        ON_SCOPE_EXIT { Structure->Destroy(); };
        const double T0 = World->GetTimeSeconds();
        TestEqual(TEXT("Every Turret module becomes an emplacement"), Structure->GetEmplacementCount(), 3);
        TestTrue(TEXT("The structure weapon reuses the vehicle laser profile with fixed-defense tuning"),
            FMath::IsNearlyEqual(Structure->EmplacementWeapon.RangeCm, BTB::Defense::StructureLaserRangeCm) &&
            FMath::IsNearlyEqual(Structure->EmplacementWeapon.Damage, 12.0f) &&
            FMath::IsNearlyEqual(Structure->EmplacementWeapon.Interval, BTB::Defense::StructureLaserIntervalSeconds));
        TestFalse(TEXT("Exploration structures stay hostile by default"), Structure->IsEmplacementFriendly());
        TestTrue(TEXT("Hostile emplacements use the vehicle orange-red laser color"),
            IsHostileLaserColor(Structure->GetEmplacementLaserColor()));
        const FVector MuzzleA = Structure->GetEmplacementMuzzle(0);
        TestTrue(TEXT("The muzzle sits above the turret module top rather than inside it"),
            MuzzleA.Equals(FVector(300.0, 0.0, 65.0), 0.01));
        TestTrue(TEXT("Deterministic phases spread a battery across the volley interval"),
            FMath::IsNearlyEqual(BTB::Defense::EmplacementPhase(0, 3, 0.5), 0.0) &&
            FMath::IsNearlyEqual(BTB::Defense::EmplacementPhase(1, 3, 0.5), 0.5 / 3.0) &&
            FMath::IsNearlyEqual(BTB::Defense::EmplacementPhase(2, 3, 0.5), 1.0 / 3.0));

        const float ExpectedHit = FMath::Min(12.0f, Parts.Cockpit->MaxDurability);
        UBTBSalvageSession* Salvage = NewObject<UBTBSalvageSession>(Structure);
        // Every target sits on a separate line of fire: overlapping targets would intercept each
        // other's trace and make a turret appear silent.
        const FVector TargetPositions[4] = {FVector(2800, 0, 65), FVector(2800, 1200, 65),
            FVector(2800, -1200, 65), FVector(2800, 0, 800)};
        ABTBVehicle* Targets[4] = {nullptr, nullptr, nullptr, nullptr};
        for (int32 Index = 0; Index < 4; ++Index)
        {
            FString TargetError;
            Targets[Index] = SpawnCockpitTarget(*World, Catalog, *Parts.Cockpit, TargetPositions[Index], TargetError);
            if (!TestNotNull(TEXT("The cockpit target spawns"), Targets[Index]))
            {
                AddError(TargetError);
                return false;
            }
        }

        const float FirstBefore = Targets[0]->GetDamageModel().GetTotalDurability();
        ABTBVehicle* FirstHostiles[] = {Targets[0]};
        Structure->ServiceModules(T0, FirstHostiles, *Salvage);
        TestEqual(TEXT("Only the first staggered turret fires at the opening service moment"),
            Structure->GetEmplacementVolleyCount(), 1);
        const FBTBEmplacementShot FirstShot = Structure->GetLastEmplacementShot();
        TestTrue(TEXT("The first volley starts at the top-mounted muzzle"), FirstShot.Muzzle.Equals(MuzzleA, 0.01));
        TestTrue(TEXT("The first volley targets the supplied hostile"), FirstShot.Target.Get() == Targets[0]);
        TestTrue(TEXT("The first volley uses full vehicle laser damage"),
            FMath::IsNearlyEqual(FirstShot.Damage, 12.0f, 0.001f));
        TestTrue(TEXT("The first volley uses the hostile faction color"), IsHostileLaserColor(FirstShot.Color));
        const float FirstDamage = FirstBefore - Targets[0]->GetDamageModel().GetTotalDurability();
        AddInfo(FString::Printf(TEXT("Opening emplacement volley: muzzle %s, impact %s, damage %.2f (expected %.2f)"),
            *FirstShot.Muzzle.ToString(), *FirstShot.ImpactPoint.ToString(), FirstDamage, ExpectedHit));
        TestTrue(TEXT("A powered emplacement damages the hostile through the real turret impact path"),
            FMath::IsNearlyEqual(FirstDamage, ExpectedHit, 0.05f));

        if (bRenderLasers)
        {
            const FBTBLaserPresentation* Shot = FindActiveStructureShot(*LaserEffects, MuzzleA);
            if (TestNotNull(TEXT("An emplacement volley presents a live structure laser in the shared pool"), Shot))
            {
                TestTrue(TEXT("The laser beam is visible"), Shot->Beam && Shot->Beam->IsVisible());
                TestTrue(TEXT("The laser carries the real hit so the beam ends at the impact point"),
                    Shot->bHit && Shot->End.Equals(FirstShot.ImpactPoint, 0.01));
                TestTrue(TEXT("The hit surface is tracked for moving targets"),
                    Shot->bTrackSurface && Shot->Surface.IsValid());
                TestTrue(TEXT("The structure uses a stable non-negative pool slot key"), Shot->Mount >= 0);
                TestTrue(TEXT("The structure does not claim a vehicle shooter identity"), Shot->Shooter.Get() == nullptr);
                TestTrue(TEXT("The beam material carries the hostile faction tint"), Shot->BeamMaterial &&
                    IsHostileLaserColor(Shot->BeamMaterial->K2_GetVectorParameterValue(TEXT("Tint"))));
                const FVector OldEnd = Shot->End;
                Targets[0]->AddActorWorldOffset(FVector(0, 250, 0), false, nullptr, ETeleportType::TeleportPhysics);
                LaserEffects->Tick(0.01f);
                const FVector TrackedEnd = Shot->Surface.IsValid()
                    ? Shot->Surface->GetComponentTransform().TransformPosition(Shot->LocalEnd) : OldEnd;
                TestTrue(TEXT("The beam endpoint follows the moved target surface"),
                    Shot->End.Equals(TrackedEnd, 0.01) && !Shot->End.Equals(OldEnd, 1.0));
            }
            LaserEffects->Tick(0.5f);
            TestEqual(TEXT("Structure lasers expire after their lifetime"), LaserEffects->GetActiveCount(), 0);
        }

        ABTBVehicle* SecondHostiles[] = {Targets[1]};
        const float SecondBefore = Targets[1]->GetDamageModel().GetTotalDurability();
        Structure->ServiceModules(T0 + 0.1, SecondHostiles, *Salvage);
        TestEqual(TEXT("No turret fires between its own phase slots"), Structure->GetEmplacementVolleyCount(), 1);
        Structure->ServiceModules(T0 + BTB::Defense::EmplacementPhase(1, 3, 0.5) + 0.01, SecondHostiles, *Salvage);
        TestEqual(TEXT("The second turret fires at its staggered phase"), Structure->GetEmplacementVolleyCount(), 2);
        TestTrue(TEXT("The second turret fires from its own muzzle"),
            Structure->GetLastEmplacementShot().Muzzle.Equals(FVector(0, 300, 65), 0.01));
        TestTrue(TEXT("The second volley damages its hostile"),
            Targets[1]->GetDamageModel().GetTotalDurability() < SecondBefore);

        ABTBVehicle* ThirdHostiles[] = {Targets[2]};
        const float ThirdBefore = Targets[2]->GetDamageModel().GetTotalDurability();
        Structure->ServiceModules(T0 + BTB::Defense::EmplacementPhase(2, 3, 0.5) + 0.01, ThirdHostiles, *Salvage);
        TestEqual(TEXT("The third turret fires at its staggered phase"), Structure->GetEmplacementVolleyCount(), 3);
        TestTrue(TEXT("The third turret fires from its own muzzle"),
            Structure->GetLastEmplacementShot().Muzzle.Equals(FVector(0, -300, 65), 0.01));
        TestTrue(TEXT("The third volley damages its hostile"),
            Targets[2]->GetDamageModel().GetTotalDurability() < ThirdBefore);

        ABTBVehicle* FourthHostiles[] = {Targets[3]};
        const float FourthBefore = Targets[3]->GetDamageModel().GetTotalDurability();
        Structure->ServiceModules(T0 + 0.51, FourthHostiles, *Salvage);
        TestEqual(TEXT("The first turret fires its second volley one interval later"),
            Structure->GetEmplacementVolleyCount(), 4);
        TestTrue(TEXT("The second volley reuses the first turret muzzle"),
            Structure->GetLastEmplacementShot().Muzzle.Equals(MuzzleA, 0.01));
        TestTrue(TEXT("The fourth volley damages its hostile"),
            Targets[3]->GetDamageModel().GetTotalDurability() < FourthBefore);
        AddInfo(FString::Printf(TEXT("Staggered volleys: 4 at t=%.2f, %.2f, %.2f, %.2f; remaining emplacements %d"),
            T0, T0 + BTB::Defense::EmplacementPhase(1, 3, 0.5) + 0.01,
            T0 + BTB::Defense::EmplacementPhase(2, 3, 0.5) + 0.01, T0 + 0.51,
            Structure->GetEmplacementCount()));
        // Leave no Block 1 hull on the Block 2 lines of fire.
        for (ABTBVehicle* Target : Targets)
        {
            Target->Destroy();
        }
    }

    // Block 2: one emplacement checks vertical fire, range, power gating and faction switching.
    {
        BTB::Design::FDesignDocument Design;
        const int32 GeneratorPart = AddFixturePart(Design, *Parts.Generator, TEXT("generator"), FVector(-300, 0, 0));
        AddFixturePart(Design, *Parts.Relay, TEXT("relay"), FVector(0, 0, 0));
        AddFixturePart(Design, *Parts.Turret, TEXT("turret"), FVector(300, 0, 0));
        ABTBStructureActor* Structure = SpawnFixtureStructure(*World, Catalog, Design, *Mesh, Material, Error);
        if (!TestNotNull(TEXT("The single-turret structure spawns and configures power"), Structure))
        {
            AddError(Error);
            return false;
        }
        ON_SCOPE_EXIT { Structure->Destroy(); };
        const double T0 = World->GetTimeSeconds();
        TestEqual(TEXT("The single-turret structure exposes one emplacement"), Structure->GetEmplacementCount(), 1);
        const FVector Muzzle = Structure->GetEmplacementMuzzle(0);
        const float ExpectedHit = FMath::Min(12.0f, Parts.Cockpit->MaxDurability);
        UBTBSalvageSession* Salvage = NewObject<UBTBSalvageSession>(Structure);
        FString TargetError;
        ABTBVehicle* Above = SpawnCockpitTarget(*World, Catalog, *Parts.Cockpit, FVector(300, 0, 3065), TargetError);
        ABTBVehicle* Below = SpawnCockpitTarget(*World, Catalog, *Parts.Cockpit, FVector(300, 0, -3000), TargetError);
        ABTBVehicle* Far = SpawnCockpitTarget(*World, Catalog, *Parts.Cockpit, FVector(8000, 0, 65), TargetError);
        ABTBVehicle* InRange = SpawnCockpitTarget(*World, Catalog, *Parts.Cockpit, FVector(2800, 0, 65), TargetError);
        if (!TestNotNull(TEXT("Every vertical and range target spawns"), Above) ||
            !TestNotNull(TEXT("Every vertical and range target spawns"), Below) ||
            !TestNotNull(TEXT("Every vertical and range target spawns"), Far) ||
            !TestNotNull(TEXT("Every vertical and range target spawns"), InRange))
        {
            AddError(TargetError);
            return false;
        }

        const float AboveBefore = Above->GetDamageModel().GetTotalDurability();
        ABTBVehicle* AboveHostiles[] = {Above};
        Structure->ServiceModules(T0, AboveHostiles, *Salvage);
        TestEqual(TEXT("The emplacement fires at a hostile above its tower"), Structure->GetEmplacementVolleyCount(), 1);
        const FBTBEmplacementShot UpShot = Structure->GetLastEmplacementShot();
        TestTrue(TEXT("The upward shot targets the elevated hostile"), UpShot.Target.Get() == Above);
        AddInfo(FString::Printf(TEXT("Upward shot: muzzle %s, impact %s, damage %.2f"), *UpShot.Muzzle.ToString(),
            *UpShot.ImpactPoint.ToString(), AboveBefore - Above->GetDamageModel().GetTotalDurability()));
        TestTrue(TEXT("The upward shot impacts well above the muzzle"), UpShot.ImpactPoint.Z > UpShot.Muzzle.Z + 1000.0);
        TestTrue(TEXT("The upward shot damages the elevated hostile"),
            FMath::IsNearlyEqual(AboveBefore - Above->GetDamageModel().GetTotalDurability(), ExpectedHit, 0.05f));

        if (bRenderLasers)
        {
            LaserEffects->Tick(1.0f);
        }
        const float BelowBefore = Below->GetDamageModel().GetTotalDurability();
        ABTBVehicle* BelowHostiles[] = {Below};
        Structure->ServiceModules(T0 + 0.5, BelowHostiles, *Salvage);
        TestEqual(TEXT("The emplacement fires at a hostile below its tower"), Structure->GetEmplacementVolleyCount(), 2);
        const FBTBEmplacementShot DownShot = Structure->GetLastEmplacementShot();
        AddInfo(FString::Printf(TEXT("Downward shot: muzzle %s, impact %s, damage %.2f"), *DownShot.Muzzle.ToString(),
            *DownShot.ImpactPoint.ToString(), BelowBefore - Below->GetDamageModel().GetTotalDurability()));
        TestTrue(TEXT("The downward shot impacts well below the muzzle"),
            DownShot.ImpactPoint.Z < DownShot.Muzzle.Z - 1000.0);
        TestTrue(TEXT("The downward shot damages the lower hostile"),
            FMath::IsNearlyEqual(BelowBefore - Below->GetDamageModel().GetTotalDurability(), ExpectedHit, 0.05f));

        const int32 VolleysBeforeFar = Structure->GetEmplacementVolleyCount();
        const float FarBefore = Far->GetDamageModel().GetTotalDurability();
        ABTBVehicle* FarHostiles[] = {Far};
        Structure->ServiceModules(T0 + 1.0, FarHostiles, *Salvage);
        TestEqual(TEXT("A hostile outside the 65 m envelope is not engaged"),
            Structure->GetEmplacementVolleyCount(), VolleysBeforeFar);
        TestTrue(TEXT("The out-of-range hostile stays undamaged"),
            FMath::IsNearlyEqual(Far->GetDamageModel().GetTotalDurability(), FarBefore, 0.001f));

        Structure->ApplyModuleDamage(*Structure->GetModuleComponent(GeneratorPart), 100000.0f);
        const int32 VolleysBeforeLoss = Structure->GetEmplacementVolleyCount();
        const float InRangeBefore = InRange->GetDamageModel().GetTotalDurability();
        ABTBVehicle* InRangeHostiles[] = {InRange};
        Structure->ServiceModules(T0 + 1.5, InRangeHostiles, *Salvage);
        TestEqual(TEXT("An unpowered emplacement does not fire"),
            Structure->GetEmplacementVolleyCount(), VolleysBeforeLoss);
        TestTrue(TEXT("Losing generator power leaves the hostile undamaged"),
            FMath::IsNearlyEqual(InRange->GetDamageModel().GetTotalDurability(), InRangeBefore, 0.001f));

        Structure->SetEmplacementFriendly(true);
        Structure->RestoreModules();
        TestTrue(TEXT("SetEmplacementFriendly switches the emplacements to the defender cyan"),
            Structure->IsEmplacementFriendly() && IsFriendlyLaserColor(Structure->GetEmplacementLaserColor()));
        if (bRenderLasers)
        {
            LaserEffects->Tick(1.0f);
        }
        const int32 VolleysBeforeFriendly = Structure->GetEmplacementVolleyCount();
        ABTBVehicle* FriendlyHostiles[] = {InRange};
        Structure->ServiceModules(T0 + 2.0, FriendlyHostiles, *Salvage);
        TestEqual(TEXT("Restored power lets the friendly emplacement fire"),
            Structure->GetEmplacementVolleyCount(), VolleysBeforeFriendly + 1);
        const FBTBEmplacementShot FriendlyShot = Structure->GetLastEmplacementShot();
        TestTrue(TEXT("The friendly emplacement uses the player laser color"), IsFriendlyLaserColor(FriendlyShot.Color));
        TestTrue(TEXT("The friendly emplacement still uses the real hit result"), FriendlyShot.Target.Get() == InRange);
        TestTrue(TEXT("The friendly emplacement damages the hostile"),
            InRange->GetDamageModel().GetTotalDurability() < InRangeBefore);
        if (bRenderLasers)
        {
            const FBTBLaserPresentation* Shot = FindActiveStructureShot(*LaserEffects, Muzzle);
            if (TestNotNull(TEXT("The friendly emplacement presents its own structure beam"), Shot))
            {
                TestTrue(TEXT("The friendly beam material carries the cyan defender tint"), Shot->BeamMaterial &&
                    IsFriendlyLaserColor(Shot->BeamMaterial->K2_GetVectorParameterValue(TEXT("Tint"))));
                TestTrue(TEXT("The friendly beam ends at the hostile impact point"),
                    Shot->bHit && Shot->End.Equals(FriendlyShot.ImpactPoint, 0.01));
            }
            LaserEffects->Tick(0.5f);
        }
        Above->Destroy();
        Below->Destroy();
        Far->Destroy();
        InRange->Destroy();
    }

    // Block 3: repair bay power plumbing and the cached repairable-module query used by repair bots.
    {
        const auto* RepairBayDef = Catalog.FindByPredicate([](const auto& Entry)
        {
            return Entry.Power.IsSet() && Entry.Power->Role == BTB::Power::EPowerRole::Load &&
                Entry.UnityPath.EndsWith(TEXT("/RepairBotContianer.prefab"));
        });
        if (!TestNotNull(TEXT("Catalog provides the repair bay fixture"), RepairBayDef))
        {
            return false;
        }
        BTB::Design::FDesignDocument Design;
        AddFixturePart(Design, *Parts.Generator, TEXT("generator"), FVector(-400, 0, 0));
        AddFixturePart(Design, *Parts.Relay, TEXT("relay"), FVector(0, 0, 0));
        const int32 BayPart = AddFixturePart(Design, *RepairBayDef, TEXT("repair-bay"), FVector(300, 0, 0));
        const int32 TurretPart = AddFixturePart(Design, *Parts.Turret, TEXT("turret"), FVector(0, 300, 0));
        ABTBStructureActor* Structure = SpawnFixtureStructure(*World, Catalog, Design, *Mesh, Material, Error);
        if (!TestNotNull(TEXT("The repair-bay structure spawns and configures power"), Structure))
        {
            AddError(Error);
            return false;
        }
        ON_SCOPE_EXIT { Structure->Destroy(); };
        const double T0 = World->GetTimeSeconds();
        UBTBSalvageSession* Salvage = NewObject<UBTBSalvageSession>(Structure);
        Structure->SetRepairActive(true);
        Structure->RequestRepairPower(BayPart, true);
        TestTrue(TEXT("The repair bay request is visible to diagnostics"), Structure->IsRepairPowerRequested(BayPart));
        TArray<ABTBVehicle*> NoHostiles;
        Structure->ServiceModules(T0 + 0.5, NoHostiles, *Salvage);
        TestTrue(TEXT("A repair bay receives power after the grid refresh"), Structure->RequestRepairPower(BayPart, true));
        TestFalse(TEXT("A cleared repair bay request stops returning power"), Structure->RequestRepairPower(BayPart, false));
        TestFalse(TEXT("The cleared request is no longer recorded"), Structure->IsRepairPowerRequested(BayPart));

        const FVector TurretPosition = Structure->GetModuleWorldTransform(TurretPart).GetLocation();
        const FVector Home = TurretPosition + FVector(0, 0, 10);
        TestEqual(TEXT("A fresh structure has no repairable modules"), Structure->GetRepairableModuleCount(), 0);
        Structure->ApplyModuleDamage(*Structure->GetModuleComponent(TurretPart), 10.0f);
        TestEqual(TEXT("A damaged module enters the repairable cache"), Structure->GetRepairableModuleCount(), 1);
        TestEqual(TEXT("The nearest repairable module inside reach is returned"),
            Structure->FindRepairTarget(Home, Structure->GetActorLocation() + FVector(0, 800, 0), 1000.0), TurretPart);
        TestEqual(TEXT("Repairable modules outside the home radius are ignored"),
            Structure->FindRepairTarget(Home + FVector(0, 2000, 0), Structure->GetActorLocation(), 1000.0), INDEX_NONE);
        Structure->RepairLiveModule(TurretPart, 1000.0f);
        TestEqual(TEXT("A fully repaired module leaves the repairable cache"), Structure->GetRepairableModuleCount(), 0);
        TestEqual(TEXT("No repair target remains after full repair"),
            Structure->FindRepairTarget(Home, Structure->GetActorLocation(), 1000.0), INDEX_NONE);
        Structure->ApplyModuleDamage(*Structure->GetModuleComponent(TurretPart), 10.0f);
        Structure->ApplyModuleDamage(*Structure->GetModuleComponent(TurretPart), 100000.0f);
        TestEqual(TEXT("A destroyed module is removed from the repairable cache"), Structure->GetRepairableModuleCount(), 0);
        TestEqual(TEXT("Destroyed modules are never repair targets"),
            Structure->FindRepairTarget(Home, Structure->GetActorLocation(), 1000.0), INDEX_NONE);
        Structure->RestoreModules();
        TestEqual(TEXT("Restored full-health modules stay out of the repairable cache"),
            Structure->GetRepairableModuleCount(), 0);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBStructureEmplacementPoolTest, "BTB.Editor.StructureEmplacementPool",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBStructureEmplacementPoolTest::RunTest(const FString& Parameters)
{
    // Scale check: a 192-turret battery (new base size) at 12 dmg / 0.5 s. Uniform phases must keep
    // per-frame volleys and simultaneously visible beams far below the worst-case 192-beam burst.
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("The pool test world"), World))
    {
        return false;
    }
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        if (World->HasBegunPlay())
        {
            World->EndPlay(EEndPlayReason::EndPlayInEditor);
        }
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();

    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!TestTrue(TEXT("Load the production part catalog"), BTB::Design::LoadPartCatalog(Catalog, Error)))
    {
        AddError(Error);
        return false;
    }
    FDefenseFixtureParts Parts;
    if (!TestTrue(TEXT("Catalog provides the pool fixture parts"), FindDefenseFixtureParts(Catalog, Parts)))
    {
        return false;
    }
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!TestNotNull(TEXT("The fixture cube loads"), Mesh) || !TestNotNull(TEXT("The fixture material loads"), Material))
    {
        return false;
    }
    auto* LaserEffects = World->GetSubsystem<UBTBLaserEffects>();
    const UBTBVfxProfile* Profile = World->GetSubsystem<UBTBWorldVfx>() ?
        World->GetSubsystem<UBTBWorldVfx>()->GetProfile() : nullptr;
    const bool bRenderLasers = FApp::CanEverRender() && Profile && Profile->LaserBeamMesh && Profile->LaserContactMesh &&
        LaserEffects;

    constexpr int32 TurretCount = 192;
    BTB::Design::FDesignDocument Design;
    // 15 generators cover 192 turrets at 300 W standard demand each; all sit inside the relay's box range.
    for (int32 Generator = 0; Generator < 15; ++Generator)
    {
        AddFixturePart(Design, *Parts.Generator, FString::Printf(TEXT("generator-%d"), Generator),
            FVector(-300.0 - 40.0 * Generator, 0, 0));
    }
    AddFixturePart(Design, *Parts.Relay, TEXT("relay"), FVector(0, 0, 0));
    for (int32 Turret = 0; Turret < TurretCount; ++Turret)
    {
        AddFixturePart(Design, *Parts.Turret, FString::Printf(TEXT("turret-%d"), Turret), FVector(0, 0, 0));
    }
    ABTBStructureActor* Structure = SpawnFixtureStructure(*World, Catalog, Design, *Mesh, Material, Error);
    if (!TestNotNull(TEXT("The 192-turret structure spawns and powers every emplacement"), Structure))
    {
        AddError(Error);
        return false;
    }
    ON_SCOPE_EXIT { Structure->Destroy(); };
    const double T0 = World->GetTimeSeconds();
    TestEqual(TEXT("All 192 Turret modules register as emplacements"), Structure->GetEmplacementCount(), TurretCount);

    FString TargetError;
    ABTBVehicle* Target = SpawnCockpitTarget(*World, Catalog, *Parts.Cockpit, FVector(2800, 0, 65), TargetError);
    if (!TestNotNull(TEXT("The pool target spawns"), Target))
    {
        AddError(TargetError);
        return false;
    }
    // Keep the target alive for every volley; this fixture only measures firing cadence and beams.
    Target->GetDamageModel().ScaleDurability(10000.0f);
    const float DurabilityBefore = Target->GetDamageModel().GetTotalDurability();
    UBTBSalvageSession* Salvage = NewObject<UBTBSalvageSession>(Structure);
    TArray<ABTBVehicle*> Hostiles = {Target};

    int32 TotalVolleys = 0;
    int32 MaxVolleysPerFrame = 0;
    int32 PeakActive = 0;
    int32 PoolAtPeak = 0;
    int32 FirstFrameVolleys = 0;
    constexpr int32 Frames = 61;
    constexpr double FrameSeconds = 1.0 / 60.0;
    for (int32 Frame = 0; Frame < Frames; ++Frame)
    {
        const int32 Before = Structure->GetEmplacementVolleyCount();
        Structure->ServiceModules(T0 + Frame * FrameSeconds, Hostiles, *Salvage);
        const int32 FiredNow = Structure->GetEmplacementVolleyCount() - Before;
        if (Frame == 0)
        {
            FirstFrameVolleys = FiredNow;
        }
        MaxVolleysPerFrame = FMath::Max(MaxVolleysPerFrame, FiredNow);
        TotalVolleys += FiredNow;
        if (bRenderLasers)
        {
            LaserEffects->Tick(static_cast<float>(FrameSeconds));
            const int32 Active = LaserEffects->GetActiveCount();
            if (Active > PeakActive)
            {
                PeakActive = Active;
                PoolAtPeak = LaserEffects->GetPoolSize();
            }
        }
    }
    const int32 PoolSize = bRenderLasers ? LaserEffects->GetPoolSize() : 0;
    const int32 PoolBudget = Profile ? Profile->LaserPoolBudget : 0;
    AddInfo(FString::Printf(
        TEXT("192-turret battery over 1.0 s: %d volleys, first frame %d, max %d/frame, peak active %d, "
             "pool %d (at peak %d), budget %d, target damage %.0f"),
        TotalVolleys, FirstFrameVolleys, MaxVolleysPerFrame, PeakActive, PoolSize, PoolAtPeak, PoolBudget,
        DurabilityBefore - Target->GetDamageModel().GetTotalDurability()));
    TestEqual(TEXT("Every turret fires twice in one second (the first also fires at frame 60)"), TotalVolleys, 385);
    TestEqual(TEXT("The opening frame fires only the first phase"), FirstFrameVolleys, 1);
    TestTrue(TEXT("Stagger keeps per-frame volleys bounded instead of firing 192 turrets at once"),
        MaxVolleysPerFrame > 0 && MaxVolleysPerFrame <= 8);
    TestTrue(TEXT("Every volley damages the target through the shared impact path"),
        Target->GetDamageModel().GetTotalDurability() < DurabilityBefore);
    if (bRenderLasers)
    {
        TestTrue(TEXT("Battery peak active beams match the staggered duty cycle (~90) rather than 192"),
            PeakActive >= 80 && PeakActive <= 110);
        // Slots allocate lazily and are reused after a beam expires; unique emplacement keys stop live
        // shots from overwriting each other. The pool therefore needs the staggered working set (~96),
        // not one permanent slot per turret, and stays far below a 192-beam simultaneous volley.
        TestTrue(TEXT("The staggered battery working set stays bounded instead of needing 192 live slots"),
            PoolSize >= 80 && PoolSize <= 128 && PoolAtPeak <= PoolSize);
        TestTrue(TEXT("The configured budget covers the battery with headroom, so no oldest-shot overwrite occurs"),
            PoolBudget >= TurretCount && PoolSize < PoolBudget);
        LaserEffects->Tick(1.0f);
        TestEqual(TEXT("All battery beams expire after the volley stops"), LaserEffects->GetActiveCount(), 0);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBStructureEmplacementExamplesTest, "BTB.Editor.StructureEmplacementExamples",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBStructureEmplacementExamplesTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("The editor world hosts the structure examples"), World))
    {
        return false;
    }
    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!TestTrue(TEXT("Load the production part catalog"), BTB::Design::LoadPartCatalog(Catalog, Error)))
    {
        AddError(Error);
        return false;
    }
    int32 BuildingCount = 0;
    int32 NonOutpostBuildings = 0;
    for (int32 FolderIndex = 0; FolderIndex < 2; ++FolderIndex)
    {
        const bool bBase = FolderIndex == 1;
        const FString Root = FPaths::ProjectContentDir() / TEXT("Demo") / ExampleFolder(bBase);
        TArray<FString> Files;
        IFileManager::Get().FindFiles(Files, *(Root / TEXT("*.json")), true, false);
        Files.Sort();
        TestTrue(FString::Printf(TEXT("%s examples exist"), ExampleFolder(bBase)), !Files.IsEmpty());
        for (const FString& File : Files)
        {
            BTB::Design::FDesignDocument Design;
            if (!TestTrue(File, BTB::Design::FDesignStore::Load(Root / File, Catalog, Design, Error)))
            {
                AddError(File + TEXT(" ") + Error);
                continue;
            }
            int32 Turrets = 0;
            int32 RepairBots = 0;
            int32 CollectionBots = 0;
            float HighestTurretM = 0.0f;
            for (const BTB::Design::FDesignPart& Part : Design.Parts)
            {
                Turrets += Part.bTurret ? 1 : 0;
                RepairBots += Part.ResourcePath.EndsWith(TEXT("/RepairBotContianer.prefab")) ? 1 : 0;
                CollectionBots += Part.ResourcePath.EndsWith(TEXT("/CollectionBotContainer.prefab")) ? 1 : 0;
                if (Part.bTurret)
                {
                    HighestTurretM = FMath::Max(HighestTurretM,
                        static_cast<float>(Part.LocalTransform.GetLocation().Z / 100.0));
                }
            }
            const int32 MinimumTurrets = bBase ? 192 : 48;
            const int32 MinimumBots = bBase ? 168 : 42;
            TestTrue(FString::Printf(TEXT("%s meets the V4 defense scale (>=%d turrets)"), *File, MinimumTurrets),
                Turrets >= MinimumTurrets);
            TestTrue(FString::Printf(TEXT("%s meets the V4 service scale (>=%d repair and collection bots)"), *File, MinimumBots),
                RepairBots >= MinimumBots && CollectionBots >= MinimumBots);
            if (!bBase)
            {
                ++BuildingCount;
                NonOutpostBuildings += Design.bOutpost ? 0 : 1;
            }

            const FString StructureLabel = File + TEXT(" structure actor");
            ABTBStructureActor* Structure = World->SpawnActor<ABTBStructureActor>(FVector::ZeroVector, FRotator::ZeroRotator);
            if (!TestNotNull(*StructureLabel, Structure))
            {
                continue;
            }
            ON_SCOPE_EXIT { Structure->Destroy(); };
            if (!TestTrue(FString::Printf(TEXT("%s configures its power graph"), *File),
                Structure->ConfigureRepairBays(Design, Catalog, nullptr, Error)))
            {
                AddError(File + TEXT(" ") + Error);
                continue;
            }
            TestEqual(FString::Printf(TEXT("%s registers every Turret module as an emplacement"), *File),
                Structure->GetEmplacementCount(), Turrets);
            TestFalse(FString::Printf(TEXT("%s defaults to hostile emplacements"), *File),
                Structure->IsEmplacementFriendly());
            TestTrue(FString::Printf(TEXT("%s hostile emplacements use the vehicle laser color"), *File),
                IsHostileLaserColor(Structure->GetEmplacementLaserColor()));
            Structure->SetEmplacementFriendly(true);
            TestTrue(FString::Printf(TEXT("%s friendly emplacements use the defender color"), *File),
                Structure->IsEmplacementFriendly() && IsFriendlyLaserColor(Structure->GetEmplacementLaserColor()));
            AddInfo(FString::Printf(
                TEXT("%s: blocks=%d turrets=%d emplacements=%d repair=%d collection=%d outpost=%d highestTurret=%.1fm"),
                *File, Design.Parts.Num(), Turrets, Structure->GetEmplacementCount(), RepairBots, CollectionBots,
                Design.bOutpost ? 1 : 0, HighestTurretM));
        }
    }
    TestTrue(TEXT("All six Building examples register their emplacements"), BuildingCount >= 6);
    AddInfo(FString::Printf(TEXT("Building examples without a garrison: %d"), NonOutpostBuildings));
    TestTrue(TEXT("At least one emplacement-armed Building example has no garrison (the exploration gap case)"),
        NonOutpostBuildings >= 1);
    return true;
}
#endif
