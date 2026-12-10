// Meteor presentation, physics and impact cleanup.
#include "Weather/BTBMeteor.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Siege/BTBSiegeIsland.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/BTBStructureActor.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Weather/WeatherDirector.h"
#include "World/BTBWorldColumnActor.h"
#include "World/BTBWorldStage.h"

ABTBMeteor::ABTBMeteor()
{
    PrimaryActorTick.bCanEverTick = false;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Meteor"));
    SetRootComponent(Mesh);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (Sphere.Succeeded())
    {
        Mesh->SetStaticMesh(Sphere.Object);
    }
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Mesh->SetCollisionObjectType(ECC_PhysicsBody);
    Mesh->SetCollisionResponseToAllChannels(ECR_Block);
    Mesh->SetNotifyRigidBodyCollision(true);
    Mesh->SetEnableGravity(false);
    Mesh->BodyInstance.bUseCCD = true;
    FlightGlow = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlightGlow"));
    FlightGlow->SetupAttachment(Mesh);
    FlightGlow->SetLightColor(FLinearColor(1.0f, 0.32f, 0.07f));
    FlightGlow->SetIntensity(1600.0f);
    FlightGlow->SetCastShadows(false);
    if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
    {
        if (UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this))
        {
            Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.9f, 0.25f, 0.08f));
            Mesh->SetMaterial(0, Material);
        }
    }
}

void ABTBMeteor::Initialize(const BTB::Weather::FMeteorSpawn& Spawn, float LifetimeSeconds)
{
    SetActorScale3D(FVector(Spawn.Scale));
    FlightGlow->SetAttenuationRadius(250.0f * Spawn.Scale);
    Mesh->OnComponentHit.AddDynamic(this, &ABTBMeteor::HandleHit);
    Mesh->SetSimulatePhysics(true);
    Mesh->SetMassOverrideInKg(NAME_None, FMath::Max(1.0f, Spawn.MassKg), true);
    Mesh->SetPhysicsLinearVelocity(Spawn.VelocityCmPerSec);
    Mesh->SetPhysicsAngularVelocityInRadians(Spawn.AngularVelocityRadPerSec);
    SetLifeSpan(FMath::Max(0.2f, LifetimeSeconds));
}

void ABTBMeteor::HandleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
    FVector NormalImpulse, const FHitResult& Hit)
{
    if (bImpacted)
    {
        return;
    }
    bImpacted = true;
    FlightGlow->SetVisibility(false);
    // Only end the flight presentation. The same body remains physical and can bounce.
    SetLifeSpan(5.0f);

    const auto* Column = Cast<ABTBWorldColumnActor>(OtherActor);
    AActor* Terrain = Column ? Column->GetOwner() : nullptr;
    auto* Exploration = Cast<ABTBWorldStage>(Terrain);
    auto* Island = Cast<ABTBSiegeIsland>(Terrain);
    const double CellSizeCm = Island ? Island->GetCellSizeCm() : Exploration ? Exploration->GetSettings().CellSizeCm : 0.0;
    if (CellSizeCm > 0.0)
    {
        // The contact lies on the surface, while terrain damage samples the interior of each cell.
        const FVector Impact = Hit.ImpactPoint - Hit.ImpactNormal * (CellSizeCm * 0.5f);
        const double RadiusCm = FMath::Max<double>(CellSizeCm * 1.5f, Mesh->Bounds.SphereRadius);
        // Rebuild collision after Chaos has finished dispatching this batch of hits.
        GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Terrain,
            [Terrain = TWeakObjectPtr<AActor>(Terrain), Impact, RadiusCm]()
            {
                if (auto* ActiveIsland = Cast<ABTBSiegeIsland>(Terrain.Get()))
                {
                    if (auto* Stage = Cast<ABTBSiegeStage>(ActiveIsland->GetOwner()))
                    {
                        Stage->DamageTerrainSphere(Impact, RadiusCm, 200.0);
                        Stage->DamageBaseSphere(Impact, RadiusCm, 200.0);
                    }
                }
                else if (auto* ActiveStage = Cast<ABTBWorldStage>(Terrain.Get()))
                {
                    ActiveStage->DamageTerrainSphere(Impact, RadiusCm, 200.0);
                    ActiveStage->DamageBuildingsSphere(Impact, RadiusCm, 200.0);
                }
            }));
    }
    else if (const auto* Building = Cast<ABTBStructureActor>(OtherActor))
    {
        if (auto* Stage = Cast<ABTBWorldStage>(Building->GetOwner()))
        {
            const FVector Impact = Hit.ImpactPoint;
            const double RadiusCm = FMath::Max<double>(Stage->GetSettings().CellSizeCm * 1.5f, Mesh->Bounds.SphereRadius);
            GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Stage,
                [Stage, Impact, RadiusCm]() { Stage->DamageBuildingsSphere(Impact, RadiusCm, 200.0); }));
        }
        else if (auto* Siege = Cast<ABTBSiegeStage>(Building->GetOwner()))
        {
            const FVector Impact = Hit.ImpactPoint;
            const double RadiusCm = FMath::Max(150.0, Mesh->Bounds.SphereRadius);
            GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Siege,
                [Siege, Impact, RadiusCm]() { Siege->DamageBaseSphere(Impact, RadiusCm, 200.0); }));
        }
    }
}
