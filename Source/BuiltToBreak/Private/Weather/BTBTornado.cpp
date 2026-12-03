// Tornado funnel rotation and wind force.
#include "Weather/BTBTornado.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Gameplay/BTBWorldGameMode.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "UObject/ConstructorHelpers.h"
#include "Weather/WeatherDirector.h"

ABTBTornado::ABTBTornado()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    Funnel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Funnel"));
    SetRootComponent(Funnel);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if (Cylinder.Succeeded())
    {
        Funnel->SetStaticMesh(Cylinder.Object);
  }
    Funnel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Funnel->SetCastShadow(false);
    Funnel->SetRelativeScale3D(FVector(3.2f, 3.2f, 26.0f));
    if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
    {
        if (UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this))
        {
            Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.42f, 0.48f, 0.56f));
            Funnel->SetMaterial(0, Material);
        }
    }
}

void ABTBTornado::Initialize(const BTB::Weather::FTornadoSpawn& Spawn)
{
    PhaseRad = Spawn.PhaseRad;
    SetActorLocation(FVector(Spawn.FocusCm.X, Spawn.FocusCm.Y, Spawn.FocusCm.Z + 1300.0f));
}

void ABTBTornado::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    AddActorLocalRotation(FRotator(0.0f, SpinRadPerSec * DeltaSeconds * 57.2958f, 0.0f));

    ABTBWorldGameMode* Mode = GetWorld()->GetAuthGameMode<ABTBWorldGameMode>();
    ABTBVehicle* Vehicle = Mode ? Mode->GetPlayerVehicle() : nullptr;
    if (!IsValid(Vehicle))
    {
        return;
    }

    // The funnel center stays at ground level; the force applies to the hull center in plan view.
    FVector ToVehicle = Vehicle->GetActorLocation() - GetActorLocation();
    ToVehicle.Z = 0.0f;
    const float Distance = static_cast<float>(ToVehicle.Size());
    if (Distance <= 1.0f || Distance > WindRadiusCm)
    {
        return;
    }
    if (UBTBHullBody* Hull = Vehicle->GetHull())
    {
        const FVector Radial = ToVehicle / Distance;
        const FVector Tangential = FVector::CrossProduct(FVector::UpVector, Radial);
        const float Falloff = 1.0f - Distance / WindRadiusCm;
        const FVector Force = Tangential * (TangentialForceKgCmPerSec2 * Falloff) +
            FVector::UpVector * (UpdraftForceKgCmPerSec2 * Falloff);
        Hull->AddForce(Force, NAME_None, true);
    }
}
