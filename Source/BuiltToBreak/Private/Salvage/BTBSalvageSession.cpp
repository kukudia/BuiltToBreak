// Maps exploration fracture and wreck expiry to the source salvage rules and owns the resulting actors.
#include "Salvage/BTBSalvageSession.h"

#include "Engine/World.h"
#include "Salvage/BTBLootDrop.h"
#include "Sim/BTBFragment.h"
#include "Sim/BTBVehicle.h"

void UBTBSalvageSession::Start(int32 Seed)
{
    Random.Initialize(Seed);
}

void UBTBSalvageSession::WatchEnemy(ABTBVehicle& Vehicle)
{
    Vehicle.OnPartDestroyed.AddUObject(this, &UBTBSalvageSession::ConvertModule);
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

    FActorSpawnParameters Params;
    Params.Owner = GetOwner();
    Params.OverrideLevel = GetOwner()->GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (auto* Drop = GetWorld()->SpawnActor<ABTBLootDrop>(Position, FRotator::ZeroRotator, Params))
    {
        Drop->Initialize(Conversion.Drop, Position, ++DropSerial);
        Drops.RemoveAll([](const auto& Entry) { return !IsValid(Entry); });
        Drops.Add(Drop);
    }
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
