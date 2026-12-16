// Dispatches blasts across standalone Siege and the streamed Exploration/Siege modes.
#include "BTBEnvironmentBlast.h"

#include "BTBAudioSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Siege/BTBSiegeGameMode.h"
#include "Siege/BTBSiegeStage.h"
#include "VFX/BTBWorldVfx.h"
#include "World/BTBWorldStage.h"

void BTB::Gameplay::ApplyEnvironmentBlast(AActor& Source, const FVector& Origin, double Radius, double Damage,
    bool bPlayEffect, const FDesignExplosionDefinition* Explosion)
{
    const UWorld* World = Source.GetWorld();
    if (auto* Vfx = World->GetSubsystem<UBTBWorldVfx>(); Vfx && bPlayEffect)
    {
        Vfx->PlayExplosion(Origin, false);
    }
    if (bPlayEffect && World->GetGameInstance())
    {
        if (auto* Audio = World->GetGameInstance()->GetSubsystem<UBTBAudioSubsystem>())
        {
            Audio->PlaySfx(BTB::Audio::EBTBSfx::Explosion, Origin, false, 0.65f);
        }
    }
    const auto* WorldMode = World->GetAuthGameMode<ABTBWorldGameMode>();
    const auto* SiegeMode = World->GetAuthGameMode<ABTBSiegeGameMode>();
    auto* Siege = WorldMode ? WorldMode->GetSiegeStage() : SiegeMode ? SiegeMode->GetStage() : nullptr;
    if (!IsValid(Siege))
    {
        Siege = Cast<ABTBSiegeStage>(Source.GetOwner());
    }
    if (IsValid(Siege))
    {
        Siege->DamageTerrainSphere(Origin, Radius, Damage);
        Siege->DamageBaseSphere(Origin, Radius, Damage, Explosion);
    }
    else if (auto* Stage = WorldMode ? WorldMode->GetStage() : nullptr; IsValid(Stage))
    {
        Stage->DamageTerrainSphere(Origin, Radius, Damage);
        Stage->DamageBuildingsSphere(Origin, Radius, Damage, Explosion);
    }
}
