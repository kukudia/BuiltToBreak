// Maintains reusable world-owned laser components; hits track target-local poses without retaining actors.
#include "VFX/BTBLaserEffects.h"
#include "Algo/Count.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sim/BTBHullBody.h"
#include "Sim/BTBVehicle.h"
#include "VFX/BTBVfxProfile.h"
#include "VFX/BTBWorldVfx.h"

namespace
{
void SetBeamPose(UStaticMeshComponent& Beam, const FVector& Start, const FVector& End, float Width)
{
    const FVector Delta = End - Start;
    Beam.SetWorldTransform(FTransform(Delta.Rotation(), Start,
        FVector(FMath::Max(1.0, Delta.Size()) / 100, Width / 100, Width / 100)));
}
// Normals transform as covectors so a nonuniformly scaled moving surface keeps its contact aligned.
FVector LocalNormal(const FTransform& Pose, const FVector& Normal)
{
    return (Pose.InverseTransformVectorNoScale(Normal) * Pose.GetScale3D()).GetSafeNormal();
}
FVector WorldNormal(const FTransform& Pose, const FVector& Normal)
{
    return Pose.TransformVectorNoScale(Normal * FTransform::GetSafeScaleReciprocal(Pose.GetScale3D())).GetSafeNormal();
}
}

bool UBTBLaserEffects::DoesSupportWorldType(EWorldType::Type Type) const
{
    return Type == EWorldType::Game || Type == EWorldType::PIE || Type == EWorldType::GamePreview;
}
TStatId UBTBLaserEffects::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UBTBLaserEffects, STATGROUP_Tickables);
}
int32 UBTBLaserEffects::GetActiveCount() const
{
    return Algo::CountIf(Shots, [](const auto& Shot) { return Shot.Remaining > 0; });
}
void UBTBLaserEffects::Play(const FVector& Start, const FVector& End, FLinearColor Color,
    const FHitResult* Hit, ABTBVehicle* Shooter, int32 Mount)
{
    const auto* Profile = GetWorld()->GetSubsystem<UBTBWorldVfx>()->GetProfile();
    if (!Profile || !Profile->LaserBeamMesh || !Profile->LaserContactMesh || !FApp::CanEverRender() ||
        GetWorld()->IsNetMode(NM_DedicatedServer))
    {
        return;
    }
    // Vehicle turrets match (Shooter, Mount); structure emplacements pass a stable Mount key with a
    // null Shooter; coordinate-only feedback always takes a free slot.
    const bool bMatchMount = Shooter != nullptr || Mount != INDEX_NONE;
    FBTBLaserPresentation* Shot = bMatchMount ? Shots.FindByPredicate([=](const auto& Entry)
        { return Entry.Shooter == Shooter && Entry.Mount == Mount; }) : nullptr;
    if (!Shot)
    {
        Shot = Shots.FindByPredicate([](const auto& Entry) { return Entry.Remaining <= 0; });
    }
    if (!Shot && Shots.Num() < FMath::Clamp(Profile->LaserPoolBudget, 1, 256))
    {
        Shot = &Shots.AddDefaulted_GetRef();
        auto Make = [&](bool bSparks, UStaticMesh* Mesh) -> UStaticMeshComponent*
        {
            UStaticMeshComponent* Component = bSparks ? NewObject<UInstancedStaticMeshComponent>(GetWorld()->GetWorldSettings()) :
                NewObject<UStaticMeshComponent>(GetWorld()->GetWorldSettings());
            Component->SetStaticMesh(Mesh);
            Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Component->SetCanEverAffectNavigation(false);
            Component->SetCastShadow(false);
            Component->RegisterComponent();
            return Component;
        };
        Shot->Beam = Make(false, Profile->LaserBeamMesh);
        Shot->Contact = Make(false, Profile->LaserContactMesh);
        Shot->Sparks = CastChecked<UInstancedStaticMeshComponent>(Make(true, Profile->LaserBeamMesh));
        Shot->BeamMaterial = Shot->Beam->CreateDynamicMaterialInstance(0);
        Shot->ContactMaterial = Shot->Contact->CreateDynamicMaterialInstance(0);
        Shot->SparkMaterial = Shot->Sparks->CreateDynamicMaterialInstance(0);
        for (int32 Index = 0; Index < 8; ++Index)
        {
            Shot->Sparks->AddInstance(FTransform::Identity);
        }
    }
    if (!Shot)
    {
        Shot = &Shots[0];
        for (auto& Entry : Shots)
        {
            if (Entry.Remaining < Shot->Remaining)
            {
                Shot = &Entry;
            }
        }
    }
    Shot->Shooter = Shooter;
    Shot->Mount = Mount;
    Shot->Start = Start;
    Shot->End = End;
    // Shooter-attached starts follow the hull (turret muzzles override this per tick when a mount resolves);
    // structure shots pass a null Shooter and keep their given world start.
    Shot->bTrackStart = false;
    if (Shooter && Shooter->GetHull())
    {
        Shot->LocalStart = Shooter->GetHull()->GetComponentTransform().InverseTransformPosition(Start);
        Shot->bTrackStart = true;
    }
    Shot->Age = 0;
    Shot->Remaining = FMath::Max(0.01f, Profile->LaserLifetime);
    Shot->LostRemaining = -1;
    Shot->bHit = false;
    Shot->Surface = nullptr;
    Shot->bTrackSurface = false;
    Shot->Normal = FVector::UpVector;
    if (Hit && (Hit->bBlockingHit || Hit->GetComponent() || Hit->GetActor()))
    {
        UPrimitiveComponent* Surface = Hit->GetComponent();
        if (!Surface)
        {
            if (const AActor* HitActor = Hit->GetActor())
            {
                Surface = Cast<UPrimitiveComponent>(HitActor->GetRootComponent());
            }
        }
        Shot->bHit = true;
        Shot->Normal = Hit->ImpactNormal.IsNearlyZero() ? FVector::UpVector : Hit->ImpactNormal.GetSafeNormal();
        if (Surface)
        {
            // Anchor contact and sparks to the hit component in its local space so moving, rotating and
            // nonuniformly/negatively scaled targets keep the flash on the struck surface.
            const FTransform Pose = Surface->GetComponentTransform();
            Shot->Surface = Surface;
            Shot->bTrackSurface = true;
            Shot->LocalEnd = Pose.InverseTransformPosition(End);
            Shot->LocalNormal = LocalNormal(Pose, Shot->Normal);
        }
    }
    for (auto* Material : {Shot->BeamMaterial.Get(), Shot->ContactMaterial.Get(), Shot->SparkMaterial.Get()})
    {
        Material->SetVectorParameterValue(TEXT("Tint"), Color);
    }
    Shot->BeamMaterial->SetScalarParameterValue(TEXT("TipFade"), Shot->bHit ? 0 : 1);
    Shot->SparkMaterial->SetScalarParameterValue(TEXT("TipFade"), 1);
    Present(*Shot);
}
void UBTBLaserEffects::Present(FBTBLaserPresentation& Shot) const
{
    const auto* Profile = GetWorld()->GetSubsystem<UBTBWorldVfx>()->GetProfile();
    const bool bVisible = Shot.Remaining > 0;
    const float LostFade = Shot.LostRemaining < 0 ? 1 : FMath::Clamp(Shot.LostRemaining / 0.045f, 0.0f, 1.0f);
    Shot.Beam->SetVisibility(bVisible);
    const bool bContact = bVisible && Shot.bHit && Profile && Profile->bShowHitEffects;
    Shot.Contact->SetVisibility(bContact && Shot.Age < 0.14f);
    Shot.Sparks->SetVisibility(bContact && Shot.Age < 0.16f);
    if (!bVisible || !Profile)
    {
        return;
    }
    const float Fade = FMath::Clamp(Shot.Remaining / 0.05f, 0.0f, 1.0f) * LostFade;
    Shot.BeamMaterial->SetScalarParameterValue(TEXT("Intensity"), Fade);
    SetBeamPose(*Shot.Beam, Shot.Start, Shot.End, Profile->LaserWidth);
    if (!Shot.bHit)
    {
        return;
    }
    Shot.ContactMaterial->SetScalarParameterValue(TEXT("Intensity"),
        Fade * FMath::Lerp(1.0f, 0.08f, FMath::Clamp(Shot.Age / 0.05f, 0.0f, 1.0f)));
    Shot.SparkMaterial->SetScalarParameterValue(TEXT("Intensity"), Fade * FMath::Clamp(1 - Shot.Age / 0.16f, 0.0f, 1.0f));
    // Position the contact and sparks from the tracked surface pose every tick even while the hit
    // toggle hides them, so enabling bShowHitEffects never reveals a stale world-space flash.
    const FQuat ContactRotation = Shot.Normal.Rotation().Quaternion();
    Shot.Contact->SetWorldTransform(FTransform(ContactRotation, Shot.End + Shot.Normal * 1.8f,
        FVector(Profile->LaserContactDiameter / 100)));
    // One ISM draw for eight deterministic outward sparks. No per-hit particle components or timers.
    for (int32 Index = 0; Index < 8; ++Index)
    {
        const float Angle = Index * TWO_PI / 8;
        const FVector Direction = ContactRotation.RotateVector(FVector(0.7f, FMath::Cos(Angle), FMath::Sin(Angle)).GetSafeNormal());
        const FVector Position = Shot.End + Shot.Normal * 2 + Direction * Shot.Age * 700;
        Shot.Sparks->UpdateInstanceTransform(Index, FTransform(Direction.Rotation(), Position,
            FVector(0.22f, 0.035f, 0.035f)), true, false, true);
    }
    Shot.Sparks->MarkRenderStateDirty();
}
void UBTBLaserEffects::Tick(float DeltaTime)
{
    for (auto& Shot : Shots)
    {
        if (Shot.Remaining <= 0)
        {
            continue;
        }
        Shot.Age += DeltaTime;
        Shot.Remaining = FMath::Max(0.0f, Shot.Remaining - DeltaTime);
        if (auto* Shooter = Shot.Shooter.Get())
        {
            bool bResolvedMuzzle = false;
            if (Shot.Mount != INDEX_NONE)
            {
                BTB::Presentation::FTurretMuzzlePoses Muzzles;
                if (Shooter->TryGetTurretMuzzles(Shot.Mount, Muzzles) && !Muzzles.IsEmpty())
                {
                    Shot.Start = Muzzles[0].GetLocation();
                    bResolvedMuzzle = true;
                }
            }
            // Cockpit-origin shots (no turret mount) and unresolvable mounts follow the hull-local start.
            if (!bResolvedMuzzle && Shot.bTrackStart)
            {
                if (const auto* Hull = Shooter->GetHull())
                {
                    Shot.Start = Hull->GetComponentTransform().TransformPosition(Shot.LocalStart);
                }
            }
        }
        if (Shot.bTrackSurface)
        {
            auto* Surface = Shot.Surface.Get();
            if (Shot.LostRemaining < 0 && IsValid(Surface) && Surface->IsRegistered() && Surface->IsCollisionEnabled())
            {
                Shot.End = Surface->GetComponentTransform().TransformPosition(Shot.LocalEnd);
                Shot.Normal = WorldNormal(Surface->GetComponentTransform(), Shot.LocalNormal);
            }
            else if (Shot.LostRemaining < 0)
            {
                Shot.LostRemaining = 0.045f;
            }
        }
        if (Shot.LostRemaining >= 0)
        {
            Shot.LostRemaining = FMath::Max(0.0f, Shot.LostRemaining - DeltaTime);
            Shot.Remaining = FMath::Min(Shot.Remaining, Shot.LostRemaining);
        }
        Present(Shot);
    }
}
void UBTBLaserEffects::Deinitialize()
{
    for (auto& Shot : Shots)
    {
        // World cleanup may already have destroyed a registered component before subsystem teardown.
        if (Shot.Beam)
        {
            Shot.Beam->DestroyComponent();
        }
        if (Shot.Contact)
        {
            Shot.Contact->DestroyComponent();
        }
        if (Shot.Sparks)
        {
            Shot.Sparks->DestroyComponent();
        }
    }
    Shots.Reset();
    Super::Deinitialize();
}
