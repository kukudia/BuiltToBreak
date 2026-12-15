// Moves streamed outpost guards between parked meshes, live vehicles and saved in-session state.
#include "World/BTBWorldStage.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Salvage/BTBSalvageSession.h"
#include "Siege/BTBStructureActor.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "Sim/FleetPilot.h"
#include "World/BTBWorldColumnActor.h"

namespace
{
constexpr double WakeDistanceCm = 16000;
constexpr double SleepDistanceCm = 18000;
constexpr double FireDistanceCm = 6500;
constexpr int32 MaxLiveGuards = 16;

FString GetHostileName(const ABTBVehicle& Ship)
{
    const FString& DesignId = Ship.GetDesign().Id;
    return DesignId.IsEmpty() ? FString(TEXT("Patrol")) : DesignId;
}
}

void ABTBWorldStage::GatherNameplateTargets(TArray<FBTBNameplateTarget>& OutTargets) const
{
    const auto AddLive = [&OutTargets](const ABTBVehicle* Ship)
    {
        if (IsValid(Ship) && !Ship->IsCockpitDestroyed())
        {
            OutTargets.Add({Ship, GetHostileName(*Ship)});
        }
    };
    for (const FIntPoint Column : OutpostColumns)
    {
        for (const auto& Guard : StreamedBuildings.FindChecked(Column).Garrison)
        {
            AddLive(Guard.Unit.Get());
        }
    }
    if (!bFarPatrolAbstracted)
    {
        for (const ABTBVehicle* Ship : FarPatrol)
        {
            AddLive(Ship);
        }
    }
}

void ABTBWorldStage::RegisterOutpost(FStreamedBuilding& Entry, const BTB::Design::FDesignDocument& Design)
{
    if (!Design.bOutpost || !Design.Outpost.IsSet())
    {
        return;
    }
    for (const auto& Defender : Design.Outpost->Defenders)
    {
        FOutpostGuard& Guard = Entry.Garrison.AddDefaulted_GetRef();
        Guard.Design.Id = Defender.Id;
        Guard.Design.Parts = Defender.Parts;
        const FTransform Local(FRotator(0, Defender.YawDegrees, 0), Defender.DeploymentCm);
        Guard.InitialPose = Local * Entry.Site.BuildingToWorld;
        BTB::Assembly::FShipBody Body;
        FString Error;
        if (BTB::Assembly::FShipBody::Build(Guard.Design, BuildingCatalog, Body, Error))
        {
            Guard.LocalBounds = Body.BoundsCm;
        }
        else
        {
            Guard.bSpawnFailed = true;
            UE_LOG(LogTemp, Warning, TEXT("Exploration garrison rejected: %s"), *Error);
        }
    }
}

ABTBVehicle* ABTBWorldStage::FindActiveOutpostDefender(FIntPoint Column, int32 Index) const
{
    const auto* Entry = StreamedBuildings.Find(Column);
    return Entry && Entry->Garrison.IsValidIndex(Index) ? Entry->Garrison[Index].Unit.Get() : nullptr;
}

bool ABTBWorldStage::IsOutpostDefenderParked(FIntPoint Column, int32 Index) const
{
    const auto* Entry = StreamedBuildings.Find(Column);
    return Entry && Entry->Garrison.IsValidIndex(Index) && Entry->Garrison[Index].Parked.IsValid();
}

TOptional<FBTBOutpostStatus> ABTBWorldStage::GetNearestOutpostStatus() const
{
    double NearestDistance = FMath::Square(22500.0);
    const FStreamedBuilding* Nearest = nullptr;
    for (const FIntPoint Column : OutpostColumns)
    {
        const auto& Entry = StreamedBuildings.FindChecked(Column);
        const double Distance = FVector::DistSquared(Focus, Entry.Site.BuildingToWorld.GetLocation());
        if (Distance < NearestDistance)
        {
            NearestDistance = Distance;
            Nearest = &Entry;
        }
    }
    if (!Nearest)
    {
        TOptional<FBTBOutpostStatus> Result;
        for (const auto& Site : SurveyedOutposts)
        {
            const FVector Location = Site.BuildingToWorld.GetLocation();
            const double Distance = FVector::Distance(Focus, Location);
            if (Result && Result->DistanceCm <= Distance)
            {
                continue;
            }
            const auto& Template = BuildingLibrary.GetTemplates()[Site.TemplateIndex].Design;
            auto& Target = Result.Emplace();
            Target.Location = Location;
            Target.DistanceCm = Distance;
            Target.Name = Template.Id;
            Target.Total = Target.Remaining = Template.Outpost->Defenders.Num();
            for (const auto& Part : Template.Parts)
            {
                Target.Emplacements += Part.bTurret;
            }
        }
        return Result;
    }
    const auto& Design = BuildingLibrary.GetTemplates()[Nearest->Site.TemplateIndex].Design;
    FBTBOutpostStatus Status;
    Status.Name = Design.Id;
    Status.Location = Nearest->Site.BuildingToWorld.GetLocation();
    Status.DistanceCm = FMath::Sqrt(NearestDistance);
    Status.Total = Nearest->Garrison.Num();
    for (const auto& Guard : Nearest->Garrison)
    {
        Status.Remaining += !Guard.bDefeated;
    }
    const auto* Actor = Nearest->Actor.Get();
    for (int32 Index = 0; Index < Design.Parts.Num(); ++Index)
    {
        const bool bAlive = Nearest->bReady && Actor ? Actor->IsModuleAlive(Index) :
            !Nearest->Health.IsValidIndex(Index) || Nearest->Health[Index] > 0.0f;
        Status.Emplacements += Design.Parts[Index].bTurret && bAlive;
    }
    return Status;
}

void ABTBWorldStage::UpdateParkedGuard(FOutpostGuard& Guard, const FTransform& Pose, bool bVisible)
{
    if (!bVisible)
    {
        if (auto* Parked = Guard.Parked.Get())
        {
            Parked->DestroyComponent();
            Guard.Parked.Reset();
        }
        return;
    }
    if (Guard.Parked.IsValid())
    {
        return;
    }
    auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Mesh)
    {
        return;
    }
    auto* Parked = NewObject<UInstancedStaticMeshComponent>(this);
    Parked->SetStaticMesh(Mesh);
    Parked->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Parked->SetGenerateOverlapEvents(false);
    Parked->SetWorldTransform(Pose);
    for (const auto& Part : Guard.Design.Parts)
    {
        Parked->AddInstance(Part.LocalTransform);
    }
    AddInstanceComponent(Parked);
    Parked->RegisterComponent();
    Guard.Parked = Parked;
}

bool ABTBWorldStage::TryActivateGuard(FOutpostGuard& Guard, const FTransform& Pose)
{
    FTransform Adjusted = Pose;
    const FBox Bounds = Guard.LocalBounds.TransformBy(Pose);
    const FIntVector Min = LocationToCell(Bounds.Min);
    const FIntVector Max = LocationToCell(Bounds.Max);
    double SurfaceCm = -TNumericLimits<double>::Max();
    for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
    {
        for (int32 X = Min.X; X <= Max.X; ++X)
        {
            const int32 SurfaceZ = GetSurfaceZAt(X, Y);
            if (SurfaceZ != INDEX_NONE)
            {
                SurfaceCm = FMath::Max(SurfaceCm, (SurfaceZ + 1.0) * Settings.CellSizeCm);
            }
        }
    }
    Adjusted.AddToTranslation(FVector(0, 0, FMath::Max(0.0, SurfaceCm + 40.0 - Bounds.Min.Z)));
    FActorSpawnParameters Spawn;
    Spawn.Owner = this;
    Spawn.OverrideLevel = GetLevel();
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABTBVehicle* Ship = GetWorld()->SpawnActor<ABTBVehicle>(ABTBVehicle::StaticClass(), Adjusted, Spawn);
    if (!Ship)
    {
        return false;
    }
    Ship->bIsPlayerVehicle = false;
    FString Error;
    if (!Ship->InitializeFromDesign(Guard.Design, BuildingCatalog, Error))
    {
        UE_LOG(LogTemp, Warning, TEXT("Exploration garrison could not deploy: %s"), *Error);
        Ship->Destroy();
        Guard.bSpawnFailed = true;
        return false;
    }
    auto& Damage = Ship->GetDamageModel();
    for (int32 Index = 0; Index < Guard.Health.Num(); ++Index)
    {
        Damage.ApplyDamage(Index, Damage.GetMaxDurability(Index) - Guard.Health[Index], GetWorld()->GetTimeSeconds());
    }
    Ship->SetHoverRequested(true);
    Ship->GetHull()->SetPhysicsLinearVelocity(Guard.LinearVelocity);
    Ship->GetHull()->SetPhysicsAngularVelocityInRadians(Guard.AngularVelocity);
    Salvage->WatchEnemy(*Ship);
    Guard.Unit = Ship;
    return true;
}

void ABTBWorldStage::HibernateGuard(FOutpostGuard& Guard)
{
    ABTBVehicle* Ship = Guard.Unit.Get();
    if (!Ship)
    {
        return;
    }
    Guard.DormantPose = Ship->GetActorTransform();
    if (const auto* Hull = Ship->GetHull())
    {
        Guard.LinearVelocity = Hull->GetPhysicsLinearVelocity();
        Guard.AngularVelocity = Hull->GetPhysicsAngularVelocityInRadians();
    }
    TArray<BTB::Design::FDesignPart> Parts;
    Guard.Health.Reset();
    for (int32 Index = 0; Index < Ship->GetDesign().Parts.Num(); ++Index)
    {
        if (Ship->IsPartAlive(Index) && !Ship->GetDamageModel().IsDestroyed(Index))
        {
            Parts.Add(Ship->GetDesign().Parts[Index]);
            Guard.Health.Add(Ship->GetDamageModel().GetDurability(Index));
        }
    }
    Guard.Design.Parts = MoveTemp(Parts);
    Guard.LocalBounds = FBox(ForceInit);
    for (const auto& Part : Guard.Design.Parts)
    {
        const FVector Extent = Part.LocalTransform.GetScale3D() * 50.0;
        Guard.LocalBounds += FBox(-Extent, Extent).TransformBy(
            FTransform(Part.LocalTransform.GetRotation(), Part.LocalTransform.GetLocation()));
    }
    Ship->Destroy();
    Guard.Unit.Reset();
}

void ABTBWorldStage::PilotGuard(FOutpostGuard& Guard, ABTBVehicle& Player, double Now, int32 Slot)
{
    ABTBVehicle& Ship = *Guard.Unit.Get();
    BTB::AI::FFleetUnitView View;
    View.LocationCm = Ship.GetActorLocation();
    View.TargetLocationCm = Player.GetCockpitLocation();
    View.PreferredRangeCm = 3600;
    View.FireRangeCm = FireDistanceCm;
    View.TimeSeconds = Now;
    View.Slot = Slot;
    Ship.ApplyAutonomousFlight(View, &Player);
    if (FVector::DistSquared(View.LocationCm, View.TargetLocationCm) > FMath::Square(FireDistanceCm))
    {
        for (int32 Index = 0; Index < Ship.GetTurretMountsLocal().Num(); ++Index)
        {
            Ship.SetTurretTargetAvailable(Index, false);
        }
        return;
    }
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_OutpostGuardTurrets);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBOutpostTurret), false, &Ship);
    for (int32 Index = 0; Index < Ship.GetTurretMountsLocal().Num(); ++Index)
    {
        FTransform Muzzle;
        if (!Ship.TryGetTurretMuzzle(Index, Muzzle))
        {
            Ship.SetTurretTargetAvailable(Index, false);
            continue;
        }
        FHitResult Hit;
        const double Range = Ship.GetTurretWeapon(Index).RangeCm;
        const bool bVisible = FVector::DistSquared(Muzzle.GetLocation(), View.TargetLocationCm) <= FMath::Square(Range) &&
            GetWorld()->LineTraceSingleByChannel(Hit, Muzzle.GetLocation(), View.TargetLocationCm,
            ECC_Visibility, Query) && Hit.GetActor() == &Player;
        if (!Ship.SetTurretTargetAvailable(Index, bVisible) ||
            !Ship.AimTurretAt(Index, Hit, Muzzle))
        {
            continue;
        }
        TurretFire.Fire(Ship, Index, Now, FLinearColor(1, 0.32f, 0.1f),
            [this](const FHitResult& Impact, float Damage, const FVector& Impulse)
            {
                if (auto* Target = Cast<ABTBVehicle>(Impact.GetActor()); Target && Target->bIsPlayerVehicle)
                {
                    Target->ApplyTurretImpact(Impact.ImpactPoint, Damage, GetWorld()->GetTimeSeconds(), Impulse);
                }
            });
    }
}

void ABTBWorldStage::FireExplorationTurrets(ABTBVehicle& Player, const FVector& ViewOrigin,
    const FVector& ViewDirection, bool bTriggerHeld)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_ExplorationPlayerTurrets);
    UWorld& World = *GetWorld();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBExplorationShot), false, &Player);
    FHitResult Aim;
    if (bTriggerHeld)
    {
        World.LineTraceSingleByChannel(Aim, ViewOrigin, ViewOrigin + ViewDirection * (FireDistanceCm * 2),
            ECC_Visibility, Query);
    }
    const auto* Vehicle = Cast<ABTBVehicle>(Aim.GetActor());
    const auto* Building = Cast<ABTBStructureActor>(Aim.GetActor());
    const auto* Terrain = Cast<ABTBWorldColumnActor>(Aim.GetActor());
    const bool bValidAim = (Vehicle && Vehicle->GetOwner() == this && !Vehicle->IsCockpitDestroyed()) ||
        (Building && Building->GetOwner() == this) || (Terrain && Terrain->GetOwner() == this);
    const double Now = World.GetTimeSeconds();
    for (int32 Index = 0; Index < Player.GetTurretMountsLocal().Num(); ++Index)
    {
        FTransform Muzzle;
        if (!bValidAim || !Player.TryGetTurretMuzzle(Index, Muzzle))
        {
            Player.SetTurretTargetAvailable(Index, false);
            continue;
        }
        FHitResult Hit;
        // Aim at the same surface from each mount. Extending the endpoint avoids a grazing
        // intersection being lost to the trace's floating point end tolerance.
        const FVector ToAim = Aim.ImpactPoint - Muzzle.GetLocation();
        const bool bTarget = ToAim.SizeSquared() <= FMath::Square(Player.GetTurretWeapon(Index).RangeCm) &&
            World.LineTraceSingleByChannel(Hit, Muzzle.GetLocation(), Aim.ImpactPoint + ToAim.GetSafeNormal() * 5.0,
                ECC_Visibility, Query) && Hit.GetActor() == Aim.GetActor();
        if (!Player.SetTurretTargetAvailable(Index, bTarget) ||
            !Player.AimTurretAt(Index, Hit, Muzzle))
        {
            continue;
        }
        TurretFire.Fire(Player, Index, Now, FLinearColor(0.1f, 0.85f, 1.0f),
            [this](const FHitResult& Impact, float Damage, const FVector& Impulse)
            {
                if (auto* Enemy = Cast<ABTBVehicle>(Impact.GetActor()))
                {
                    ApplyPlayerWeaponHit(*Enemy, Impact.ImpactPoint, Damage, GetWorld()->GetTimeSeconds(), Impulse);
                }
                else if (auto* Target = Cast<ABTBStructureActor>(Impact.GetActor());
                    Target && Target->GetOwner() == this && Impact.GetComponent())
                {
                    Target->ApplyModuleDamage(*Impact.GetComponent(), Damage);
                }
                else if (const auto* Column = Cast<ABTBWorldColumnActor>(Impact.GetActor());
                    Column && Column->GetOwner() == this)
                {
                    // Move just inside the struck face so the radius reaches the struck voxel's centre.
                    const double Cell = Settings.CellSizeCm;
                    DamageTerrainSphere(Impact.ImpactPoint - Impact.ImpactNormal * Cell * 0.1, Cell * 0.85, Damage);
                }
            });
    }
}

void ABTBWorldStage::ApplyPlayerWeaponHit(ABTBVehicle& Target, const FVector& HitPoint, float Damage, double Now,
    const FVector& Impulse)
{
    if (Target.GetOwner() != this || Target.bIsPlayerVehicle || Target.IsCockpitDestroyed())
    {
        return;
    }
    // Credit the hit that destroys the cockpit before streaming or salvage releases the ship.
    if (Target.ApplyTurretImpact(HitPoint, Damage, Now, Impulse) && Target.IsCockpitDestroyed())
    {
        PlayerKillNotices.Publish(GetHostileName(Target), TEXT("DESTROYED"));
        PlayerKillNotices.Advance(GetWorld()->GetRealTimeSeconds());
        CombatNotices.Insert({GetHostileName(Target), TEXT("PLAYER"), -1, GetWorld()->GetRealTimeSeconds()}, 0);
        if (CombatNotices.Num() > 5)
        {
            CombatNotices.Pop(EAllowShrinking::No);
        }
    }
}

void ABTBWorldStage::TickOutposts(double Now)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_TickOutposts);
    PlayerKillNotices.Advance(GetWorld()->GetRealTimeSeconds());
    auto* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>();
    ABTBVehicle* Player = Mode ? Mode->GetPlayerVehicle() : nullptr;
    if (!IsValid(Player) || Player->IsCockpitDestroyed())
    {
        return;
    }
    int32 ActiveCount = 0;
    for (const FIntPoint Column : OutpostColumns)
    {
        for (FOutpostGuard& Guard : StreamedBuildings.FindChecked(Column).Garrison)
        {
            if (auto* Ship = Guard.Unit.Get())
            {
                if (Ship->IsCockpitDestroyed())
                {
                    Guard.bDefeated = true;
                    Ship->ReleaseDestroyedHull();
                    Ship->Destroy();
                    Guard.Unit.Reset();
                }
                else if (FVector::DistSquared(Focus, Ship->GetActorLocation()) > FMath::Square(SleepDistanceCm) ||
                    !HasColumnActor(Session->WorldToColumn(Ship->GetActorLocation())))
                {
                    HibernateGuard(Guard);
                }
                else
                {
                    ++ActiveCount;
                }
            }
        }
    }
    // Every streamed building defends itself with its powered emplacements, including the examples
    // without a garrison. OutpostColumns still owns garrison deployment, parked copies and HUD status.
    ABTBVehicle* Hostiles[] = {Player};
    for (auto& Pair : StreamedBuildings)
    {
        FStreamedBuilding& Entry = Pair.Value;
        if (Entry.bReady)
        {
            if (ABTBStructureActor* Structure = Entry.Actor.Get())
            {
                Structure->ServiceModules(Now, Hostiles, *Salvage);
            }
        }
    }
    bool bSpawned = false;
    for (const FIntPoint Column : OutpostColumns)
    {
        auto& Entry = StreamedBuildings.FindChecked(Column);
        const auto& Definition = *BuildingLibrary.GetTemplates()[Entry.Site.TemplateIndex].Design.Outpost;
        const double SiteDistance = FVector::DistSquared(Focus, Entry.Site.BuildingToWorld.GetLocation());
        for (int32 Index = 0; Index < Entry.Garrison.Num(); ++Index)
        {
            FOutpostGuard& Guard = Entry.Garrison[Index];
            const FTransform& Pose = Guard.DormantPose.Get(Guard.InitialPose);
            const bool bInRange = FVector::DistSquared(Focus, Pose.GetLocation()) <= FMath::Square(WakeDistanceCm);
            const bool bCanDeploy = !Guard.bDefeated && !Guard.bSpawnFailed && (Entry.bReady || Guard.DormantPose.IsSet());
            const bool bGroundReady = bCanDeploy && !Guard.Unit.IsValid() &&
                (bInRange || Entry.bReady) && GetAreaReadiness(Guard.LocalBounds.TransformBy(Pose)) >= 1.0f;
            if (!bSpawned && ActiveCount < MaxLiveGuards && bGroundReady && bInRange &&
                (Guard.DormantPose.IsSet() || SiteDistance <= FMath::Square(Definition.ActivationDistanceCm)))
            {
                bSpawned = TryActivateGuard(Guard, Pose);
            }
            UpdateParkedGuard(Guard, Pose, bGroundReady && !Guard.Unit.IsValid());
            if (Guard.Unit.IsValid())
            {
                PilotGuard(Guard, *Player, Now, Index);
            }
        }
    }
}

void ABTBWorldStage::ClearOutposts()
{
    for (const FIntPoint Column : OutpostColumns)
    {
        for (FOutpostGuard& Guard : StreamedBuildings.FindChecked(Column).Garrison)
        {
            UpdateParkedGuard(Guard, Guard.InitialPose, false);
            if (auto* Ship = Guard.Unit.Get())
            {
                Ship->Destroy();
            }
        }
    }
    OutpostColumns.Reset();
}
