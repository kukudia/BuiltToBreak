// Meteor presentation, physics and impact cleanup.
#include "Weather/BTBMeteor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Weather/WeatherDirector.h"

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
    // The source meteor is a short-lived physical projectile; the impact ends it.
    SetLifeSpan(0.1f);
}
