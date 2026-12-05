#include "Siege/BTBStructureActor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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
    FModuleHealth* Health = ModuleHealth.Find(&Component);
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
