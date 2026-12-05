#include "Siege/BTBStructureActor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

ABTBStructureActor::ABTBStructureActor()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FoundationOrigin")));
}

void ABTBStructureActor::AddModule(const FTransform& LocalPose, float MaxHealth, bool bCore, UStaticMesh& Mesh,
    UMaterialInterface* Material)
{
    auto* Component = NewObject<UStaticMeshComponent>(this);
    AddInstanceComponent(Component);
    Component->SetupAttachment(RootComponent);
    Component->SetRelativeTransform(LocalPose);
    Component->SetStaticMesh(&Mesh);
    Component->SetMaterial(0, Material);
    Component->SetCollisionProfileName(TEXT("BlockAll"));
    Component->RegisterComponent();
    ModuleHealth.Add(Component, {MaxHealth, MaxHealth});
    if (bCore)
    {
        Core = Component;
    }
}

bool ABTBStructureActor::ApplyModuleDamage(UPrimitiveComponent& Component, float Damage)
{
    FModuleHealth* Health = ModuleHealth.Find(Cast<UStaticMeshComponent>(&Component));
    if (!Health || Health->Current <= 0.0f || !FMath::IsFinite(Damage) || Damage <= 0.0f)
    {
        return false;
    }
    Health->Current = FMath::Max(0.0f, Health->Current - Damage);
    if (Health->Current == 0.0f)
    {
        Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component.SetVisibility(false);
        return true;
    }
    return false;
}

float ABTBStructureActor::GetCoreHealth() const
{
    return ModuleHealth.FindRef(Core.Get()).Current;
}

float ABTBStructureActor::GetCoreMaxHealth() const
{
    return ModuleHealth.FindRef(Core.Get()).Maximum;
}

int64 ABTBStructureActor::GetRepairQuote(float CoinsPerHealth, int64 ReplacementValue, int32 ReferenceModuleCount) const
{
    int32 Missing = 0;
    double LostHealth = 0.0;
    for (const auto& Entry : ModuleHealth)
    {
        const FModuleHealth& Health = Entry.Value;
        if (Health.Current <= 0.0f && Health.Maximum > 0.0f)
        {
            ++Missing;
        }
        else
        {
            LostHealth += Health.Maximum - Health.Current;
        }
    }
    return FMath::CeilToInt64(LostHealth * CoinsPerHealth +
        static_cast<double>(ReplacementValue) * Missing / FMath::Max(1, ReferenceModuleCount));
}

bool ABTBStructureActor::HasSpaceToRepair() const
{
    // Existing structure and hangars are part of the original footprint. Check only live
    // mobile bodies, such as docked ships or wrecks that might now occupy a missing tile.
    FCollisionObjectQueryParams MobileObjects;
    MobileObjects.AddObjectTypesToQuery(ECC_PhysicsBody);
    MobileObjects.AddObjectTypesToQuery(ECC_Pawn);
    MobileObjects.AddObjectTypesToQuery(ECC_WorldDynamic);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(BTBBaseRepairSpace), false, this);
    for (const auto& Entry : ModuleHealth)
    {
        const FModuleHealth& Health = Entry.Value;
        if (Health.Current > 0.0f || Health.Maximum <= 0.0f)
        {
            continue;
        }
        const UStaticMeshComponent& Module = *Entry.Key;
        const FBoxSphereBounds Bounds = Module.GetStaticMesh()->GetBounds();
        const FTransform& Pose = Module.GetComponentTransform();
        const FVector HalfExtent = (Bounds.BoxExtent * Pose.GetScale3D().GetAbs() - FVector(1.0))
            .ComponentMax(FVector(0.1));
        if (GetWorld()->OverlapAnyTestByObjectType(Pose.TransformPosition(Bounds.Origin), Pose.GetRotation(),
            MobileObjects, FCollisionShape::MakeBox(HalfExtent), Query))
        {
            return false;
        }
    }
    return true;
}

void ABTBStructureActor::RestoreModules()
{
    for (auto& Entry : ModuleHealth)
    {
        FModuleHealth& Health = Entry.Value;
        if (Health.Current <= 0.0f && Health.Maximum > 0.0f)
        {
            Entry.Key->SetVisibility(true);
            Entry.Key->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        }
        Health.Current = Health.Maximum;
    }
}
