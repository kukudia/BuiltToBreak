// Moves streamed outpost guards between parked meshes, live vehicles and saved in-session state.
#include "World/BTBWorldStage.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DrawDebugHelpers.h"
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

void DrawOutpostShot(const UWorld& World, const FVector& Start, const FVector& End, bool bPlayer)
{
    DrawDebugLine(&World, Start, End, bPlayer ? FColor::Cyan : FColor::Orange, false, 0.12f, 0, 2.5f);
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
        return {};
    }
    const auto& Design = BuildingLibrary.GetTemplates()[Nearest->Site.TemplateIndex].Design;
    FBTBOutpostStatus Status;
    Status.Name = Design.Id;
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
    View.PreferredRangeCm = 4700;
    View.FireRangeCm = FireDistanceCm;
    View.TimeSeconds = Now;
    View.Slot = Slot;
    const auto Command = BTB::AI::FFleetPilot::Evaluate(View);
    Ship.ApplyInputFrame(Command.Frame, Command.ViewYawDegrees);
    if (FVector::DistSquared(View.LocationCm, View.TargetLocationCm) > FMath::Square(FireDistanceCm))
    {
        for (int32 Index = 0; Index < Ship.GetTurretMountsLocal().Num(); ++Index)
        {
            Ship.SetTurretTargetAvailable(Index, false);
        }
        return;
    }
    if (Now < Guard.NextShotAt)
    {
        return;
    }
    Guard.NextShotAt = Now + 0.3;
    for (int32 Index = 0; Index < Ship.GetTurretMountsLocal().Num(); ++Index)
    {
        FVector Start;
        if (!Ship.TryGetTurretWorldLocation(Index, Start))
        {
            continue;
        }
        FHitResult Hit;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBOutpostTurret), false, &Ship);
        const bool bVisible = GetWorld()->LineTraceSingleByChannel(Hit, Start, View.TargetLocationCm,
            ECC_Visibility, Query) && Hit.GetActor() == &Player;
        if (Ship.SetTurretTargetAvailable(Index, bVisible) && bVisible)
        {
            DrawOutpostShot(*GetWorld(), Start, Hit.ImpactPoint, false);
            Player.ApplyWeaponHit(Hit.ImpactPoint, 24.0f, Now);
        }
    }
}

void ABTBWorldStage::FireExplorationTurrets(ABTBVehicle& Player, const FVector& ViewOrigin,
    const FVector& ViewDirection, bool bTriggerHeld)
{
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
    bool bFired = false;
    for (int32 Index = 0; Index < Player.GetTurretMountsLocal().Num(); ++Index)
    {
        FVector Start;
        if (!Player.TryGetTurretWorldLocation(Index, Start))
        {
            continue;
        }
        FHitResult Hit;
        // Aim at the same surface from each mount. Extending the endpoint avoids a grazing
        // intersection being lost to the trace's floating point end tolerance.
        const FVector ToAim = Aim.ImpactPoint - Start;
        const bool bTarget = bValidAim && ToAim.SizeSquared() <= FMath::Square(FireDistanceCm) &&
            World.LineTraceSingleByChannel(Hit, Start, Aim.ImpactPoint + ToAim.GetSafeNormal() * 5.0,
                ECC_Visibility, Query) && Hit.GetActor() == Aim.GetActor();
        if (!Player.SetTurretTargetAvailable(Index, bTarget) || Now < NextPlayerShotAt || !bTarget)
        {
            continue;
        }
        bFired = true;
        DrawOutpostShot(World, Start, Hit.ImpactPoint, true);
        if (auto* Enemy = Cast<ABTBVehicle>(Hit.GetActor()))
        {
            if (!Enemy->IsCockpitDestroyed())
            {
                Enemy->ApplyWeaponHit(Hit.ImpactPoint, 24.0f, Now);
            }
        }
        else if (auto* Target = Cast<ABTBStructureActor>(Hit.GetActor()); Target && Hit.GetComponent())
        {
            Target->ApplyModuleDamage(*Hit.GetComponent(), 24.0f);
        }
        else if (const auto* Column = Cast<ABTBWorldColumnActor>(Hit.GetActor());
            Column && Column->GetOwner() == this)
        {
            // Move just inside the struck face so the radius reaches the struck voxel's centre.
            const double Cell = Settings.CellSizeCm;
            DamageTerrainSphere(Hit.ImpactPoint - Hit.ImpactNormal * Cell * 0.1, Cell * 0.85, 24.0f,
                /*bDamageBuildings=*/false);
        }
    }
    if (bFired)
    {
        NextPlayerShotAt = Now + 0.3;
    }
}

void ABTBWorldStage::TickOutposts(double Now)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_TickOutposts);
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
