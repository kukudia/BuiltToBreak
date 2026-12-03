// Salvage packet presentation and claim state.
#include "Salvage/BTBLootDrop.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Siege/BTBSiegeStage.h"
#include "UObject/ConstructorHelpers.h"

ABTBLootDrop::ABTBLootDrop()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Packet"));
    SetRootComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube.Succeeded())
    {
        Mesh->SetStaticMesh(Cube.Object);
    }
    Mesh->SetRelativeScale3D(FVector(0.3f));
}

void ABTBLootDrop::Initialize(const BTB::Salvage::FCargoItem& InItem, ABTBSiegeStage* InStage,
    const FVector& InPosition, int32 InIndex)
{
    Item = InItem;
    Stage = InStage;
    DropId = FString::Printf(TEXT("loot-%d"), InIndex);
    SetActorLocation(InPosition);
    VisualPhase = static_cast<float>(FMath::Fmod(InIndex * 0.6180339887, 1.0));
    // Coins are small, technology medium and special parts large enough to read from the cockpit.
    const float Scale = Item.Kind == BTB::Salvage::ECargoKind::Coins
        ? 0.18f
        : Item.Kind == BTB::Salvage::ECargoKind::Technology ? 0.28f : 0.45f;
    Mesh->SetRelativeScale3D(FVector(Scale));
}

bool ABTBLootDrop::Claim(const FString& BotId, const FString& HoldId)
{
    if (!IsAvailable() || BotId.IsEmpty() || HoldId.IsEmpty())
    {
        return false;
    }
    ClaimedBy = BotId;
    DestinationHoldId = HoldId;
    return true;
}

void ABTBLootDrop::ReleaseClaim()
{
    if (bCarried)
    {
        Carrier = nullptr;
        bCarried = false;
    }
    ClaimedBy.Reset();
    DestinationHoldId.Reset();
}

void ABTBLootDrop::Carry(AActor* CarrierActor)
{
    if (!ClaimedBy.IsEmpty() && !bConsumed && CarrierActor)
    {
        Carrier = CarrierActor;
        bCarried = true;
    }
}

void ABTBLootDrop::Consume()
{
    bConsumed = true;
    bCarried = false;
    Carrier = nullptr;
    ClaimedBy.Reset();
    DestinationHoldId.Reset();
    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);
    SetActorTickEnabled(false);
    Destroy();
}

void ABTBLootDrop::DeliverPartial(int32 RemainingAmount)
{
    Item.Amount = RemainingAmount;
    if (Item.Amount <= 0)
    {
        Consume();
        return;
    }
    ReleaseClaim();
}

void ABTBLootDrop::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bConsumed)
    {
        return;
    }

    if (bCarried)
    {
        if (const AActor* CarrierActor = Carrier.Get())
        {
            SetActorLocation(CarrierActor->GetActorLocation() + FVector(0.0f, 0.0f, -65.0f));
        }
        return;
    }

    const float Time = GetWorld()->GetTimeSeconds();
    const FRotator Spin(0.0f, Time * 65.0f + VisualPhase * 360.0f, 0.0f);
    SetActorRotation(Spin);
}
