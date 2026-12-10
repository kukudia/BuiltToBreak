// Exercises real cockpit damage against an authored base or streamed building.
#include "StructureBlastSmoke.h"

#include "Design/Parts/PartCatalog.h"
#include "Engine/World.h"
#include "Siege/BTBStructureActor.h"
#include "Sim/BTBVehicle.h"

namespace BTB::Tests
{
bool CheckStructureBlast(ABTBStructureActor& Structure, FString& OutError)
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
    BTB::Design::FDesignDocument Design;
    auto& Part = Design.Parts.AddDefaulted_GetRef();
    Part.Id = TEXT("packaged-blast-probe");
    Part.TypeId = Cockpit->Id;
    Part.LocalTransform.SetScale3D(FVector(Cockpit->GridSizeCells));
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
    Probe->ApplyWeaponHit(Probe->GetCockpitLocation(), 1.0e6f, Structure.GetWorld()->GetTimeSeconds());
    Probe->ReleaseDestroyedHull();
    const bool bBurst = Probe->IsCockpitDestroyed();
    Probe->Destroy();
    TArray<int32> Broken;
    Structure.CaptureBrokenContacts(Broken);
    UE_LOG(LogTemp, Display, TEXT("BTBStructureBlastSmoke: structure=%s cockpitDestroyed=%d brokenContacts=%d"),
        *Structure.GetName(), bBurst, Broken.Num());
    if (!bBurst || Broken.IsEmpty())
    {
        OutError = TEXT("The cockpit blast did not sever a structure connector.");
        return false;
    }
    return true;
}
}
