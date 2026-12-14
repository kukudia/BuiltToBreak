// Salvage packet presentation and claim state.
#include "Salvage/BTBLootDrop.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr float ScatterSeconds = 0.6f;
}

ABTBLootDrop::ABTBLootDrop()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("DropAnchor")));
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Packet"));
    Mesh->SetupAttachment(GetRootComponent());
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube.Succeeded())
    {
        Mesh->SetStaticMesh(Cube.Object);
    }
    Mesh->SetRelativeScale3D(FVector(0.3f));
}

void ABTBLootDrop::Initialize(const BTB::Salvage::FCargoItem& InItem, const FVector& InPosition, int32 InIndex)
{
    Item = InItem;
    DropId = FString::Printf(TEXT("loot-%d"), InIndex);
    SetActorLocation(InPosition);
    VisualPhase = static_cast<float>(FMath::Fmod(InIndex * 0.6180339887, 1.0));
    SpawnedAt = GetWorld()->GetTimeSeconds();
    FRandomStream Random(InIndex);
    const double Angle = VisualPhase * 2.0 * PI;
    const double RadialSpeed = 250.0 * FMath::Sqrt(Random.FRand());
    ScatterVelocity = FVector(FMath::Cos(Angle) * RadialSpeed, FMath::Sin(Angle) * RadialSpeed,
        Random.FRandRange(50.0f, 125.0f));
    ScatterRemaining = ScatterSeconds;
    RefreshLabel();
    // Coins are small, technology medium and special parts large enough to read from the cockpit.
    const float Scale = Item.Kind == BTB::Salvage::ECargoKind::Coins
        ? 0.18f
        : Item.Kind == BTB::Salvage::ECargoKind::Technology ? 0.28f : 0.45f;
    Mesh->SetRelativeScale3D(FVector(Scale));
}

bool ABTBLootDrop::TryStack(const BTB::Salvage::FCargoItem& Other)
{
    if (!IsAvailable() || !Other.IsValid() || Item.Kind != Other.Kind ||
        Item.ResourcePath != Other.ResourcePath || Other.Amount > MAX_int32 - Item.Amount)
    {
        return false;
    }
    Item.Amount += Other.Amount;
    RefreshLabel();
    return true;
}

void ABTBLootDrop::RefreshLabel()
{
    using BTB::Salvage::ECargoKind;
    const FString Name = Item.Kind == ECargoKind::SpecialPart
        ? FPaths::GetBaseFilename(Item.ResourcePath) : BTB::Salvage::FCargoItem::KindToString(Item.Kind);
    Label = FString::Printf(TEXT("%s +%d"), *Name, Item.Amount);
}

FLinearColor ABTBLootDrop::GetBeaconColor() const
{
    using BTB::Salvage::ECargoKind;
    switch (Item.Kind)
    {
    case ECargoKind::Coins: return FLinearColor(1.0f, 0.76f, 0.25f);
    case ECargoKind::Technology: return FLinearColor(0.35f, 0.85f, 1.0f);
    default: return FLinearColor(0.78f, 0.55f, 1.0f);
    }
}

float ABTBLootDrop::GetBeaconFlash() const
{
    return FMath::Clamp(static_cast<float>(1.0 - (GetWorld()->GetTimeSeconds() - SpawnedAt) / 0.45),
        0.0f, 1.0f);
}

bool ABTBLootDrop::Claim(const FString& BotId, const FString& HoldId)
{
    if (!IsAvailable() || BotId.IsEmpty() || HoldId.IsEmpty())
    {
        return false;
    }
    StopScatter();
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
    RefreshLabel();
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
        Mesh->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
        if (const AActor* CarrierActor = Carrier.Get())
        {
            SetActorLocation(CarrierActor->GetActorLocation() + FVector(0.0f, 0.0f, -65.0f));
        }
        return;
    }

    if (ScatterRemaining > 0.0f)
    {
        const float Step = FMath::Min(DeltaSeconds, ScatterRemaining);
        const FVector Start = GetActorLocation();
        const FVector Offset = ScatterVelocity * (ScatterRemaining / ScatterSeconds) * Step;
        ScatterRemaining -= Step;
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBLootScatter), false, this);
        if (!GetWorld()->SweepSingleByChannel(Hit, Start, Start + Offset, FQuat::Identity, ECC_Visibility,
            FCollisionShape::MakeSphere(15.0f), Query))
        {
            SetActorLocation(Start + Offset);
        }
        else
        {
            StopScatter();
        }
    }

    // Keep the interaction anchor still while only the mesh hovers and spins.
    const double Time = GetWorld()->GetTimeSeconds();
    const double Phase = VisualPhase * 2.0 * PI;
    const double HoverCm = 12.0 * FMath::Sin(Time * 0.8 * 2.0 * PI + Phase);
    const FRotator Spin(0.0, Time * 65.0 + VisualPhase * 360.0, 0.0);
    Mesh->SetRelativeLocationAndRotation(FVector(0.0, 0.0, HoverCm), Spin);
}
