// Exercises real cockpit damage against an authored base or streamed building.
#include "StructureBlastSmoke.h"

#include "Design/Parts/PartCatalog.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Siege/BTBStructureActor.h"
#include "Sim/BTBVehicle.h"
#include "TimerManager.h"
#include "Weather/BTBMeteor.h"
#include "Weather/WeatherDirector.h"

namespace BTB::Tests
{
static bool CheckPartBlast(ABTBStructureActor& Structure, bool bNonCockpit, FString& OutError)
{
    BTB::Design::FDesignCatalog Catalog;
    if (!BTB::Design::LoadPartCatalog(Catalog, OutError))
    {
        return false;
    }
    const auto* Cockpit = Catalog.FindByPredicate([](const auto& Part)
    {
        return Part.bCockpit && Part.Explosion.bEnabled && Part.Explosion.RadiusCm >= 1000.0;
    });
    if (!Cockpit || Structure.GetModuleCount() < 2)
    {
        OutError = TEXT("The smoke requires an explosive cockpit and a multi-module structure.");
        return false;
    }
    const auto* Explosive = Cockpit;
    if (bNonCockpit)
    {
        Explosive = Catalog.FindByPredicate([](const auto& Part)
        {
            return !Part.bCockpit && Part.Explosion.bEnabled && Part.Explosion.RadiusCm > 0.0;
        });
        if (!Explosive)
        {
            // The default catalog may only enable cockpits. Exercise the same asset setting on a probe block.
            const auto Explosion = Cockpit->Explosion;
            auto& Block = *Catalog.FindByPredicate([](const auto& Part)
            {
                return !Part.bCockpit && Part.GridSizeCells == FIntVector(1);
            });
            Block.Explosion = Explosion;
            Block.Explosion.TerrainEnergy = 0.0f;
            Explosive = &Block;
        }
    }
    BTB::Design::FDesignDocument Design;
    auto& Part = Design.Parts.AddDefaulted_GetRef();
    Part.Id = TEXT("packaged-blast-probe");
    Part.TypeId = Explosive->Id;
    Part.LocalTransform.SetScale3D(FVector(Explosive->GridSizeCells));
    FActorSpawnParameters Spawn;
    Spawn.OverrideLevel = Structure.GetLevel();
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FVector Origin = Structure.GetModuleWorldTransform(0).GetLocation();
    auto* Probe = Structure.GetWorld()->SpawnActor<ABTBVehicle>(Origin, FRotator::ZeroRotator, Spawn);
    if (!Probe)
    {
        OutError = TEXT("Could not spawn the cockpit probe.");
        return false;
    }
    if (!Probe->InitializeFromDesign(Design, Catalog, OutError))
    {
        Probe->Destroy();
        return false;
    }
    Probe->ApplyWeaponHit(Probe->GetPartWorldTransform(0).GetLocation(), 1.0e6f,
        Structure.GetWorld()->GetTimeSeconds());
    Probe->Tick(0.0f);
    const bool bBurst = !Probe->IsPartAlive(0);
    Probe->Destroy();
    TArray<int32> Broken;
    Structure.CaptureBrokenContacts(Broken);
    UE_LOG(LogTemp, Display, TEXT("BTBStructureBlastSmoke: source=%s destroyed=%d brokenContacts=%d"),
        bNonCockpit ? TEXT("NonCockpit") : TEXT("Cockpit"), bBurst, Broken.Num());
    if (!bBurst || Broken.IsEmpty())
    {
        OutError = TEXT("The part blast did not sever a structure connector.");
        return false;
    }
    return true;
}

void RunStructureBlastSmoke(ABTBStructureActor& Structure, TFunction<void(bool, const FString&)> Report)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("BTBBlastMeteor")))
    {
        FString Error;
        const bool bPassed = CheckPartBlast(Structure,
            FParse::Param(FCommandLine::Get(), TEXT("BTBBlastNonCockpit")), Error);
        Report(bPassed, Error);
        return;
    }

    UWorld& World = *Structure.GetWorld();
    const FBox Bounds = Structure.GetComponentsBoundingBox();
    FVector Start = Structure.GetModuleWorldTransform(0).GetLocation();
    Start.Z = Bounds.Max.Z + 1000.0;
    FHitResult Target;
    if (!World.LineTraceSingleByChannel(Target, Start, FVector(Start.X, Start.Y, Bounds.Min.Z - 100.0),
        ECC_Visibility) || Target.GetActor() != &Structure)
    {
        Report(false, TEXT("No clear trajectory to the structure."));
        return;
    }

    BTB::Weather::FMeteorSpawn Spawn;
    Spawn.Scale = 1.6f;
    Spawn.MassKg = 104.0f;
    Spawn.VelocityCmPerSec = FVector(0, 0, -4500);
    Spawn.LaunchCm = Target.ImpactPoint + FVector(0, 0, 1000);
    FActorSpawnParameters Params;
    Params.OverrideLevel = Structure.GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Meteor = World.SpawnActor<ABTBMeteor>(Spawn.LaunchCm, FRotator::ZeroRotator, Params);
    if (!Meteor)
    {
        Report(false, TEXT("Could not launch the meteor."));
        return;
    }
    Meteor->Initialize(Spawn, 5.0f);
    TArray<float> OriginalHealth;
    Structure.CaptureModuleHealth(OriginalHealth);
    FTimerHandle Timer;
    World.GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(&Structure,
        [&Structure, Meteor = TWeakObjectPtr<ABTBMeteor>(Meteor), OriginalHealth = MoveTemp(OriginalHealth),
            Report = MoveTemp(Report)]()
        {
            TArray<float> Health;
            TArray<int32> Broken;
            Structure.CaptureModuleHealth(Health);
            Structure.CaptureBrokenContacts(Broken);
            const bool bImpacted = Meteor.IsValid() && Meteor->HasImpacted();
            // Unconfigured environment blasts damage modules, but do not roll authored joint cuts.
            bool bDamaged = false;
            for (int32 I = 0; I < Health.Num() && OriginalHealth.IsValidIndex(I); ++I)
            {
                bDamaged |= Health[I] < OriginalHealth[I];
            }
            UE_LOG(LogTemp, Display,
                TEXT("BTBStructureBlastSmoke: source=Meteor impacted=%d damaged=%d brokenContacts=%d"),
                bImpacted, bDamaged, Broken.Num());
            const bool bPassed = bImpacted && bDamaged && Health.Num() == OriginalHealth.Num() && Broken.IsEmpty();
            Report(bPassed, bPassed ? FString() : TEXT("Expected meteor damage without authored connector cuts."));
        }), 1.25f, false);
}
}
