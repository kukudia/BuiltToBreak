// Draw damage on the visible mesh without replacing authored material slots or touching collision.
#include "VFX/BlockWear.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "VFX/BTBWorldVfx.h"

void FBTBBlockWear::Reset()
{
    for (auto& Batch : Batches)
    {
        if (auto* Layer = Batch.Layer.Get())
        {
            Layer->DestroyComponent();
        }
    }
    Batches.Reset();
    Slots.Reset();
}

void FBTBBlockWear::Remove(int32 Index)
{
    FSlot Slot;
    if (!Slots.RemoveAndCopyValue(Index, Slot))
    {
        return;
    }
    auto& Batch = Batches[Slot.Batch];
    if (auto* Layer = Batch.Layer.Get())
    {
        Layer->RemoveInstance(Slot.Instance);
    }
    Batch.Parts.RemoveAtSwap(Slot.Instance);
    if (Batch.Parts.IsValidIndex(Slot.Instance))
    {
        Slots.FindChecked(Batch.Parts[Slot.Instance]).Instance = Slot.Instance;
    }
}

void FBTBBlockWear::Update(AActor& Owner, int32 Index, UStaticMesh* Mesh, FTransform Pose, float Current, float Maximum)
{
    if (!Mesh || Current <= 0 || Current >= Maximum)
    {
        Remove(Index);
        return;
    }
    auto* Vfx = Owner.GetWorld()->GetSubsystem<UBTBWorldVfx>();
    if (!Vfx || !Vfx->GetWearMaterial())
    {
        return;
    }
    FSlot* Slot = Slots.Find(Index);
    if (!Slot)
    {
        int32 Group = Batches.IndexOfByPredicate([Mesh](const FBatch& Entry)
        {
            return Entry.Layer.IsValid() && Entry.Layer->GetStaticMesh() == Mesh;
        });
        if (Group == INDEX_NONE)
        {
            auto* Layer = NewObject<UInstancedStaticMeshComponent>(&Owner);
            Owner.AddInstanceComponent(Layer);
            Layer->SetupAttachment(Owner.GetRootComponent());
            Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Layer->SetCanEverAffectNavigation(false);
            Layer->SetCastShadow(false);
            Layer->SetStaticMesh(Mesh);
            Layer->SetRemoveSwap();
            Layer->SetNumCustomDataFloats(2);
            for (int32 Material = 0; Material < Layer->GetNumMaterials(); ++Material)
            {
                Layer->SetMaterial(Material, Vfx->GetWearMaterial());
            }
            Layer->RegisterComponent();
            Group = Batches.AddDefaulted();
            Batches[Group].Layer = Layer;
        }
        // Expand about the mesh bounds, not an offset import pivot. Keep the shell below the grid gap.
        Pose.AddToTranslation(Pose.TransformVector(Mesh->GetBounds().Origin * -0.003));
        Pose.MultiplyScale3D(FVector(1.003));
        auto& Batch = Batches[Group];
        const int32 Instance = Batch.Layer->AddInstance(Pose);
        Batch.Parts.Add(Index);
        Slot = &Slots.Add(Index, FSlot{Group, Instance});
    }
    const float Data[] = {1.f - Current / Maximum, FMath::Frac(Index * 0.618034f)};
    Batches[Slot->Batch].Layer->SetCustomData(Slot->Instance, MakeArrayView(Data), true);
}
