// Owns modular building damage/support, detached debris and powered repair presentation.
#include "Siege/BTBStructureActor.h"
#include "Algo/AllOf.h"
#include "Misc/ScopeExit.h"
#include "Components/BoxComponent.h"

#include "Siege/BTBStructureEmplacements.h"
#include "Build/PartArt.h"
#include "VFX/BTBDebrisSmoke.h"
#include "VFX/BTBWorldVfx.h"
#include "VFX/BTBDebrisDissolve.h"
#include "Bots/BTBRepairBot.h"
#include "Combat/DamageModel.h"
#include "Combat/ExplosionSeparation.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Build/BrickPacking.h"
#include "Sim/Presentation/VehicleVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gameplay/BTBEnvironmentBlast.h"
#include "Materials/MaterialInterface.h"
#include "Power/PowerNetwork.h"
#include "Siege/BTBSiegeIsland.h"
#include "Sim/BTBHullBody.h"
#include "TimerManager.h"

ABTBStructureActor::ABTBStructureActor()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FoundationOrigin")));
    // Structures fire the same FBTBTurretWeapon laser profile as vehicles, keeping fixed-defense
    // range and cadence (see BTBStructureEmplacements.h for the tuning rationale).
    EmplacementWeapon.RangeCm = BTB::Defense::StructureLaserRangeCm;
    EmplacementWeapon.Damage = BTB::Defense::StructureLaserDamage;
    EmplacementWeapon.Interval = BTB::Defense::StructureLaserIntervalSeconds;
    EmplacementKeyBase = BTB::Defense::AllocateStructureKeyBase();
}

void ABTBStructureActor::AddDesignModule(const BTB::Design::FDesignPart& Part,
    const BTB::Design::FDesignPartDefinition& Definition, float MaxHealth, bool bCore,
    UStaticMesh& CollisionMesh, UMaterialInterface* FallbackMaterial)
{
    const int32 Index = OrderedModules.Num();
    if (!bCore && Part.MaterialId.IsEmpty() && Definition.Mesh.IsNull() && BTB::Presentation::IsBasicBrick(Part))
    {
        FallbackMaterial = BTB::Presentation::HullFinish();
    }
    AddModule(Part.LocalTransform, MaxHealth, bCore, CollisionMesh, FallbackMaterial, Part.MaterialId);
    if (auto* Mesh = BTB::PartArt::LoadMesh(Definition))
    {
        AuthoredMeshes.Add(Index, Mesh);
    }
    else if (!Definition.Mesh.IsNull())
    {
        UE_LOG(LogTemp, Warning, TEXT("Design part %s cannot load %s"), *Definition.Id, *Definition.Mesh.ToString());
    }
}

FTransform ABTBStructureActor::VisualPose(int32 Index) const
{
    const auto& GridPose = OrderedModules[Index]->GetRelativeTransform();
    const auto* Mesh = AuthoredMeshes.FindRef(Index).Get();
    return Mesh ? BTB::PartArt::FitMesh(*Mesh, GridPose) : GridPose;
}

void ABTBStructureActor::AddModule(const FTransform& LocalPose, float MaxHealth, bool bCore, UStaticMesh& Mesh,
    UMaterialInterface* Material, const FString& MaterialId)
{
    auto* Component = NewObject<UStaticMeshComponent>(this);
    Component->SetCanEverAffectNavigation(false);
    Component->SetupAttachment(RootComponent);
    Component->SetRelativeTransform(LocalPose);
    Component->SetStaticMesh(&Mesh);
    Component->SetMaterial(0, Material);
    Component->SetCollisionProfileName(TEXT("BlockAll"));
    if (bCollectingBase && !bCore)
    {
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetHiddenInGame(true);
    }
    Component->SetNotifyRigidBodyCollision(true);
    Component->OnComponentHit.AddUniqueDynamic(this, &ABTBStructureActor::HandleModuleCollision);
    // During initial assembly the actor owns only the root, previous bricks and this brick.
    // Fall back to normal lookup if a Blueprint or a service added other components.
    {
        TGuardValue<bool> Guard(bOnlySceneComponents, !bCollectingBase && GetComponents().Num() == OrderedModules.Num() + 2);
        Component->RegisterComponent();
    }
    ModuleHealth.Add(Component, {MaxHealth, MaxHealth, OrderedModules.Num(), MaterialId});
    if (MaterialId == TEXT("glass"))
    {
        Component->SetCastShadow(false);
    }
    OrderedModules.Add(Component);
    LiveBounds.Reset();
    if (bCore)
    {
        Core = Component;
    }
}

UActorComponent* ABTBStructureActor::FindComponentByClass(TSubclassOf<UActorComponent> ComponentClass) const
{
    // UE Water asks for a buoyancy component on every physics create/destroy. Scanning
    // every brick for each request makes a large base quadratic in both directions.
    if (bOnlySceneComponents && ComponentClass && ComponentClass != UActorComponent::StaticClass() &&
        !ComponentClass->IsChildOf(USceneComponent::StaticClass()))
    {
        return nullptr;
    }
    return Super::FindComponentByClass(ComponentClass);
}

void ABTBStructureActor::UnregisterAllComponents(bool bForReregister)
{
    // Wear and visual batches can be present by teardown. Check the actual set once.
    const bool bSceneOnly = Algo::AllOf(GetComponents(), [](const UActorComponent* Component)
    {
        return !Component || Component->IsA<USceneComponent>();
    });
    TGuardValue<bool> Guard(bOnlySceneComponents, bSceneOnly);
    Super::UnregisterAllComponents(bForReregister);
}

UStaticMeshComponent* ABTBStructureActor::GetModuleComponent(int32 Index) const
{
    return OrderedModules.IsValidIndex(Index) ? OrderedModules[Index] : nullptr;
}

void ABTBStructureActor::HandleModuleCollision(UPrimitiveComponent* HitComponent, AActor* OtherActor,
    UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
    if (!OtherComponent || !OtherComponent->IsSimulatingPhysics() || NormalImpulse.ContainsNaN())
    {
        return;
    }
    const float Mass = OtherComponent->GetMass();
    if (!FMath::IsFinite(Mass) || Mass <= 0.0f)
    {
        return;
    }
    // Solver impulses survive the velocity change at impact; post-solver velocity can already be zero.
    const float Speed = static_cast<float>(NormalImpulse.Size()) / Mass;
    const float Damage = BTB::Combat::FImpactMath::DamageEnergyJoules(Mass, Speed, SafeCollisionSpeed) *
        CollisionDamagePerJoule;
    auto* Module = Cast<UStaticMeshComponent>(HitComponent);
    if (!Module)
    {
        FHitResult Surface = Hit;
        Surface.Component = HitComponent;
        Module = ResolveModuleHit(Surface);
    }
    if (!ModuleHealth.Contains(Module) || !FMath::IsFinite(Damage) || Damage <= 0.0f)
    {
        return;
    }
    const TWeakObjectPtr<UStaticMeshComponent> Target(Module);
    // Physics callbacks must finish before collision components and support ownership change.
    GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, Target, Damage]()
    {
        if (auto* Live = Target.Get())
        {
            ApplyModuleDamage(*Live, Damage);
        }
    }));
}

bool ABTBStructureActor::IsModuleAlive(int32 Index) const
{
    return OrderedModules.IsValidIndex(Index) && ModuleHealth.FindChecked(OrderedModules[Index]).Current > 0;
}

bool ABTBStructureActor::IsModuleRepairable(int32 Index) const
{
    if (!OrderedModules.IsValidIndex(Index))
    {
        return false;
    }
    const auto& Health = ModuleHealth.FindChecked(OrderedModules[Index]);
    return Health.Current > 0.0f && Health.Current < Health.Maximum;
}

FTransform ABTBStructureActor::GetModuleWorldTransform(int32 Index) const
{
    return OrderedModules[Index]->GetComponentTransform();
}

void ABTBStructureActor::RefreshModuleWear(int32 Index)
{
    auto* Module = OrderedModules[Index];
    const auto& Health = ModuleHealth.FindChecked(Module);
    UStaticMesh* Art = AuthoredMeshes.FindRef(Index).Get();
    BlockWear.Update(*this, Index, Art ? Art : Module->GetStaticMesh().Get(), VisualPose(Index),
        Health.Current, Health.Maximum);
}

void ABTBStructureActor::RepairLiveModule(int32 Index, float Amount)
{
    if (Amount > 0.0f && IsModuleRepairable(Index))
    {
        auto& Health = ModuleHealth.FindChecked(OrderedModules[Index]);
        Health.Current = FMath::Min(Health.Current + Amount, Health.Maximum);
        RefreshModuleWear(Index);
        // Repaired modules leave the bot target cache as soon as they reach full health.
        UpdateRepairableModule(Index);
    }
}

bool ABTBStructureActor::ConfigureRepairBays(const BTB::Design::FDesignDocument& Modules,
    const BTB::Design::FDesignCatalog& Catalog, TSubclassOf<ABTBRepairBot> BotClass, FString& OutError)
{
    using namespace BTB::Power;
    TArray<FPowerNode> Nodes;
    if (!FPowerNetwork::BuildNodes(Modules, Catalog, Nodes, OutError))
    {
        return false;
    }
    GridNodes = Nodes;
    for (auto& Node : GridNodes)
    {
        const auto& Part = Modules.Parts[Node.PartIndex];
        const auto* Definition = Catalog.FindByPredicate([&Part](const auto& Entry)
        {
            return Entry.Id.Equals(Part.TypeId, ESearchCase::CaseSensitive);
        });
        bRelayGrid |= Node.Role == EPowerRole::Relay;
        // Designs loaded through FDesignStore set Part.bTurret. Derive it from the catalog too so a
        // hand-built design or fixture cannot silently register a Turret as an ordinary load.
        if (Part.bTurret || (Definition && Definition->bTurret))
        {
            FEmplacement& Emplacement = Emplacements.AddDefaulted_GetRef();
            Emplacement.PartIndex = Node.PartIndex;
        }
        else if (Part.ResourcePath.EndsWith(TEXT("/CollectionBotContainer.prefab")))
        {
            Collectors.Add(Node.PartIndex);
        }
        else if (Part.ResourcePath.EndsWith(TEXT("Hold.prefab")))
        {
            Storage.Add(Node.PartIndex, FPaths::GetBaseFilename(Part.ResourcePath));
        }
        Node.bWorkRequested = Node.Role == EPowerRole::Load &&
            !Part.ResourcePath.EndsWith(TEXT("/RepairBotContianer.prefab"));
    }
    RefreshGrid();
    RepairBotClass = BotClass ? BotClass.Get() : ABTBRepairBot::StaticClass();
    for (int32 NodeIndex = 0; NodeIndex < Nodes.Num(); ++NodeIndex)
    {
        const auto& Node = Nodes[NodeIndex];
        if (Node.Role == EPowerRole::Generator)
        {
            RepairGenerators.Add(Node);
        }
        else if (Node.Role == EPowerRole::Load &&
            Modules.Parts[Node.PartIndex].ResourcePath.EndsWith(TEXT("/RepairBotContianer.prefab"), ESearchCase::IgnoreCase))
        {
            FRepairBay& Bay = RepairBays.AddDefaulted_GetRef();
            Bay.Load = Node;
            Bay.NodeIndex = NodeIndex;
        }
    }
    SpawnMissingRepairBots();
    InitializeEmplacementSchedule(GetWorld() ? static_cast<double>(GetWorld()->GetTimeSeconds()) : 0.0);
    return true;
}

void ABTBStructureActor::SpawnMissingRepairBots()
{
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.OverrideLevel = GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for (auto& Bay : RepairBays)
    {
        if (!Bay.Bot.IsValid() && IsModuleAlive(Bay.Load.PartIndex))
        {
            const FTransform Pose = GetModuleWorldTransform(Bay.Load.PartIndex);
            if (auto* Bot = GetWorld()->SpawnActor<ABTBRepairBot>(RepairBotClass.Get(), Pose, Params))
            {
                Bay.Bot = Bot;
                Bot->Initialize(*this, Bay.Load.PartIndex);
                Bot->SetActorTickEnabled(bRepairActive);
            }
        }
    }
}

void ABTBStructureActor::SetRepairActive(bool bActive)
{
    bRepairActive = bActive;
    for (auto& Bay : RepairBays)
    {
        if (auto* Bot = Bay.Bot.Get())
        {
            if (!bActive)
            {
                Bot->ResetToBay();
            }
            Bot->SetActorTickEnabled(bActive);
        }
    }
}

bool ABTBStructureActor::RequestRepairPower(int32 BayIndex, bool bRequested)
{
    auto* Bay = RepairBays.FindByPredicate([BayIndex](const auto& Entry) { return Entry.Load.PartIndex == BayIndex; });
    if (!Bay)
    {
        return false;
    }
    Bay->Load.bWorkRequested = bRequested && bRepairActive && IsModuleAlive(BayIndex);
    if (GridNodes.IsValidIndex(Bay->NodeIndex))
    {
        // Keep the grid node's request in sync in O(1); this is the only state RequestRepairPower changes.
        GridNodes[Bay->NodeIndex].bWorkRequested = Bay->Load.bWorkRequested;
    }
    if (!Bay->Load.bWorkRequested)
    {
        return false;
    }

    if (bRelayGrid)
    {
        // Repair bots request power every tick. Rebuild the power grid at most once per frame so dozens
        // of active bots cannot stall the game thread; a request made after this frame's rebuild is
        // picked up by the next frame's rebuild while the docked bot keeps retrying.
        if (LastGridRebuildFrame != GFrameCounter)
        {
            RefreshGrid();
        }
        return SupplyFor(BayIndex) > 0;
    }
    const float Fraction = GetRepairSupplyFraction();
    return Fraction > 0.0f && Fraction * FMath::Max3(0.0f, Bay->Load.MinWorkingPower, Bay->Load.StandardWorkingPower)
        >= Bay->Load.MinWorkingPower;
}

float ABTBStructureActor::GetRepairSupplyFraction() const
{
    // Allocate only among this base's active bays. Legacy relay coverage has no role in this budget.
    float Output = 0.0f;
    for (const auto& Generator : RepairGenerators)
    {
        if (IsModuleAlive(Generator.PartIndex))
        {
            Output += FMath::Max(0.0f, Generator.OutputPower);
        }
    }
    if (Output <= 0.0f)
    {
        return 0.0f;
    }
    const auto Demand = [](const BTB::Power::FPowerNode& Load)
    {
        return FMath::Max3(0.0f, Load.MinWorkingPower, Load.StandardWorkingPower);
    };
    float TotalDemand = 0.0f;
    for (const auto& Entry : RepairBays)
    {
        if (Entry.Load.bWorkRequested && IsModuleAlive(Entry.Load.PartIndex))
        {
            TotalDemand += Demand(Entry.Load);
        }
    }
    return TotalDemand > Output ? Output / TotalDemand : 1.0f;
}

void ABTBStructureActor::GatherRepairPowerShortfalls(TMap<int32, bool>& OutWorkingByPart) const
{
    if (bRelayGrid)
    {
        for (int32 Index = 0; Index < GridNodes.Num(); ++Index)
        {
            const auto& Node = GridNodes[Index];
            if (Node.bEnabled && Node.bWorkRequested && !Grid.GetState(Index).bWorking)
            {
                OutWorkingByPart.Add(Node.PartIndex, false);
            }
        }
        return;
    }
    if (!bRepairActive || RepairBays.IsEmpty())
    {
        return;
    }
    const float Fraction = GetRepairSupplyFraction();
    if (Fraction >= 1.0f)
    {
        return;
    }
    for (const auto& Bay : RepairBays)
    {
        const auto& Load = Bay.Load;
        if (Load.bWorkRequested && IsModuleAlive(Load.PartIndex) && Load.StandardWorkingPower > 0.0f)
        {
            OutWorkingByPart.Add(Load.PartIndex, Fraction > 0.0f &&
                Fraction * FMath::Max(Load.MinWorkingPower, Load.StandardWorkingPower) >= Load.MinWorkingPower);
        }
    }
}

bool ABTBStructureActor::IsRepairPowerRequested(int32 BayIndex) const
{
    const auto* Bay = RepairBays.FindByPredicate([BayIndex](const auto& Entry) { return Entry.Load.PartIndex == BayIndex; });
    return Bay && Bay->Load.bWorkRequested;
}

bool ABTBStructureActor::ApplyModuleDamage(UPrimitiveComponent& Component, float Damage)
{
    FModuleHealth* Health = ModuleHealth.Find(Cast<UStaticMeshComponent>(&Component));
    if (!Health || Health->Current <= 0.0f || !FMath::IsFinite(Damage) || Damage <= 0.0f)
    {
        return false;
    }
    Health->Current = FMath::Max(0.0f, Health->Current - Damage);
    RefreshModuleWear(Health->Index);
    UpdateRepairableModule(Health->Index);
    if (Health->Current == 0.0f)
    {
        SetModulePresent(*CastChecked<UStaticMeshComponent>(&Component), Health->Index, false);
        MarkBrokenModule(Health->Index);
        if (auto* Vfx = GetWorld()->GetSubsystem<UBTBWorldVfx>())
        {
            const int32 Index = Health->Index;
            const bool bExplodes = ModuleBody.Parts.IsValidIndex(Index) &&
                ModuleBody.Parts[Index].Explosion.bEnabled && ModuleBody.Parts[Index].Explosion.RadiusCm > 0;
            Vfx->BreakBlock(*this, Component.GetComponentTransform(), FVector::ZeroVector,
                FLinearColor(0.35f, 0.32f, 0.29f), Health->MaterialId, !bExplodes);
        }
        OnModuleDestroyed.Broadcast(Health->Index, Component.GetComponentLocation());
        if (ModuleBody.Parts.IsValidIndex(Health->Index))
        {
            const auto Explosion = ModuleBody.Parts[Health->Index].Explosion;
            if (Explosion.bEnabled && Explosion.RadiusCm > 0.0f)
            {
                const FVector Origin = Component.GetComponentLocation();
                // Schedule chain reactions after the current damage pass has visited every module.
                GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,
                    [this, Origin, Explosion]()
                    {
                        BTB::Gameplay::ApplyEnvironmentBlast(*this, Origin, Explosion.RadiusCm, Explosion.TerrainEnergy, true, &Explosion);
                    }));
            }
        }
        return true;
    }
    return false;
}

// RGB and XYZ panel counts share a slot. Write both when a hole changes its footprint.
static void SetBrickSurface(UInstancedStaticMeshComponent& Batch, int32 Slot, FVector Tiles = FVector::OneVector)
{
    if (Batch.NumCustomDataFloats == 6)
    {
        const auto& Tint = BTB::Presentation::BrickTint;
        const float Data[] = {Tint.R, Tint.G, Tint.B, float(Tiles.X), float(Tiles.Y), float(Tiles.Z)};
        Batch.SetCustomData(Slot, MakeArrayView(Data), false);
    }
}

void ABTBStructureActor::BuildModuleVisualBatches()
{
    TMap<UInstancedStaticMeshComponent*, TArray<BTB::Bricks::FBrickRun>> Cubes;
    TMap<TPair<UStaticMesh*, UMaterialInterface*>, UInstancedStaticMeshComponent*> Batches;
    for (auto* Module : OrderedModules)
    {
        auto& State = ModuleHealth.FindChecked(Module);
        check(!State.Batch);
        // The original component keeps its collision, health, and stable gameplay identity.
        Module->SetHiddenInGame(true);
        Module->SetCastShadow(false);
        Module->SetAffectDistanceFieldLighting(false);
        UStaticMesh* Art = AuthoredMeshes.FindRef(State.Index).Get();
        UStaticMesh* Mesh = Art;
        if (!Mesh)
        {
            Mesh = Module->GetStaticMesh();
        }
        UMaterialInterface* Finish = Art && State.MaterialId.IsEmpty() ? nullptr : Module->GetMaterial(0);
        auto*& Batch = Batches.FindOrAdd({Mesh, Finish});
        if (!Batch)
        {
            Batch = NewObject<UInstancedStaticMeshComponent>(this);
            AddInstanceComponent(Batch);
            Batch->SetupAttachment(RootComponent);
            Batch->SetStaticMesh(Mesh);
            if (Finish)
            {
                Batch->SetMaterial(0, Finish);
            }
            BTB::Presentation::ConfigureSharedMeshBatch(*Batch, State.MaterialId != TEXT("glass"),
                Finish && Finish == BTB::Presentation::HullFinish());
            VisualBatches.Add(Batch);
        }
        FTransform Pose = VisualPose(State.Index);
        State.Batch = Batch;
        if (!Art && Module != Core && State.MaterialId != TEXT("glass") &&
            Finish && Finish->GetBlendMode() == BLEND_Opaque && BTB::Bricks::IsCube(Mesh) && State.Current > 0.0f &&
            BTB::Bricks::AddCube(Cubes.FindOrAdd(Batch), Pose, State.Index))
        {
            continue;
        }
        if (State.Current <= 0.0f)
        {
            Pose.SetScale3D(FVector::ZeroVector);
        }
        State.BatchSlot = Batch->AddInstance(Pose);
        SetBrickSurface(*Batch, State.BatchSlot);
    }
    for (auto& [Batch, Runs] : Cubes)
    {
        BTB::Bricks::Pack(Runs);
        for (auto& Run : Runs)
        {
            const int32 Slot = Batch->AddInstance(BTB::Bricks::CubePose(Run));
            SetBrickSurface(*Batch, Slot, Run.Tiles());
            if (Run.Members.Num() == 1)
            {
                ModuleHealth.FindChecked(OrderedModules[Run.Members[0]]).BatchSlot = Slot;
                continue;
            }
            for (int32 Index : Run.Members)
            {
                VisualRunByModule.Add(Index, VisualRuns.Num());
            }
            VisualRuns.Add(FVisualRun{MoveTemp(Run.Members), {Slot}});
        }
    }
    // Publish complete batches once, avoiding per-brick render updates during deployment.
    for (const auto& Entry : Batches)
    {
        Entry.Value->RegisterComponent();
    }
    if (OrderedModules.Num() >= 1000)
    {
        UE_LOG(LogTemp, Display, TEXT("Structure packing: %d modules, %d mesh slots, %d merged groups"),
            OrderedModules.Num(), GetVisualInstanceCount(), VisualRuns.Num());
    }
}

int32 ABTBStructureActor::GetVisualInstanceCount() const
{
    int32 Count = 0;
    for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& Batch : VisualBatches)
    {
        if (const UInstancedStaticMeshComponent* Component = Batch.Get())
        {
            Count += Component->GetInstanceCount();
        }
    }
    return Count;
}
// Keep spare slots local to a run so damage never shifts unrelated instance indices.
void ABTBStructureActor::FlushVisualRuns()
{
    for (int32 Id : DirtyVisualRuns)
    {
        auto& Group = VisualRuns[Id];
        auto* Batch = ModuleHealth.FindChecked(OrderedModules[Group.Members[0]]).Batch;
        TArray<BTB::Bricks::FBrickRun> Runs;
        for (int32 Index : Group.Members)
        {
            if (IsModuleAlive(Index))
            {
                BTB::Bricks::AddCube(Runs, VisualPose(Index), Index);
            }
        }
        BTB::Bricks::Pack(Runs);
        while (Group.Slots.Num() < Runs.Num())
        {
            const int32 Slot = Batch->AddInstance(BTB::Bricks::CubePose(Runs[Group.Slots.Num()]));
            Group.Slots.Add(Slot);
        }
        for (int32 I = 0; I < Group.Slots.Num(); ++I)
        {
            FTransform Pose = FTransform::Identity;
            if (Runs.IsValidIndex(I))
            {
                Pose = BTB::Bricks::CubePose(Runs[I]);
                SetBrickSurface(*Batch, Group.Slots[I], Runs[I].Tiles());
            }
            else
            {
                Pose.SetScale3D(FVector::ZeroVector);
            }
            Batch->UpdateInstanceTransform(Group.Slots[I], Pose, false, I == Group.Slots.Num() - 1);
        }
    }
    DirtyVisualRuns.Reset();
}

void ABTBStructureActor::SetModulePresent(UStaticMeshComponent& Module, int32 Index, bool bPresent)
{
    LiveBounds.Reset();
    if (GroupByModule.IsValidIndex(Index) && GroupByModule[Index] != INDEX_NONE)
    {
        DirtyGroups.Add(GroupByModule[Index]);
        FlushStructureChanges();
    }
    if (!bPresent)
    {
        if (auto* Bay = RepairBays.FindByPredicate([Index](const auto& Entry) { return Entry.Load.PartIndex == Index; }))
        {
            Bay->Load.bWorkRequested = false;
            if (auto* Bot = Bay->Bot.Get())
            {
                Bot->Destroy();
            }
            Bay->Bot.Reset();
        }
    }
    Module.SetVisibility(bPresent);
    if (!GroupByModule.IsValidIndex(Index) || GroupByModule[Index] == INDEX_NONE)
    {
        Module.SetCollisionEnabled(bPresent ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    }
    const auto& State = ModuleHealth.FindChecked(&Module);
    if (const int32* Run = VisualRunByModule.Find(Index))
    {
        DirtyVisualRuns.Add(*Run);
        FlushStructureChanges();
    }
    else if (State.Batch)
    {
        // Reserve the slot so repeated destroys and repairs can't shift another module's visible identity.
        FTransform Pose = VisualPose(Index);
        if (!bPresent)
        {
            Pose.SetScale3D(FVector::ZeroVector);
        }
        State.Batch->UpdateInstanceTransform(State.BatchSlot, Pose, false, true);
    }
}

bool ABTBStructureActor::GetLiveModuleCondition(int32 Index, bool bCheckConnections, FVector& OutPosition,
    bool& bDamaged, bool& bDisconnected) const
{
    if (!IsModuleAlive(Index))
    {
        return false;
    }
    auto* Module = OrderedModules[Index];
    const auto& Health = ModuleHealth.FindChecked(Module);
    OutPosition = Module->Bounds.Origin;
    bDamaged = Health.Current < Health.Maximum;
    bDisconnected = false;
    if (bCheckConnections && ModuleContacts.IsValidIndex(Index) && !ModuleContacts[Index].IsEmpty())
    {
        bDisconnected = !ModuleContacts[Index].ContainsByPredicate([this, Index](int32 ContactIndex)
        {
            const auto& Contact = SupportContacts[ContactIndex];
            return !BrokenContacts[ContactIndex] && IsModuleAlive(Contact.PartA == Index ? Contact.PartB : Contact.PartA);
        });
    }
    return true;
}

void ABTBStructureActor::ApplyModuleBlast(const FVector& Center, double Radius, double Damage,
    const FDesignExplosionDefinition* Explosion)
{
    ON_SCOPE_EXIT { FlushStructureChanges(); };
    TGuardValue<bool> BatchChanges(bBatchChanges, true);
    if (!FMath::IsFinite(Radius) || Radius <= 0.0 || Center.ContainsNaN())
    {
        return;
    }
    // Test occupied regions first. Retain design order for seeded separation and chain reactions.
    TArray<int32> Nearby;
    const double Reach = Explosion ? FMath::Max(Radius, double(Explosion->RadiusCm)) : Radius;
    if (BlastBuckets.IsEmpty())
    {
        for (int32 Index = 0; Index < OrderedModules.Num(); ++Index)
        {
            Nearby.Add(Index);
        }
    }
    else
    {
        LastBlast = Center;
        LastRadius = Reach;
        LastBlastCells.Reset();
        const auto Visit = [&](int32 Cell)
        {
            const auto& Bucket = BlastBuckets[Cell];
            if (Bucket.Bounds.ComputeSquaredDistanceToPoint(Center) <= FMath::Square(Reach))
            {
                Nearby.Append(Bucket.Indices);
                LastBlastCells.Add(Cell);
            }
        };
        // Cells are keyed by center; include the largest overhang to catch long parts.
        const FVector Pad = BlastPadding + FVector(Reach);
        const FVector Lo = (Center - Pad) / 800.0;
        const FVector Hi = (Center + Pad) / 800.0;
        const FVector Span = Hi - Lo + FVector(2);
        if (Span.X * Span.Y * Span.Z < BlastBuckets.Num() &&
            Lo.GetAbsMax() < 1.e9 && Hi.GetAbsMax() < 1.e9)
        {
            for (int32 X = FMath::FloorToInt(Lo.X); X <= Hi.X; ++X)
            {
                for (int32 Y = FMath::FloorToInt(Lo.Y); Y <= Hi.Y; ++Y)
                {
                    for (int32 Z = FMath::FloorToInt(Lo.Z); Z <= Hi.Z; ++Z)
                    {
                        if (const int32* Cell = BlastIndex.Find(FIntVector(X, Y, Z)))
                        {
                            Visit(*Cell);
                        }
                    }
                }
            }
        }
        else
        {
            for (int32 Cell = 0; Cell < BlastBuckets.Num(); ++Cell)
            {
                Visit(Cell);
            }
        }
        LastCandidates = Nearby.Num();
        Nearby.Sort();
    }
    // Match Vehicle and HY-Sandbox: sample once per eligible block, then disconnect all its connectors.
    // Meteor/environment damage carries no authored disconnection probability and cannot erase every joint.
    if (Explosion)
    {
        for (int32 Module : Nearby)
        {
            if (!IsModuleAlive(Module) || !ModuleContacts.IsValidIndex(Module) || ModuleContacts[Module].IsEmpty() ||
                !BTB::Combat::ShouldSeparatePart(*Explosion,
                    FVector::DistSquared(Center, OrderedModules[Module]->GetComponentLocation()),
                    [] { return FMath::FRand(); }))
            {
                continue;
            }
            for (const int32 Contact : ModuleContacts[Module])
            {
                BrokenContacts[Contact] = true;
            }
            MarkBrokenModule(Module);
        }
    }
    for (int32 Index : Nearby)
    {
        auto* Module = OrderedModules[Index];
        if (ModuleHealth.FindChecked(Module).Current <= 0.0f)
        {
            continue;
        }
        const double Distance = FMath::Sqrt(Module->Bounds.GetBox().ComputeSquaredDistanceToPoint(Center));
        if (Distance < Radius)
        {
            ApplyModuleDamage(*Module, Damage * (1.0 - Distance / Radius));
        }
    }
}

void ABTBStructureActor::CaptureBrokenContacts(TArray<int32>& OutContacts) const
{
    OutContacts.Reset();
    for (TConstSetBitIterator<> Contact(BrokenContacts); Contact; ++Contact)
    {
        OutContacts.Add(Contact.GetIndex());
    }
}

void ABTBStructureActor::RestoreBrokenContacts(TConstArrayView<int32> Contacts)
{
    BrokenContacts.Init(false, SupportContacts.Num());
    for (int32 Index : Contacts)
    {
        if (BrokenContacts.IsValidIndex(Index))
        {
            BrokenContacts[Index] = true;
        }
    }
    InvalidateSupport();
}

void ABTBStructureActor::CaptureModuleHealth(TArray<float>& OutHealth) const
{
    OutHealth.Reset(OrderedModules.Num());
    for (auto* Module : OrderedModules)
    {
        OutHealth.Add(ModuleHealth.FindChecked(Module).Current);
    }
}

void ABTBStructureActor::RestoreModuleHealth(TConstArrayView<float> Health)
{
    ON_SCOPE_EXIT { FlushStructureChanges(); };
    TGuardValue<bool> BatchChanges(bBatchChanges, true);
    check(Health.Num() == OrderedModules.Num());
    for (int32 Index = 0; Index < Health.Num(); ++Index)
    {
        auto* Module = OrderedModules[Index];
        auto& State = ModuleHealth.FindChecked(Module);
        State.Current = FMath::Clamp(Health[Index], 0.0f, State.Maximum);
        SetModulePresent(*Module, Index, State.Current > 0.0f);
        RefreshModuleWear(Index);
    }
    RebuildRepairableModules();
    SpawnMissingRepairBots();
    InvalidateSupport();
}

bool ABTBStructureActor::ConfigureSupport(const BTB::Design::FDesignDocument& Modules,
    const BTB::Design::FDesignCatalog& Catalog, const ABTBSiegeIsland& Ground, FString& OutError)
{
    if (!ConfigureSupport(Modules, Catalog, [&Ground](const FVector& Point) { return Ground.SupportsAnchor(Point); },
        OutError))
    {
        return false;
    }
    for (int32 I = 0; I < GroundAnchors.Num(); ++I)
    {
        for (const FVector& Point : GroundAnchors[I])
        {
            AnchorCells.FindOrAdd(Ground.AnchorCell(Point)).AddUnique(I);
        }
    }
    return true;
}

void ABTBStructureActor::GroundRemoved(TConstArrayView<FIntVector> Cells)
{
    for (const auto& Cell : Cells)
    {
        if (const auto* Parts = AnchorCells.Find(Cell))
        {
            ChangedRoots.Append(*Parts);
            bSupportDirty = true;
        }
    }
}

bool ABTBStructureActor::ConfigureSupport(const BTB::Design::FDesignDocument& Modules,
    const BTB::Design::FDesignCatalog& Catalog, TFunctionRef<bool(const FVector&)> IsFoundationPoint, FString& OutError)
{
    check(OrderedModules.Num() == Modules.Parts.Num());
    BTB::Design::FBlockGraph SupportGraph;
    if (!BTB::Design::FBlockGraph::Build(Modules, Catalog, SupportGraph, OutError, &SupportContacts) ||
        !BTB::Assembly::FShipBody::Build(Modules, Catalog, ModuleBody, OutError))
    {
        return false;
    }

    BrokenContacts.Init(false, SupportContacts.Num());
    ModuleContacts.Empty();
    ModuleContacts.SetNum(OrderedModules.Num());
    for (int32 Index = 0; Index < SupportContacts.Num(); ++Index)
    {
        const auto& Contact = SupportContacts[Index];
        ModuleContacts[Contact.PartA].Add(Index);
        ModuleContacts[Contact.PartB].Add(Index);
    }
    AnchorCells.Reset();
    GroundAnchors.Empty();
    GroundAnchors.SetNum(OrderedModules.Num());
    for (int32 Index = 0; Index < Modules.Parts.Num(); ++Index)
    {
        const auto& Part = Modules.Parts[Index];
        const auto* Type = Catalog.FindByPredicate([&Part](const auto& Entry) { return Entry.Id == Part.TypeId; });
        for (const auto& Connector : Type->Connection->Connectors)
        {
            const FVector Normal = GetActorTransform().TransformVectorNoScale(
                Part.LocalTransform.TransformVectorNoScale(Connector.Normal));
            if (Normal.Z >= -0.75)
            {
                continue;
            }
            const FVector Point = GetActorTransform().TransformPosition(
                Part.LocalTransform.TransformPositionNoScale(Connector.PositionCm));
            if (IsFoundationPoint(Point))
            {
                GroundAnchors[Index].AddUnique(Point);
            }
        }
    }

    Connectivity.Initialize(Modules.Parts.Num(), [&](int32 I) { return Modules.Parts[I].LocalTransform.GetLocation(); });
    InitiallySupported.Init(false, OrderedModules.Num());
    for (const auto& Group : SupportGraph.FindComponents())
    {
        if (Group.ContainsByPredicate([this](int32 Index) { return !GroundAnchors[Index].IsEmpty(); }))
        {
            for (int32 Index : Group)
            {
                InitiallySupported[Index] = true;
            }
        }
    }
    // Build before the first impact so the first local cut is local too.
    Connectivity.Update([&](int32 I) { return InitiallySupported[I] && IsModuleAlive(I); },
        [&](int32 I, TFunctionRef<void(int32)> Emit)
        {
            for (int32 Other : SupportGraph.GetNeighbors(I))
            {
                Emit(Other);
            }
        }, [&](int32 I) { return !GroundAnchors[I].IsEmpty(); });
    return true;
}

void ABTBStructureActor::MarkBrokenModule(int32 Index)
{
    // After cutting edges, each newly separated component contains at least one cut endpoint.
    if (ModuleContacts.IsValidIndex(Index))
    {
        bSupportDirty = true;
        ChangedRoots.Add(Index);
        for (int32 Edge : ModuleContacts[Index])
        {
            const auto& Contact = SupportContacts[Edge];
            ChangedRoots.Add(Index == Contact.PartA ? Contact.PartB : Contact.PartA);
        }
    }
}

void ABTBStructureActor::RefreshSupport(const ABTBSiegeIsland& Ground)
{
    RefreshSupport([&Ground](const FVector& Point) { return Ground.SupportsAnchor(Point); });
}

void ABTBStructureActor::RefreshSupport(TFunctionRef<bool(const FVector&)> SupportsAnchor)
{
    ON_SCOPE_EXIT { FlushStructureChanges(); };
    TGuardValue<bool> BatchChanges(bBatchChanges, true);
    if (!bSupportDirty || GroundAnchors.IsEmpty())
    {
        return;
    }
    LastVisited = 0;
    LastDetached.Reset();
    bSupportDirty = false;
    const bool bFull = bCheckAllRoots;
    bCheckAllRoots = false;
    TArray<int32> Roots = ChangedRoots.Array();
    ChangedRoots.Reset();
    Roots.Sort();
    if (bFull)
    {
        Connectivity.DirtyAll();
    }
    for (int32 Root : Roots)
    {
        Connectivity.Dirty(Root);
    }
    TArray<TArray<int32>> Detached;
    {
        TRACE_CPUPROFILER_EVENT_SCOPE(BTB_ChunkSupport);
        const double StartSupport = FPlatformTime::Seconds();
        Connectivity.Update([&](int32 I) { return InitiallySupported[I] && IsModuleAlive(I); },
            [&](int32 I, TFunctionRef<void(int32)> Emit)
            {
                for (int32 Edge : ModuleContacts[I])
                {
                    if (!BrokenContacts[Edge])
                    {
                        const auto& Contact = SupportContacts[Edge];
                        Emit(Contact.PartA == I ? Contact.PartB : Contact.PartA);
                    }
                }
            }, [&](int32 I) { return GroundAnchors[I].ContainsByPredicate(SupportsAnchor); });
        Connectivity.Collect(Roots, bFull, Detached);
        LastVisited = Connectivity.Visited;
        LastSupportMs = (FPlatformTime::Seconds() - StartSupport) * 1000;
    }
    // Commit damage now so deferred physics cannot support a broken wall or block repairs.
    for (auto& Group : Detached)
    {
        LastDetached.Append(Group);
        for (int32 I : Group)
        {
            Connectivity.Dirty(I);
            auto* Original = OrderedModules[I];
            ModuleHealth.FindChecked(Original).Current = 0.0f;
            UpdateRepairableModule(I);
            BlockWear.Remove(I);
            SetModulePresent(*Original, I, false);
        }
        ++DetachedGroupCount;
        PendingDebris.Add(MoveTemp(Group));
    }
    if (!Detached.IsEmpty())
    {
        PendingDebris.Sort([](const auto& A, const auto& B) { return A.Num() < B.Num(); });
        if (PendingDebris.Num() > 96)
        {
            PendingDebris.RemoveAt(0, PendingDebris.Num() - 96, EAllowShrinking::No);
        }
    }
    // Small isolated breaks are queried by gameplay in the same frame.
    if (PendingDebris.Num() == 1 && PendingDebris.Last().Num() <= 16 && !DebrisTimer.IsValid())
    {
        DrainDebris();
    }
    else if (!PendingDebris.IsEmpty() && !DebrisTimer.IsValid())
    {
        DebrisTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ABTBStructureActor::DrainDebris);
    }
}

void ABTBStructureActor::CancelPendingDebris()
{
    GetWorldTimerManager().ClearTimer(DebrisTimer);
    PendingDebris.Reset();
}

void ABTBStructureActor::DrainDebris()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BTB_SpawnStructuralDebris);
    DebrisTimer.Invalidate();
    Debris.RemoveAllSwap([](const auto& Entry) { return !Entry.IsValid(); });
    const double Deadline = FPlatformTime::Seconds() + 0.002;
    int32 Remaining = 4;
    // Prioritize large silhouettes. Limit live physical wrecks per structure during bombardment.
    while (!PendingDebris.IsEmpty() && Remaining-- > 0)
    {
        if (Debris.Num() >= 96)
        {
            PendingDebris.Reset();
            break;
        }
        auto Group = PendingDebris.Pop(EAllowShrinking::No);
        SpawnDebris(Group);
        if (FPlatformTime::Seconds() >= Deadline)
        {
            break;
        }
    }
    if (!PendingDebris.IsEmpty())
    {
        DebrisTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ABTBStructureActor::DrainDebris);
    }
}

bool ABTBStructureActor::SpawnDebris(TConstArrayView<int32> ModuleIndices)
{
    BTB::Assembly::FShipBody Body;
    FString Error;
    if (!BTB::Assembly::FShipBody::Subset(ModuleBody, ModuleIndices, Body, Error))
    {
        UE_LOG(LogTemp, Warning, TEXT("BTB structure fragment: %s"), *Error);
        return false;
    }
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.OverrideLevel = GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* Fragment = GetWorld()->SpawnActor<AActor>(Params);
    if (!Fragment)
    {
        return false;
    }
    auto* Hull = NewObject<UBTBHullBody>(Fragment, TEXT("StructureFragment"));
    Fragment->AddInstanceComponent(Hull);
    Fragment->SetRootComponent(Hull);
    Fragment->SetActorTransform(GetActorTransform());
    if (!Hull->InitializeDebris(Body, Error))
    {
        Fragment->Destroy();
        UE_LOG(LogTemp, Warning, TEXT("BTB structure fragment: %s"), *Error);
        return false;
    }
    Hull->RegisterComponent();
    // Share render state inside one rigid fragment. Never weld separate physics bodies.
    TMap<TPair<UStaticMesh*, UMaterialInterface*>, UInstancedStaticMeshComponent*> Batches;
    TMap<UInstancedStaticMeshComponent*, TArray<BTB::Bricks::FBrickRun>> Cubes;
    for (int32 Index : ModuleIndices)
    {
        auto* Original = OrderedModules[Index];
        const auto& State = ModuleHealth.FindChecked(Original);
        UStaticMeshComponent* Source = State.Batch ? State.Batch : Original;
        auto*& Visual = Batches.FindOrAdd({Source->GetStaticMesh(), Source->GetMaterial(0)});
        if (!Visual)
        {
            Visual = NewObject<UInstancedStaticMeshComponent>(Fragment);
            Fragment->AddInstanceComponent(Visual);
            Visual->SetupAttachment(Hull);
            Visual->SetStaticMesh(Source->GetStaticMesh());
            Visual->SetMaterial(0, Source->GetMaterial(0));
            BTB::Presentation::ConfigureSharedMeshBatch(*Visual, false,
                Source->GetMaterial(0) == BTB::Presentation::HullFinish());
            Visual->SetCanEverAffectNavigation(false);
        }
        const FTransform Pose = VisualPose(Index);
        if (Visual->NumCustomDataFloats == 6 && BTB::Bricks::IsCube(Visual->GetStaticMesh()) &&
            BTB::Bricks::AddCube(Cubes.FindOrAdd(Visual), Pose, Index))
        {
            continue;
        }
        SetBrickSurface(*Visual, Visual->AddInstance(Pose));
    }
    for (auto& [Visual, Runs] : Cubes)
    {
        BTB::Bricks::Pack(Runs);
        for (const auto& Run : Runs)
        {
            SetBrickSurface(*Visual, Visual->AddInstance(BTB::Bricks::CubePose(Run)), Run.Tiles());
        }
    }
    for (const auto& Entry : Batches)
    {
        Entry.Value->RegisterComponent();
    }
    Hull->SetSimulatePhysics(true);
    GetWorld()->GetSubsystem<UBTBDebrisSmoke>()->Attach(*Hull);
    UBTBDebrisDissolve::Schedule(*Fragment, 30.0f);
    Debris.Add(Fragment);
    return true;
}

void ABTBStructureActor::EndPlay(EEndPlayReason::Type Reason)
{
    CancelPendingDebris();
    for (const auto& Bay : RepairBays)
    {
        if (auto* Bot = Bay.Bot.Get())
        {
            Bot->Destroy();
        }
    }
    for (const auto& Entry : Debris)
    {
        if (AActor* Fragment = Entry.Get())
        {
            Fragment->Destroy();
        }
    }
    Super::EndPlay(Reason);
}

float ABTBStructureActor::GetCoreHealth() const
{
    return ModuleHealth.FindRef(Core.Get()).Current;
}

float ABTBStructureActor::GetCoreMaxHealth() const
{
    return ModuleHealth.FindRef(Core.Get()).Maximum;
}

int64 ABTBStructureActor::GetRepairQuote(float CoinsPerHealth, int64 ReplacementValue, int32 ReferenceModuleCount) const
{
    int32 Missing = 0;
    double LostHealth = 0.0;
    for (const auto& Entry : ModuleHealth)
    {
        const FModuleHealth& Health = Entry.Value;
        if (Health.Current <= 0.0f && Health.Maximum > 0.0f)
        {
            ++Missing;
        }
        else
        {
            LostHealth += Health.Maximum - Health.Current;
        }
    }
    const int64 ModuleQuote = FMath::CeilToInt64(LostHealth * CoinsPerHealth +
        static_cast<double>(ReplacementValue) * Missing / FMath::Max(1, ReferenceModuleCount));
    return BrokenContacts.Find(true) != INDEX_NONE ? FMath::Max<int64>(1, ModuleQuote) : ModuleQuote;
}

bool ABTBStructureActor::HasSpaceToRepair() const
{
    // Existing structure and hangars are part of the original footprint. Check only live
    // mobile bodies, such as docked ships or wrecks that might now occupy a missing tile.
    FCollisionObjectQueryParams MobileObjects;
    MobileObjects.AddObjectTypesToQuery(ECC_PhysicsBody);
    MobileObjects.AddObjectTypesToQuery(ECC_Pawn);
    MobileObjects.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBBaseRepairSpace), false, this);
    // RestoreModules retires this structure's fragments in the same repair operation.
    // They cannot block their own replacement; foreign wrecks and ships still must be cleared.
    for (const auto& Entry : Debris)
    {
        if (const auto* Fragment = Entry.Get())
        {
            Query.AddIgnoredActor(Fragment);
        }
    }
    for (const auto& Entry : ModuleHealth)
    {
        const FModuleHealth& Health = Entry.Value;
        if (Health.Current > 0.0f || Health.Maximum <= 0.0f)
        {
            continue;
        }
        const UStaticMeshComponent& Module = *Entry.Key;
        const FBoxSphereBounds Bounds = Module.GetStaticMesh()->GetBounds();
        const FTransform& Pose = Module.GetComponentTransform();
        const FVector HalfExtent = (Bounds.BoxExtent * Pose.GetScale3D().GetAbs() - FVector(1.0))
            .ComponentMax(FVector(0.1));
        if (GetWorld()->OverlapAnyTestByObjectType(Pose.TransformPosition(Bounds.Origin), Pose.GetRotation(),
            MobileObjects, FCollisionShape::MakeBox(HalfExtent), Query))
        {
            return false;
        }
    }
    return true;
}

void ABTBStructureActor::RestoreModules()
{
    CancelPendingDebris();
    ON_SCOPE_EXIT { FlushStructureChanges(); };
    TGuardValue<bool> BatchChanges(bBatchChanges, true);
    for (const auto& Entry : Debris)
    {
        if (auto* Fragment = Entry.Get())
        {
            UBTBDebrisDissolve::Retire(*Fragment);
        }
    }
    Debris.Reset();
    DetachedGroupCount = 0;
    RestoreBrokenContacts(TConstArrayView<int32>());
    for (auto& Entry : ModuleHealth)
    {
        FModuleHealth& Health = Entry.Value;
        if (Health.Current <= 0.0f && Health.Maximum > 0.0f)
        {
            SetModulePresent(*Entry.Key, Health.Index, true);
        }
        Health.Current = Health.Maximum;
    }
    BlockWear.Reset();
    RebuildRepairableModules();
    SpawnMissingRepairBots();
}
