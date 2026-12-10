// Meteor presentation, physics and impact cleanup.
#include "Weather/BTBMeteor.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gameplay/BTBEnvironmentBlast.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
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

    // Use the actual impact location even when a ship or hangar takes the first hit.
    // A meter-scale rock needs a wider blast to reach the seams of large structural blocks.
    const FVector Origin = Hit.ImpactPoint - Hit.ImpactNormal * 50.0;
    const double Radius = FMath::Max(500.0, 2.0 * Mesh->Bounds.SphereRadius);
    GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, Origin, Radius]()
    {
        // Chaos must finish dispatching this hit before terrain and module collision can change.
        BTB::Gameplay::ApplyEnvironmentBlast(*this, Origin, Radius, 200.0);
    }));
}
