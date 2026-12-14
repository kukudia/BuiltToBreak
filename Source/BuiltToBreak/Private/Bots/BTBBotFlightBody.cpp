// Applies thrust and torque to the bot body and changes to kinematic motion only at dock capture.
#include "Bots/BTBBotFlightBody.h"

#include "Bots/BotNavigation.h"
#include "Build/PartArt.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/PackageName.h"
#include "UObject/UObjectGlobals.h"

using namespace BTB::Bots;

UBTBBotFlightBody::UBTBBotFlightBody()
{
    InitSphereRadius(18.f);
    SetCollisionObjectType(ECC_PhysicsBody);
    SetCollisionResponseToAllChannels(ECR_Ignore);
    SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetEnableGravity(false);
    SetLinearDamping(0.12f);
    SetAngularDamping(0.5f);
    BodyInstance.bUseCCD = true;
    BodyInstance.SetMassOverride(1.f);
}

void UBTBBotFlightBody::ConfigureVisual(UStaticMeshComponent& Mesh)
{
    // Authored locally from the same licensed SpaceKit mesh as the Unity Bot prefab.
    constexpr auto Path = TEXT("/Game/BTB/Art/Bots/SM_Veh_Drone_Repair_01");
    if (FPackageName::DoesPackageExist(Path))
    {
        if (auto* Drone = LoadObject<UStaticMesh>(nullptr,
            TEXT("/Game/BTB/Art/Bots/SM_Veh_Drone_Repair_01.SM_Veh_Drone_Repair_01")))
        {
            Mesh.SetStaticMesh(Drone);
            Mesh.SetRelativeScale3D(FVector(0.4));
            Mesh.SetRelativeLocation(FVector(0, 0, -10));
            Mesh.SetRelativeRotation(FRotator(0, 180, 0).Quaternion() * BTB::PartArt::SpaceKitToGameFrame());
        }
    }
}

FVector UBTBBotFlightBody::GetPointVelocity(const AActor& Host, const FVector& Point)
{
    const auto* Body = Cast<UPrimitiveComponent>(Host.GetRootComponent());
    return Body && Body->IsSimulatingPhysics() ? Body->GetPhysicsLinearVelocityAtPoint(Point) : Host.GetVelocity();
}

void UBTBBotFlightBody::Launch(const FVector& Velocity)
{
    SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    SetSimulatePhysics(true);
    SetPhysicsLinearVelocity(Velocity);
    SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
}

void UBTBBotFlightBody::HoldAtDock(const FVector& Position, const FQuat& Rotation)
{
    if (IsSimulatingPhysics())
    {
        SetSimulatePhysics(false);
        SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    SetWorldLocationAndRotation(Position, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
}

void UBTBBotFlightBody::FlyTo(const FVector& Target, const FVector& ReferenceVelocity)
{
    Steer(Target, ReferenceVelocity, nullptr);
}

bool UBTBBotFlightBody::ApproachDock(const FVector& Position, const FQuat& Rotation, const FVector& ReferenceVelocity)
{
    constexpr float CaptureSpeedCmPerSec = 65.f;
    if (FVector::DistSquared(GetComponentLocation(), Position) <= FMath::Square(FBotNavigationPolicy::DockingPositionToleranceCm)
        && (GetPhysicsLinearVelocity() - ReferenceVelocity).SizeSquared() <= FMath::Square(CaptureSpeedCmPerSec)
        && GetComponentQuat().AngularDistance(Rotation) <= FMath::DegreesToRadians(FBotNavigationPolicy::DockingAlignmentAngleDeg))
    {
        HoldAtDock(Position, Rotation);
        return true;
    }
    Steer(Position, ReferenceVelocity, &Rotation);
    return false;
}

void UBTBBotFlightBody::Steer(const FVector& Target, const FVector& ReferenceVelocity, const FQuat* DockRotation)
{
    const FVector Delta = Target - GetComponentLocation();
    const double Distance = Delta.Size();
    const FVector Velocity = GetPhysicsLinearVelocity() - ReferenceVelocity;
    // Braking speed is measured relative to the target point. Close in gently to settle without overshoot.
    const double BrakingSpeed = FMath::Sqrt(2.0 * MaxAcceleration * Distance) * 0.8;
    const double SpeedLimit = DockRotation ? FBotNavigationPolicy::DockingPositionSpeedCmPerSec : CruiseSpeedCmPerSec;
    const double ApproachRate = DockRotation ? 3.0 : 4.5;
    const FVector Desired = Delta.GetSafeNormal() * FMath::Min3(BrakingSpeed, Distance * ApproachRate, SpeedLimit);
    const FVector Thrust = ConstrainAcceleration((Desired - Velocity) / VelocityResponseSeconds,
        Velocity, MaxAcceleration);
    AddForce(Thrust + ReferenceVelocity * GetLinearDamping(), NAME_None, true);

    // Attitude follows the flight command with inertia and banks into lateral thrust.
    FQuat Attitude = GetComponentQuat();
    if (DockRotation)
    {
        Attitude = *DockRotation;
    }
    else if (Desired.SizeSquared() > FMath::Square(25.0))
    {
        const FVector Forward = Desired.GetSafeNormal();
        const FVector Up = FVector::UpVector + FVector::VectorPlaneProject(Thrust, Forward) / MaxAcceleration * 0.6;
        Attitude = FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat();
    }
    FQuat Error = Attitude * GetComponentQuat().Inverse();
    Error.EnforceShortestArcWith(FQuat::Identity);
    FVector Axis;
    double Angle;
    Error.ToAxisAndAngle(Axis, Angle);
    const FVector TargetTurn = Axis * FMath::Min(Angle * 4.0, static_cast<double>(MaxTurnRateRadPerSec));
    const FVector Turn = GetPhysicsAngularVelocityInRadians();
    AddTorqueInRadians(((TargetTurn - Turn) * 7.0).GetClampedToMaxSize(24.0), NAME_None, true);
}
