// Runs a moving wind field in pre-physics in both exploration and siege.
#include "Weather/BTBTornado.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Weather/WeatherDirector.h"

ABTBTornado::ABTBTornado()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("WeatherCenter")));
    Funnel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Funnel"));
    Funnel->SetupAttachment(GetRootComponent());
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if (Cylinder.Succeeded())
    {
        Funnel->SetStaticMesh(Cylinder.Object);
    }
    Funnel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Funnel->SetCastShadow(false);
    Funnel->SetRelativeScale3D(FVector(3.2f, 3.2f, 90.0f));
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
    TravelDirection = FVector(FMath::Cos(Spawn.PhaseRad), FMath::Sin(Spawn.PhaseRad), 0.0);
    PathRadiusCm = Spawn.PathRadiusCm;
    PathAngleRad = Spawn.PhaseRad;
    if (PathRadiusCm.X > 0.0f && PathRadiusCm.Y > 0.0f)
    {
        // World origin is a valid island center; select the legacy focus only when no bounded path was supplied.
        PathCenterCm = Spawn.PathCenterCm;
        SetActorLocation(PathCenterCm + FVector(FMath::Cos(PathAngleRad) * PathRadiusCm.X,
            FMath::Sin(PathAngleRad) * PathRadiusCm.Y, 0.0));
    }
    else
    {
        PathCenterCm = Spawn.FocusCm;
        SetActorLocation(Spawn.FocusCm - TravelDirection * WindRadiusCm * 1.6);
    }
    Funnel->SetRelativeLocation(FVector(0.0, 0.0, 4500.0));
}

void ABTBTornado::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Funnel->AddLocalRotation(FRotator(0.0f, FMath::RadiansToDegrees(SpinRadPerSec * DeltaSeconds), 0.0f));

    if (PathRadiusCm.X > 0.0f && PathRadiusCm.Y > 0.0f)
    {
        const float MinRadius = FMath::Max(100.0f, FMath::Min(PathRadiusCm.X, PathRadiusCm.Y));
        PathAngleRad = FMath::Fmod(PathAngleRad + TravelSpeedCmPerSec * DeltaSeconds / MinRadius,
            2.0f * UE_PI);
        SetActorLocation(PathCenterCm + FVector(FMath::Cos(PathAngleRad) * PathRadiusCm.X,
            FMath::Sin(PathAngleRad) * PathRadiusCm.Y, 0.0));
    }
    else
    {
        AddActorWorldOffset(TravelDirection * TravelSpeedCmPerSec * DeltaSeconds);
    }
    const FVector Center = GetActorLocation();
    const double HalfHeight = (WindHeightCm + WindRadiusCm) * 0.5;
    const FVector QueryCenter = Center + FVector::UpVector * (HalfHeight - WindRadiusCm);
    TArray<FOverlapResult> Overlaps;
    GetWorld()->OverlapMultiByObjectType(Overlaps, QueryCenter, FQuat::Identity,
        FCollisionObjectQueryParams(ECC_PhysicsBody),
        FCollisionShape::MakeBox(FVector(WindRadiusCm, WindRadiusCm, HalfHeight)));

    // Compound hulls can contribute several shapes to the query. Apply acceleration once per root body.
    TSet<UPrimitiveComponent*> Affected;
    for (const FOverlapResult& Overlap : Overlaps)
    {
        UPrimitiveComponent* Body = Overlap.GetComponent();
        if (!Body || !Body->IsSimulatingPhysics() || Affected.Contains(Body))
        {
            continue;
        }
        Affected.Add(Body);
        FVector Offset = Body->GetComponentLocation() - Center;
        if (Offset.Z < -WindRadiusCm || Offset.Z > WindHeightCm)
        {
            continue;
        }
        Offset.Z = 0.0;
        const double Distance = Offset.Size();
        if (Distance >= WindRadiusCm)
        {
            continue;
        }
        const FVector Radial = Offset.GetSafeNormal();
        const FVector Tangential = FVector::CrossProduct(FVector::UpVector, Radial);
        const FVector Acceleration = Tangential * 1800.0 - Radial * 2400.0 + FVector::UpVector * 1100.0;
        Body->AddForce(Acceleration * (1.0 - Distance / WindRadiusCm), NAME_None, true);
    }
}
