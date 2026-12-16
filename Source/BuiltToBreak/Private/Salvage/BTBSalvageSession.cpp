// Owns drops, powered holds and collection drones for the current playable carrier.
#include "Salvage/BTBSalvageSession.h"
#include "BTBAudioSubsystem.h"
#include "Engine/GameInstance.h"

#include "Bots/BTBCollectionBot.h"
#include "Build/PartArt.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Salvage/BTBLootDrop.h"
#include "Sim/BTBFragment.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"

void UBTBSalvageSession::Start(int32 Seed)
{
    Random.Initialize(Seed);
}

void UBTBSalvageSession::WatchEnemy(ABTBVehicle& Vehicle)
{
    Vehicle.OnPartDestroyed.AddWeakLambda(this, [this](int32, const FString& ResourcePath, const FVector& Position)
    {
        ConvertModule(ResourcePath, Position);
    });
    Vehicle.OnFragmentSpawned.AddUObject(this, &UBTBSalvageSession::TrackFragment);
}

void UBTBSalvageSession::TrackFragment(ABTBFragment& Fragment, TConstArrayView<int32> Parts,
    const BTB::Design::FDesignDocument& Design)
{
    struct FFragmentModule
    {
        FString ResourcePath;
        FVector LocalPosition;
    };
    TArray<FFragmentModule> Modules;
    Modules.Reserve(Parts.Num());
    for (const int32 Index : Parts)
    {
        const auto& Part = Design.Parts[Index];
        Modules.Add({Part.ResourcePath, Part.LocalTransform.GetLocation()});
    }
    // Keep the resource and pose after the source actor is gone. Only natural expiry can pay salvage.
    Fragment.OnFragmentExpired.AddWeakLambda(this, [this, Modules = MoveTemp(Modules)](const ABTBFragment& Wreck)
    {
        const FTransform Pose = Wreck.GetActorTransform();
        for (const FFragmentModule& Module : Modules)
        {
            ConvertModule(Module.ResourcePath, Pose.TransformPosition(Module.LocalPosition));
        }
    });
    Fragments.RemoveAll([](const auto& Entry) { return !Entry.IsValid(); });
    Fragments.Add(&Fragment);
}

void UBTBSalvageSession::ConvertModule(const FString& ResourcePath, const FVector& Position)
{
    const auto Conversion = BTB::Salvage::ConvertWreckBlock(Settings, ResourcePath, true, false, Random);
    if (!Conversion.bHasDrop)
    {
        return;
    }

    // Coalesce nearby wreckage before creating another actor. Explicit deliveries keep distinct IDs.
    for (ABTBLootDrop* Drop : Drops)
    {
        if (IsValid(Drop) && FVector::DistSquared(Position, Drop->GetActorLocation()) <= FMath::Square(650.0) &&
            Drop->TryStack(Conversion.Drop))
        {
            return;
        }
    }
    SpawnDrop(Conversion.Drop, Position);
}

ABTBLootDrop* UBTBSalvageSession::SpawnDrop(const BTB::Salvage::FCargoItem& Item, const FVector& Position)
{
    FActorSpawnParameters Params;
    Params.Owner = GetOwner();
    Params.OverrideLevel = GetOwner()->GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (auto* Drop = GetWorld()->SpawnActor<ABTBLootDrop>(Position, FRotator::ZeroRotator, Params))
    {
        Drop->Initialize(Item, Position, ++DropSerial);
        Drops.RemoveAll([](const auto& Entry) { return !IsValid(Entry); });
        Drops.Add(Drop);
        return Drop;
    }
    return nullptr;
}

void UBTBSalvageSession::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    for (auto& Entry : Fragments)
    {
        if (auto* Fragment = Entry.Get())
        {
            Fragment->Destroy();
        }
    }
    Fragments.Reset();
    UnbindCarrier();
    for (ABTBLootDrop* Drop : Drops)
    {
        if (IsValid(Drop))
        {
            Drop->Destroy();
        }
    }
    Drops.Reset();
    Super::EndPlay(EndPlayReason);
}

void UBTBSalvageSession::UnbindCarrier()
{
    // EndPlay unregisters collectors synchronously. Do not iterate the mutable registry.
    const auto Retiring = MoveTemp(Bots);
    for (ABTBCollectionBot* Bot : Retiring)
    {
        if (IsValid(Bot))
        {
            Bot->Destroy();
        }
    }
    if (ABTBVehicle* Vehicle = Carrier.Get())
    {
        Vehicle->OnPartDestroyed.RemoveAll(this);
    }
    for (const auto& Entry : BotParts)
    {
        ReleaseBotClaims(Entry.Key);
    }
    BotParts.Reset();
    DestroyCargoVisuals();
    Holds.Reset();
    Carrier.Reset();
}

bool UBTBSalvageSession::HasStoredCargo() const
{
    return Holds.ContainsByPredicate([](const FHoldBinding& Binding)
    {
        return !Binding.Hold->GetContents().IsEmpty();
    });
}

void UBTBSalvageSession::BindCarrier(ABTBVehicle& Vehicle, float InAttractRangeCm)
{
    bCollectionActive = true;
    Carrier = &Vehicle;
    Vehicle.OnPartDestroyed.AddUObject(this, &UBTBSalvageSession::ReleaseCarrierHold);
    Vehicle.OnPartDestroyed.AddUObject(this, &UBTBSalvageSession::RemoveLostCollectors);
    AttractRangeCm = InAttractRangeCm;
    const auto& Design = Vehicle.GetDesign();

    for (int32 PartIndex = 0; PartIndex < Design.Parts.Num(); ++PartIndex)
    {
        const BTB::Design::FDesignPart& Part = Design.Parts[PartIndex];
        const FString Path = Part.ResourcePath;
        BTB::Salvage::ECargoKind Kind = BTB::Salvage::ECargoKind::Coins;
        int32 Capacity = 0;
        bool bIsHold = true;
        if (Path.EndsWith(TEXT("CargoHold.prefab"), ESearchCase::IgnoreCase))
        {
            Kind = BTB::Salvage::ECargoKind::SpecialPart;
            Capacity = 8;
        }
        else if (Path.EndsWith(TEXT("CoinHold.prefab"), ESearchCase::IgnoreCase))
        {
            Kind = BTB::Salvage::ECargoKind::Coins;
            Capacity = 100;
        }
        else if (Path.EndsWith(TEXT("TechnologyHold.prefab"), ESearchCase::IgnoreCase))
        {
            Kind = BTB::Salvage::ECargoKind::Technology;
            Capacity = 100;
        }
        else
        {
            bIsHold = false;
        }

        if (bIsHold)
        {
            FHoldBinding& Binding = Holds.AddDefaulted_GetRef();
            Binding.PartId = Part.Id;
            Binding.LocalOffset = Part.LocalTransform.GetLocation();
            Binding.PartIndex = PartIndex;
            Binding.Hold = MakeUnique<BTB::Salvage::FCargoHold>(Kind, Capacity, true);
            if (Part.Cargo.IsSet())
            {
                // Restoring a saved hold precedes power checks, which only govern new intake.
                Binding.Hold->Restore(Part.Cargo.GetValue());
            }
        }
    }
    SpawnMissingCollectors();
    CreateCargoVisuals(Vehicle);
}

void UBTBSalvageSession::SpawnMissingCollectors()
{
    auto* Vehicle = Carrier.Get();
    if (!Vehicle || !IsOwnerOperational())
    {
        return;
    }
    const BTB::Bots::FCollectionBotConfig BotConfig;

    const auto& Parts = Vehicle->GetDesign().Parts;
    for (int32 PartIndex = 0; PartIndex < Parts.Num(); ++PartIndex)
    {
        const auto& Part = Parts[PartIndex];
        if (!Part.ResourcePath.EndsWith(TEXT("CollectionBotContainer.prefab"), ESearchCase::IgnoreCase) ||
            !Vehicle->IsBotBayAlive(PartIndex))
        {
            continue;
        }
        // The design index stays stable across fractures and refits, unlike the live array offset.
        const FString BotId = FString::Printf(TEXT("bot-%d"), PartIndex);
        if (BotParts.Contains(BotId))
        {
            continue;
        }

        FActorSpawnParameters Params;
        Params.Owner = GetOwner();
        Params.OverrideLevel = GetOwner()->GetLevel();
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        // Match the repair bay's dock height in the container frame, including rotated mounts.
        const FVector HomeOffset = Part.LocalTransform.TransformPositionNoScale(FVector(0.0f, 0.0f, 10.0f));
        const FVector Home = Vehicle->GetActorTransform().TransformPosition(HomeOffset);
        ABTBCollectionBot* Bot = GetWorld()->SpawnActor<ABTBCollectionBot>(ABTBCollectionBot::StaticClass(), Home,
            Vehicle->GetActorRotation(), Params);
        if (!Bot)
        {
            continue;
        }
        BotParts.Add(BotId, PartIndex);
        Bot->Initialize(this, Vehicle, HomeOffset, BotConfig, BotId, Part.LocalTransform.GetRotation());
        Bots.Add(Bot);
    }
}

bool UBTBSalvageSession::HasCollectorHome(const FString& BotId) const
{
    const auto* Vehicle = Carrier.Get();
    const int32* Index = BotParts.Find(BotId);
    return Vehicle && Index && Vehicle->IsBotBayAlive(*Index);
}

void UBTBSalvageSession::RemoveLostCollectors(int32, const FString&, const FVector&)
{
    // Fracture commits the retained mask before notifying. Adjacent severed containers
    // leave the carrier too, even though no individual destruction event fires for them.
    for (int32 Index = Bots.Num() - 1; Index >= 0; --Index)
    {
        auto* Bot = Bots[Index].Get();
        if (IsValid(Bot) && !HasCollectorHome(Bot->GetBotId()))
        {
            Bot->Destroy();
        }
    }
}

void UBTBSalvageSession::RetireCollector(ABTBCollectionBot& Bot)
{
    const FString& Id = Bot.GetBotId();
    ReleaseBotClaims(Id);
    Bots.RemoveSingleSwap(&Bot);
    int32 PartIndex;
    if (BotParts.RemoveAndCopyValue(Id, PartIndex))
    {
        auto* Vehicle = Carrier.Get();
        auto* Sim = GetWorld() ? GetWorld()->GetSubsystem<UBTBSimulationSubsystem>() : nullptr;
        const int32 Node = Vehicle ? FindPowerNode(*Vehicle, PartIndex) : INDEX_NONE;
        if (Sim && Node != INDEX_NONE)
        {
            Sim->SetLoadRequested(Vehicle->GetUnit(), Node, false);
        }
    }
}

void UBTBSalvageSession::CreateCargoVisuals(ABTBVehicle& Vehicle)
{
    DestroyCargoVisuals();
    if (!FApp::CanEverRender())
    {
        return;
    }
    UMaterialInterface* Material = CargoStatusMaterial.LoadSynchronous();
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UBTBHullBody* Hull = Vehicle.GetHull();
    if (!Material || !Cube || !Sphere || !Hull)
    {
        return;
    }

    const auto& Assembly = Vehicle.GetAssembly();
    for (const FHoldBinding& Binding : Holds)
    {
        if (!Assembly.Parts.IsValidIndex(Binding.PartIndex))
        {
            continue;
        }
        const auto& Part = Assembly.Parts[Binding.PartIndex];
        const FVector Half = Part.Box.SizeCm * 0.5;

        FHoldVisual Visual;
        Visual.PartId = Binding.PartId;
        Visual.PartIndex = Binding.PartIndex;

        auto* Gauge = NewObject<UStaticMeshComponent>(&Vehicle);
        Gauge->SetupAttachment(Hull);
        Gauge->SetStaticMesh(Cube);
        Gauge->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Gauge->SetGenerateOverlapEvents(false);
        Gauge->SetCastShadow(false);
        Gauge->SetRelativeRotation(Part.Box.Rotation);
        Gauge->SetRelativeLocation(Part.Box.CenterCm);
        Gauge->SetRelativeScale3D(FVector(0.05, 0.1, 0.1));
        Visual.GaugeMaterial = Gauge->CreateDynamicMaterialInstance(0, Material);
        Gauge->RegisterComponent();

        auto* Lamp = NewObject<UStaticMeshComponent>(&Vehicle);
        Lamp->SetupAttachment(Hull);
        Lamp->SetStaticMesh(Sphere);
        Lamp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Lamp->SetGenerateOverlapEvents(false);
        Lamp->SetCastShadow(false);
        Lamp->SetRelativeRotation(Part.Box.Rotation);
        Lamp->SetRelativeLocation(Part.Box.CenterCm + Part.Box.Rotation.RotateVector(
            FVector(Half.X + 3.0, 0.0, Half.Z * 0.85)));
        Lamp->SetRelativeScale3D(FVector(0.12, 0.12, 0.12));
        Visual.LampMaterial = Lamp->CreateDynamicMaterialInstance(0, Material);
        Lamp->RegisterComponent();

        Visual.Gauge = Gauge;
        Visual.Lamp = Lamp;
        if (Binding.Hold->GetKind() == BTB::Salvage::ECargoKind::Coins)
        {
            auto* Stacks = NewObject<UInstancedStaticMeshComponent>(&Vehicle);
            Stacks->SetupAttachment(Hull);
            Stacks->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
            Stacks->SetMaterial(0, Visual.GaugeMaterial.Get());
            Stacks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Stacks->SetCastShadow(false);
            Stacks->RegisterComponent();
            Visual.CoinStacks = Stacks;
        }
        Visuals.Add(MoveTemp(Visual));
    }
    UpdateCargoVisuals();
}

void UBTBSalvageSession::UpdateCargoVisuals()
{
    ABTBVehicle* Vehicle = Carrier.Get();
    if (!Vehicle || Visuals.IsEmpty())
    {
        return;
    }
    const auto& Assembly = Vehicle->GetAssembly();
    for (FHoldVisual& Visual : Visuals)
    {
        const FHoldBinding* Binding = Holds.FindByPredicate(
            [&Visual](const FHoldBinding& Candidate) { return Candidate.PartId == Visual.PartId; });
        UStaticMeshComponent* Gauge = Visual.Gauge.Get();
        UStaticMeshComponent* Lamp = Visual.Lamp.Get();
        auto* Stacks = Visual.CoinStacks.Get();
        UMaterialInstanceDynamic* GaugeMaterial = Visual.GaugeMaterial.Get();
        UMaterialInstanceDynamic* LampMaterial = Visual.LampMaterial.Get();
        if (!Binding || !Gauge || !Lamp || !GaugeMaterial || !LampMaterial)
        {
            continue;
        }

        const bool bAlive = Vehicle->IsPartAlive(Visual.PartIndex) && Assembly.Parts.IsValidIndex(Visual.PartIndex);
        if (!bAlive)
        {
            Gauge->SetVisibility(false);
            Lamp->SetVisibility(false);
            if (Stacks)
            {
                Stacks->ClearInstances();
            }
            for (auto Model : Visual.Contents)
            {
                if (Model.IsValid())
                {
                    Model->DestroyComponent();
                }
            }
            Visual.Contents.Reset();
            Visual.LastRevision = -1;
            Visual.LastSpecialCount = 0;
            Visual.LastFill = 0;
            continue;
        }
        const auto& Part = Assembly.Parts[Visual.PartIndex];
        const FVector Half = Part.Box.SizeCm * 0.5;

        // Rebuild on revision, including swaps that leave the occupied count unchanged.
        if (Visual.LastRevision != Binding->Hold->GetRevision())
        {
            if (Stacks)
            {
                Stacks->ClearInstances();
                const int32 Used = Binding->Hold->GetUsed();
                for (int32 Index = 0; Index < Used; ++Index)
                {
                    const int32 Column = Index % 25;
                    const FVector Offset((Column % 5 - 2) * Half.X * 0.32, (Column / 5 - 2) * Half.Y * 0.32,
                        Half.Z * (-0.63 + (Index / 25) * 0.38));
                    Stacks->AddInstance(FTransform(Part.Box.Rotation,
                        Part.Box.CenterCm + Part.Box.Rotation.RotateVector(Offset), Half * 0.0029));
                }
            }
            Visual.LastSpecialCount = 0;
            for (const auto& Item : Binding->Hold->GetContents())
            {
                if (Item.Kind != BTB::Salvage::ECargoKind::SpecialPart)
                {
                    continue;
                }
                const int32 Slot = Visual.LastSpecialCount++;
                if (!Visual.Contents.IsValidIndex(Slot))
                {
                    auto* Model = NewObject<UStaticMeshComponent>(Vehicle);
                    Model->SetupAttachment(Vehicle->GetHull());
                    Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    Model->SetCastShadow(false);
                    Model->RegisterComponent();
                    Visual.Contents.Add(Model);
                }
                const auto* Definition = Vehicle->GetCatalog().FindByPredicate([&Item](const auto& Def)
                {
                    return Def.UnityPath == Item.ResourcePath;
                });
                auto* Mesh = Definition ? BTB::PartArt::LoadMesh(*Definition) : nullptr;
                if (!Mesh)
                {
                    Mesh = Gauge->GetStaticMesh();
                }
                const FVector Offset = Half * FVector(Slot & 1 ? 0.43 : -0.43,
                    Slot & 2 ? 0.43 : -0.43, Slot & 4 ? 0.43 : -0.43);
                const FTransform Cell(Part.Box.Rotation, Part.Box.CenterCm + Part.Box.Rotation.RotateVector(Offset),
                    Half * 0.0075);
                auto* Model = Visual.Contents[Slot].Get();
                Model->SetStaticMesh(Mesh);
                Model->SetRelativeTransform(BTB::PartArt::FitMesh(*Mesh, Cell));
            }
            while (Visual.Contents.Num() > Visual.LastSpecialCount)
            {
                if (auto* Model = Visual.Contents.Pop().Get())
                {
                    Model->DestroyComponent();
                }
            }
        }
        const float Fill = FMath::Clamp(Binding->Hold->GetUsed() /
            static_cast<float>(FMath::Max(1, Binding->Hold->GetCapacity())), 0.0f, 1.0f);
        const bool bPowered = Binding->Hold->IsOperational();
        const int32 Revision = Binding->Hold->GetRevision();
        if (Revision == Visual.LastRevision && bPowered == Visual.bLastPowered && Fill == Visual.LastFill)
        {
            continue;
        }
        Visual.LastRevision = Revision;
        Visual.bLastPowered = bPowered;
        Visual.LastFill = Fill;

        const float BarHeight = FMath::Max(2.0f, Part.Box.SizeCm.Z * 0.55f * Fill);
        const FVector BarSize(FMath::Max(2.0f, Part.Box.SizeCm.X * 0.08f),
            FMath::Max(2.0f, Part.Box.SizeCm.Y * 0.16f), BarHeight);
        Gauge->SetRelativeScale3D(BarSize / 100.0f);
        Gauge->SetRelativeLocation(Part.Box.CenterCm + Part.Box.Rotation.RotateVector(
            FVector(Half.X + 3.0, 0.0, -Half.Z + BarHeight * 0.5f)));
        Gauge->SetVisibility(Fill > 0.001f);

        FLinearColor KindColor(1.0f, 0.75f, 0.1f, 1.0f);
        switch (Binding->Hold->GetKind())
        {
        case BTB::Salvage::ECargoKind::SpecialPart:
            KindColor = FLinearColor(0.2f, 0.9f, 1.0f);
            break;
        case BTB::Salvage::ECargoKind::Technology:
            KindColor = FLinearColor(0.75f, 0.4f, 1.0f);
            break;
        default:
            break;
        }
        GaugeMaterial->SetVectorParameterValue(TEXT("Tint"), KindColor);
        GaugeMaterial->SetScalarParameterValue(TEXT("Strength"), 1.0f);
        LampMaterial->SetVectorParameterValue(TEXT("Tint"),
            bPowered ? FLinearColor(0.2f, 1.0f, 0.3f) : FLinearColor(1.0f, 0.15f, 0.1f));
        LampMaterial->SetScalarParameterValue(TEXT("Strength"), bPowered ? 1.3f : 0.5f);
    }
}

void UBTBSalvageSession::DestroyCargoVisuals()
{
    for (FHoldVisual& Visual : Visuals)
    {
        if (UStaticMeshComponent* Gauge = Visual.Gauge.Get())
        {
            Gauge->DestroyComponent();
        }
        if (UStaticMeshComponent* Lamp = Visual.Lamp.Get())
        {
            Lamp->DestroyComponent();
        }
        if (auto* Stacks = Visual.CoinStacks.Get())
        {
            Stacks->DestroyComponent();
        }
        for (auto Model : Visual.Contents)
        {
            if (Model.IsValid())
            {
                Model->DestroyComponent();
            }
        }
    }
    Visuals.Reset();
}

bool UBTBSalvageSession::TryGetCargoVisual(const FString& PartId, float& OutFill, bool& bOutPowered) const
{
    const FHoldVisual* Visual = Visuals.FindByPredicate(
        [&PartId](const FHoldVisual& Candidate) { return Candidate.PartId == PartId; });
    if (!Visual)
    {
        return false;
    }
    OutFill = Visual->LastFill;
    bOutPowered = Visual->bLastPowered;
    return true;
}

bool UBTBSalvageSession::TryGetCargoSpecialCount(const FString& PartId, int32& OutCount) const
{
    const FHoldVisual* Visual = Visuals.FindByPredicate(
        [&PartId](const FHoldVisual& Candidate) { return Candidate.PartId == PartId; });
    if (!Visual)
    {
        return false;
    }
    OutCount = FMath::Max(0, Visual->LastSpecialCount);
    return true;
}

void UBTBSalvageSession::RestoreRefittedHolds(const ABTBVehicle& Vehicle)
{
    if (Carrier.Get() != &Vehicle)
    {
        return;
    }
    SpawnMissingCollectors();
    for (FHoldBinding& Binding : Holds)
    {
        if (Vehicle.IsPartAlive(Binding.PartIndex) && Binding.Hold->IsReleased())
        {
            // The old cargo already became loot. Refit restores an empty hold.
            Binding.Hold->Restore({});
        }
    }
}

void UBTBSalvageSession::ReleaseCarrierHold(int32 PartIndex, const FString&, const FVector& Position)
{
    const FHoldBinding* Binding = Holds.FindByPredicate([PartIndex](const FHoldBinding& Hold)
    {
        return Hold.PartIndex == PartIndex;
    });
    if (!Binding || Binding->Hold->IsReleased())
    {
        return;
    }

    // Release incoming cargo claims before the hold clears the matching reservations.
    for (ABTBLootDrop* Drop : Drops)
    {
        if (IsValid(Drop) && !Drop->IsConsumed() && Binding->Hold->IsReservedBy(Drop->GetDropId()))
        {
            Drop->ReleaseClaim();
        }
    }
    Binding->Hold->ReleaseContents([this, &Position](const BTB::Salvage::FCargoItem& Item)
    {
        SpawnDrop(Item, Position + Random.VRand() * (65.0f * FMath::Pow(Random.FRand(), 1.0f / 3.0f)));
    });
}

ABTBLootDrop* UBTBSalvageSession::FindLootDrop(const FString& DropId) const
{
    for (ABTBLootDrop* Drop : Drops)
    {
        if (IsValid(Drop) && Drop->GetDropId() == DropId)
        {
            return Drop;
        }
    }
    return nullptr;
}

int32 UBTBSalvageSession::FindPowerNode(const ABTBVehicle& Vehicle, int32 PartIndex)
{
    // Fracture compacts the live power array, while the design part indices stay stable.
    return Vehicle.GetPowerNodes().IndexOfByPredicate([PartIndex](const BTB::Power::FPowerNode& Node)
    {
        return Node.PartIndex == PartIndex;
    });
}

void UBTBSalvageSession::ApplyPower()
{
    ABTBVehicle* Defender = Carrier.Get();
    UBTBSimulationSubsystem* Simulation = GetWorld() ? GetWorld()->GetSubsystem<UBTBSimulationSubsystem>() : nullptr;
    const bool bAlive = Defender && !Defender->IsCockpitDestroyed();
    TConstArrayView<BTB::Power::FPowerNodeState> States;
    if (Simulation && Defender)
    {
        States = Simulation->GetPowerStates(Defender->GetUnit());
    }

    for (FHoldBinding& Binding : Holds)
    {
        const bool bRetained = bAlive && Defender->IsPartAlive(Binding.PartIndex);
        const int32 Node = bRetained ? FindPowerNode(*Defender, Binding.PartIndex) : INDEX_NONE;
        Binding.Hold->SetOperational(States.IsValidIndex(Node) && States[Node].bWorking);
        if (States.IsValidIndex(Node))
        {
            Simulation->SetLoadRequested(Defender->GetUnit(), Node, Binding.Hold->GetReservedCount() > 0);
        }
    }

    for (const ABTBCollectionBot* Bot : Bots)
    {
        if (!IsValid(Bot))
        {
            continue;
        }
        const int32 PartIndex = BotParts.FindChecked(Bot->GetBotId());
        const int32 Node = bAlive && Defender->IsPartAlive(PartIndex) ? FindPowerNode(*Defender, PartIndex) : INDEX_NONE;
        if (States.IsValidIndex(Node))
        {
            Simulation->SetLoadRequested(Defender->GetUnit(), Node, !Bot->IsDocked() || Bot->GetMission().HasTarget());
        }
    }
    UpdateCargoVisuals();
}

void UBTBSalvageSession::UpdateCollection(float DeltaSeconds)
{
    ApplyPower();
    if (!bCollectionActive)
    {
        return;
    }
    ABTBVehicle* Defender = Carrier.Get();
    if (!IsOwnerOperational())
    {
        return;
    }

    const FTransform DefenderTransform = Defender->GetActorTransform();
    for (int32 Index = Drops.Num() - 1; Index >= 0; --Index)
    {
        ABTBLootDrop* Drop = Drops[Index];
        if (!IsValid(Drop) || Drop->IsConsumed())
        {
            Drops.RemoveAt(Index);
            continue;
        }
        if (Drop->IsCarried() || !Drop->IsAvailable() ||
            Drop->GetItem().Kind == BTB::Salvage::ECargoKind::SpecialPart)
        {
            continue;
        }

        FHoldBinding* Best = nullptr;
        FVector BestPosition = FVector::ZeroVector;
        float BestDistanceSquared = AttractRangeCm * AttractRangeCm;
        for (FHoldBinding& Binding : Holds)
        {
            if (!Defender->IsPartAlive(Binding.PartIndex) || Binding.Hold->GetKind() != Drop->GetItem().Kind ||
                !Binding.Hold->CanReceive(Drop->GetItem(), Drop->GetDropId()))
            {
                continue;
            }
            const FVector HoldPosition = DefenderTransform.TransformPosition(Binding.LocalOffset);
            const float DistanceSquared = static_cast<float>(FVector::DistSquared(HoldPosition, Drop->GetActorLocation()));
            if (DistanceSquared < BestDistanceSquared)
            {
                BestDistanceSquared = DistanceSquared;
                Best = &Binding;
                BestPosition = HoldPosition;
            }
        }

        // A moving carrier can leave range or make another hold nearer before the packet arrives.
        for (auto& Binding : Holds)
        {
            if (&Binding != Best)
            {
                Binding.Hold->ReleaseReservation(Drop->GetDropId());
            }
        }
        if (!Best)
        {
            continue;
        }

        // A packet reserves before power, exactly like the source attraction path; the hold powers up on the
        // next rebuild and only then accepts the store.
        if (!Best->Hold->IsReservedBy(Drop->GetDropId()))
        {
            Best->Hold->Reserve(Drop->GetItem(), Drop->GetDropId());
        }
        if (!Best->Hold->IsOperational())
        {
            continue;
        }

        Drop->StopScatter();
        const FVector Moved = FMath::VInterpConstantTo(Drop->GetActorLocation(), BestPosition, DeltaSeconds, 1200.0f);
        Drop->SetActorLocation(Moved);
        if (FVector::DistSquared(Moved, BestPosition) <= 900.0f)
        {
            const int32 Stored = Best->Hold->Store(Drop->GetItem(), Drop->GetDropId());
            if (Stored > 0)
            {
                Best->Hold->ReleaseReservation(Drop->GetDropId());
                UBTBAudioSubsystem::Notify(this, BTB::Audio::EBTBSfx::Cargo);
                Drop->DeliverPartial(Drop->GetItem().Amount - Stored);
                if (Drop->IsConsumed())
                {
                    Drops.RemoveAt(Index);
                }
            }
        }
    }
}

int32 UBTBSalvageSession::GetDropCount() const
{
    int32 Count = 0;
    for (const ABTBLootDrop* Drop : Drops)
    {
        Count += IsValid(Drop) && !Drop->IsConsumed() ? 1 : 0;
    }
    return Count;
}

int32 UBTBSalvageSession::CountRetainedCargo(BTB::Salvage::ECargoKind Kind) const
{
    const ABTBVehicle* Defender = Carrier.Get();
    if (!Defender || Defender->IsCockpitDestroyed())
    {
        return 0;
    }

    int32 Count = 0;
    for (const FHoldBinding& Binding : Holds)
    {
        if (!Defender->IsPartAlive(Binding.PartIndex) || Binding.Hold->GetKind() != Kind)
        {
            continue;
        }
        for (const BTB::Salvage::FCargoItem& Item : Binding.Hold->GetContents())
        {
            Count += Item.Amount;
        }
    }
    return Count;
}

int32 UBTBSalvageSession::GetDeliveries() const
{
    int32 Count = 0;
    for (const ABTBCollectionBot* Bot : Bots)
    {
        Count += IsValid(Bot) ? Bot->GetDeliveries() : 0;
    }
    return Count;
}

bool UBTBSalvageSession::IsOwnerOperational() const
{
    const auto* Vehicle = Carrier.Get();
    return Vehicle && !Vehicle->IsCockpitDestroyed();
}

bool UBTBSalvageSession::IsBotPowered(const FString& BotId) const
{
    const auto* Vehicle = Carrier.Get();
    const int32* PartIndex = BotParts.Find(BotId);
    auto* Simulation = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    if (!Simulation || !Vehicle || !PartIndex || !Vehicle->IsPartAlive(*PartIndex))
    {
        return false;
    }
    const auto States = Simulation->GetPowerStates(Vehicle->GetUnit());
    const int32 Node = FindPowerNode(*Vehicle, *PartIndex);
    return States.IsValidIndex(Node) && States[Node].bWorking;
}

TArray<BTB::Salvage::FCargoOwnerRecord> UBTBSalvageSession::CaptureReturnRecords() const
{
    TArray<BTB::Salvage::FCargoOwnerRecord> Records;
    if (!IsOwnerOperational())
    {
        return Records;
    }
    const auto& Vehicle = *Carrier.Get();
    for (const FHoldBinding& Binding : Holds)
    {
        if (Vehicle.IsPartAlive(Binding.PartIndex))
        {
            auto& Record = Records.AddDefaulted_GetRef();
            Record.PartId = Binding.PartId;
            Record.OwnerId = OwnerId;
            Record.bPlayerOwned = true;
            Record.bHasCockpit = true;
            Record.Hold = Binding.Hold.Get();
        }
    }
    return Records;
}

bool UBTBSalvageSession::HasBotPowerSupply(const FString& BotId) const
{
    const auto* Vehicle = Carrier.Get();
    const int32* Part = BotParts.Find(BotId);
    const auto* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    if (!Vehicle || !Part || !Vehicle->IsPartAlive(*Part) || !Sim || !IsOwnerOperational())
    {
        return false;
    }
    const int32 Node = FindPowerNode(*Vehicle, *Part);
    const auto States = Sim->GetPowerStates(Vehicle->GetUnit());
    const auto Nodes = Vehicle->GetPowerNodes();
    return States.IsValidIndex(Node) && Nodes.IsValidIndex(Node) && Nodes[Node].bEnabled &&
        States[Node].PotentialPower > 0.0f && States[Node].PotentialPower >= Nodes[Node].MinWorkingPower;
}

bool UBTBSalvageSession::AreBotsIdle() const
{
    if (!bCollectionActive)
    {
        return true;
    }
    for (const ABTBCollectionBot* Bot : Bots)
    {
        if (!IsValid(Bot))
        {
            continue;
        }
        if (!Bot->IsDocked() || (Bot->GetMission().HasTarget() && HasBotPowerSupply(Bot->GetBotId())))
        {
            return false;
        }
    }

    // Do not settle the return while a reachable special part still waits for a collector; otherwise the
    // settlement can beat the next scan interval and silently lose loot.
    const ABTBVehicle* Defender = Carrier.Get();
    if (!Defender || !IsOwnerOperational() || !Bots.ContainsByPredicate([this](const ABTBCollectionBot* Bot)
        { return IsValid(Bot) && HasBotPowerSupply(Bot->GetBotId()); }))
    {
        return true;
    }
    bool bHasCapacity = false;
    for (const FHoldBinding& Binding : Holds)
    {
        if (Defender->IsPartAlive(Binding.PartIndex) &&
            Binding.Hold->GetKind() == BTB::Salvage::ECargoKind::SpecialPart && Binding.Hold->GetFree() > 0)
        {
            bHasCapacity = true;
            break;
        }
    }
    if (!bHasCapacity)
    {
        return true;
    }

    const FVector Home = Defender->GetActorLocation();
    for (const ABTBLootDrop* Drop : Drops)
    {
        if (!IsValid(Drop) || Drop->IsConsumed() || !Drop->IsAvailable() ||
            Drop->GetItem().Kind != BTB::Salvage::ECargoKind::SpecialPart)
        {
            continue;
        }
        if (FVector::DistSquared(Drop->GetActorLocation(), Home) <= 6000.0f * 6000.0f)
        {
            return false;
        }
    }
    return true;
}

void UBTBSalvageSession::FinishRecovery()
{
    bCollectionActive = false;
    for (ABTBCollectionBot* Bot : Bots)
    {
        if (IsValid(Bot))
        {
            Bot->RecoverAtDock();
        }
    }
    // Include orphaned claims whose collector was destroyed before return finished.
    for (ABTBLootDrop* Drop : Drops)
    {
        if (IsValid(Drop))
        {
            Drop->ReleaseClaim();
            for (auto& Binding : Holds)
            {
                Binding.Hold->ReleaseReservation(Drop->GetDropId());
            }
        }
    }
}

void UBTBSalvageSession::BuildBotMissionViews(const FString& BotId, TArray<BTB::Bots::FBotLootView>& OutLoot,
    TArray<BTB::Bots::FBotHoldView>& OutHolds) const
{
    OutLoot.Reset();
    OutHolds.Reset();
    for (const ABTBLootDrop* Drop : Drops)
    {
        // Coins and technology are attracted directly. Copy only packets this bot can use.
        if (!IsValid(Drop) || Drop->IsConsumed() || Drop->GetItem().Kind != BTB::Salvage::ECargoKind::SpecialPart ||
            (!Drop->IsAvailable() && !Drop->IsClaimedBy(BotId)))
        {
            continue;
        }
        BTB::Bots::FBotLootView& View = OutLoot.AddDefaulted_GetRef();
        View.Id = Drop->GetDropId();
        View.Position = Drop->GetActorLocation();
        View.Kind = Drop->GetItem().Kind;
        View.bAvailable = Drop->IsAvailable();
        View.bCarried = Drop->IsCarried();
        View.bClaimedByMe = Drop->IsClaimedBy(BotId);
        View.Amount = Drop->GetItem().Amount;
    }

    const ABTBVehicle* Defender = Carrier.Get();
    const FTransform DefenderTransform = Defender ? Defender->GetActorTransform() : FTransform::Identity;
    for (const FHoldBinding& Binding : Holds)
    {
        if (!Defender || !Defender->IsPartAlive(Binding.PartIndex) ||
            Binding.Hold->GetKind() != BTB::Salvage::ECargoKind::SpecialPart)
        {
            continue;
        }
        BTB::Bots::FBotHoldView& View = OutHolds.AddDefaulted_GetRef();
        View.Id = Binding.PartId;
        View.OwnerId = OwnerId;
        View.Position = DefenderTransform.TransformPosition(Binding.LocalOffset);
        View.bOperational = Binding.Hold->IsOperational();
        View.Kind = Binding.Hold->GetKind();
        View.Free = Binding.Hold->GetFree();
    }
}

bool UBTBSalvageSession::TryClaimLoot(const FString& DropId, const FString& HoldId, const FString& BotId)
{
    ABTBLootDrop* Drop = FindLootDrop(DropId);
    if (!Drop || !Drop->IsAvailable())
    {
        return false;
    }

    FHoldBinding* Binding = Holds.FindByPredicate(
        [&HoldId](const FHoldBinding& Candidate) { return Candidate.PartId == HoldId; });
    const auto* Vehicle = Carrier.Get();
    if (!Binding || !Vehicle || !Vehicle->IsPartAlive(Binding->PartIndex) ||
        !Binding->Hold->Reserve(Drop->GetItem(), DropId))
    {
        return false;
    }
    if (!Drop->Claim(BotId, HoldId))
    {
        Binding->Hold->ReleaseReservation(DropId);
        return false;
    }
    return true;
}

void UBTBSalvageSession::ReleaseBotClaims(const FString& BotId)
{
    for (ABTBLootDrop* Drop : Drops)
    {
        if (!IsValid(Drop) || Drop->IsConsumed() || !Drop->IsClaimedBy(BotId))
        {
            continue;
        }
        for (FHoldBinding& Binding : Holds)
        {
            Binding.Hold->ReleaseReservation(Drop->GetDropId());
        }
        Drop->ReleaseClaim();
    }
}

void UBTBSalvageSession::CarryLoot(const FString& DropId, AActor* Collector)
{
    if (ABTBLootDrop* Drop = FindLootDrop(DropId))
    {
        Drop->Carry(Collector);
    }
}

int32 UBTBSalvageSession::DeliverBotCargo(const FString& DropId, const FString& HoldId)
{
    ABTBLootDrop* Drop = FindLootDrop(DropId);
    FHoldBinding* Binding = Holds.FindByPredicate(
        [&HoldId](const FHoldBinding& Candidate) { return Candidate.PartId == HoldId; });
    if (!Drop || Drop->IsConsumed() || !Binding)
    {
        return 0;
    }

    // An unpowered hold keeps the claim and reservation so the bot retries after the next power rebuild.
    if (!Binding->Hold->IsOperational())
    {
        return 0;
    }

    const int32 Stored = Binding->Hold->Store(Drop->GetItem(), DropId);
    Binding->Hold->ReleaseReservation(DropId);
    if (Stored <= 0)
    {
        Drop->ReleaseClaim();
        return 0;
    }

    UBTBAudioSubsystem::Notify(this, BTB::Audio::EBTBSfx::Cargo);
    const int32 Remaining = Drop->GetItem().Amount - Stored;
    if (Remaining > 0)
    {
        Drop->DeliverPartial(Remaining);
    }
    else
    {
        Drop->Consume();
    }
    return Stored;
}
