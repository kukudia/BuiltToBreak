// Mounts the generator, bot bay and hover indicators on the live part assembly.
#include "Sim/BTBVehicle.h"

#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "Sim/BTBHullBody.h"

void ABTBVehicle::InitializeStatusLamps(const TMap<FString, const BTB::Design::FDesignPartDefinition*>& CatalogById)
{
    if (!FApp::CanEverRender())
    {
        return;
    }
    UMaterialInterface* Material = StatusLampMaterial.LoadSynchronous();
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (!Material || !Mesh)
    {
        return;
    }
    for (const auto& Part : Body.Parts)
    {
        const auto* Definition = CatalogById.FindRef(Design.Parts[Part.PartIndex].TypeId);
        if (!Definition)
        {
            continue;
        }
        EStatusLamp Kind;
        const FString SourcePart = FPaths::GetBaseFilename(Definition->UnityPath);
        if (Definition->Hover.IsSet())
        {
            Kind = EStatusLamp::Hover;
        }
        else if (Definition->Power.IsSet() && Definition->Power->Role == BTB::Power::EPowerRole::Generator)
        {
            Kind = EStatusLamp::Generator;
        }
        else if (SourcePart == TEXT("CollectionBotContainer") || SourcePart == TEXT("RepairBotContianer"))
        {
            Kind = EStatusLamp::Bot;
        }
        else
        {
            continue;
        }

        const bool bHover = Kind == EStatusLamp::Hover;
        const FVector HalfSize = Part.Box.SizeCm * 0.5;
        for (int32 Index = 0; Index < (bHover ? 1 : 2); ++Index)
        {
            // The original lenses sit on model details missing from the box proxy, so keep them on the visible face.
            const FVector Socket = bHover ? FVector(HalfSize.X * 0.64, 0, HalfSize.Z + 3) :
                FVector(-HalfSize.X - 2, (Index == 0 ? -1 : 1) * HalfSize.Y * 0.65, -HalfSize.Z * 0.35);
            auto* Lens = NewObject<UStaticMeshComponent>(this);
            Lens->SetupAttachment(Hull);
            Lens->SetStaticMesh(Mesh);
            Lens->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Lens->SetGenerateOverlapEvents(false);
            Lens->SetCastShadow(false);
            Lens->SetRelativeLocation(Part.Box.CenterCm + Part.Box.Rotation.RotateVector(Socket));
            Lens->SetRelativeRotation(Part.Box.Rotation);
            Lens->SetRelativeScale3D(bHover ? FVector(0.18, 0.18, 0.06) : FVector(0.06, 0.18, 0.10));
            auto* Finish = Lens->CreateDynamicMaterialInstance(0, Material);
            Lens->RegisterComponent();

            auto* Glow = NewObject<UPointLightComponent>(this);
            Glow->SetupAttachment(Hull);
            Glow->SetMobility(EComponentMobility::Movable);
            const FVector GlowOffset = bHover ? FVector(0, 0, 7) : FVector(-7, 0, 0);
            Glow->SetRelativeLocation(Lens->GetRelativeLocation() + Part.Box.Rotation.RotateVector(GlowOffset));
            Glow->SetAttenuationRadius(bHover ? 180.0f : 95.0f);
            Glow->SetCastShadows(false);
            Glow->SetIntensity(0.0f);
            Glow->RegisterComponent();
            StatusLamps.Add({Part.PartIndex, Kind, Lens, Glow, Finish});
        }
    }
    UpdateStatusLamps(0.0f);
}

void ABTBVehicle::UpdateStatusLamps(float DeltaSeconds)
{
    if (StatusLamps.IsEmpty())
    {
        return;
    }
    TimeUntilLampSample -= DeltaSeconds;
    if (TimeUntilLampSample > 0.0f)
    {
        return;
    }
    TimeUntilLampSample = 0.1f;
    const auto* Sim = GetWorld()->GetSubsystem<UBTBSimulationSubsystem>();
    const auto Nodes = Sim ? Sim->GetPowerNodes(Unit) : TConstArrayView<BTB::Power::FPowerNode>();
    const bool bCockpitDestroyed = IsCockpitDestroyed();
    const bool bUnitLive = Hull->IsSimulatingPhysics() && !bCockpitDestroyed;
    const float WorkingPulse = 0.85f + 0.15f * FMath::Sin(GetWorld()->GetTimeSeconds() * 5.0f);
    for (auto It = StatusLamps.CreateIterator(); It; ++It)
    {
        auto* Lens = It->Lens.Get();
        auto* Glow = It->Glow.Get();
        if (!IsPartAlive(It->PartIndex) || bCockpitDestroyed)
        {
            if (Lens)
            {
                Lens->DestroyComponent();
            }
            if (Glow)
            {
                Glow->DestroyComponent();
            }
            It.RemoveCurrent();
            continue;
        }

        FLinearColor Color(0.12f, 0.8f, 1.0f);
        float Strength = 1.4f;
        if (It->Kind == EStatusLamp::Hover)
        {
            // Unity's "used" includes AI: the controller must belong to the live unit and control thrusters.
            const bool bUsed = bUnitLive && Body.HoverControllerPartIndex == It->PartIndex && !HoverThrusters.IsEmpty();
            Color = bUsed ? FLinearColor(0.23f, 1.0f, 0.55f) : FLinearColor(1.0f, 0.34f, 0.28f);
            Strength = bUsed ? 1.3f : 0.5f;
        }
        else
        {
            const BTB::Power::FPowerNode* Node = nullptr;
            for (const auto& Entry : Nodes)
            {
                if (Entry.PartIndex == It->PartIndex)
                {
                    Node = &Entry;
                    break;
                }
            }
            if (It->Kind == EStatusLamp::Generator)
            {
                Strength = Node && Node->bEnabled && Node->OutputPower > 0.0f ? Strength : 0.0f;
            }
            else if (Node && Node->bWorkRequested)
            {
                Color = FLinearColor(0.18f, 1.0f, 0.52f);
                Strength *= WorkingPulse;
            }
        }

        if (auto* Finish = It->Finish.Get())
        {
            Finish->SetVectorParameterValue(TEXT("Tint"), Color);
            Finish->SetScalarParameterValue(TEXT("Strength"), Strength * 2.0f);
        }
        if (Glow)
        {
            Glow->SetLightColor(Color);
            Glow->SetIntensity(Strength * StatusLampLightScale);
        }
    }
}
