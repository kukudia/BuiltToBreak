// Editor-only preview: share the workshop mesh fit and edit the same properties as the face cards.
#pragma once
#include "SEditorViewport.h"
#include "EditorViewportClient.h"
#include "PreviewScene.h"
#include "SceneManagement.h"
#include "Components/StaticMeshComponent.h"
#include "Design/Parts/PartCatalog.h"
#include "../PartArt.h"

class FPartPreviewClient final : public FEditorViewportClient
{
public:
    FPartPreviewClient(FPreviewScene& Scene, const TSharedRef<SEditorViewport>& Widget,
        UBTBPartAsset* Asset, TSharedPtr<IPropertyHandle> Handles)
        : FEditorViewportClient(nullptr, &Scene, Widget), Part(Asset), Points(Handles)
    {
        FVector Size(1);
        if (auto* Table = LoadObject<UDataTable>(nullptr, BTB::Design::PartStatsPath))
        {
            for (FName Key : Table->GetRowNames())
            {
                auto* Row = Table->FindRow<FBTBPartStatsRow>(Key, TEXT("Part preview"));
                if (Row && Row->Part == Asset)
                {
                    Size = FVector(Row->GridSizeCells);
                    break;
                }
            }
        }
        Extent = Size * 50;
        if (auto* Mesh = Asset->Mesh.LoadSynchronous())
        {
            auto* Component = NewObject<UStaticMeshComponent>(GetTransientPackage());
            Component->SetStaticMesh(Mesh);
            Scene.AddComponent(Component, BTB::PartArt::FitMesh(*Mesh,
                FTransform(FQuat::Identity, FVector::ZeroVector, Size)));
        }
        SetViewMode(VMI_Lit);
        EngineShowFlags.SetGrid(false);
        SetViewLocation(FVector(1.4, -1.9, 1.1) * Extent.Size());
        SetViewRotation((-GetViewLocation()).Rotation());
        SetLookAtLocation(FVector::ZeroVector);
        SetRealtime(true);
    }

    // Keep left clicks for connector picking. Consume button drags before the editor
    // translates them into its default left-orbit and right-dolly camera gestures.
    virtual bool ShouldOrbitCamera() const override { return true; }
    virtual bool Internal_InputAxis(FViewport* TargetViewport, FInputDeviceId Device, FKey Key,
        float Delta, float DeltaTime, int32 Samples, bool bGamepad) override
    {
        if (Viewport && (Key == EKeys::MouseX || Key == EKeys::MouseY))
        {
            if (Viewport->KeyState(EKeys::RightMouseButton))
            {
                const FVector Pivot = GetLookAtLocation();
                const double Distance = FVector::Distance(GetViewLocation(), Pivot);
                FRotator Rotation = GetViewRotation();
                const double Degrees = Delta * 0.3;
                if (Key == EKeys::MouseX)
                {
                    Rotation.Yaw += Degrees;
                }
                else
                {
                    Rotation.Pitch = FMath::Clamp(Rotation.Pitch + Degrees, -89.0, 89.0);
                }
                SetViewRotation(Rotation);
                SetViewLocation(Pivot - Rotation.Vector() * Distance);
                SetLookAtLocation(Pivot);
                Invalidate();
                return true;
            }
            if (Viewport->KeyState(EKeys::LeftMouseButton))
            {
                return true;
            }
        }
        return FEditorViewportClient::Internal_InputAxis(TargetViewport, Device, Key, Delta, DeltaTime, Samples, bGamepad);
    }

    virtual FLinearColor GetBackgroundColor() const override
    {
        return FLinearColor(0.008f, 0.025f, 0.054f);
    }

    virtual void Draw(const FSceneView* View, FPrimitiveDrawInterface* PDI) override
    {
        FEditorViewportClient::Draw(View, PDI);
        const double Span = Extent.GetMax() + 500;
        for (double D = -Span; D <= Span; D += 100)
        {
            const FLinearColor Grid(0.055f, 0.11f, 0.17f);
            PDI->DrawLine(FVector(D,-Span,-Extent.Z), FVector(D,Span,-Extent.Z), Grid, SDPG_World);
            PDI->DrawLine(FVector(-Span,D,-Extent.Z), FVector(Span,D,-Extent.Z), Grid, SDPG_World);
        }
        DrawWireBox(PDI, FBox(-Extent, Extent), FLinearColor(0.36f,0.93f,0.85f), SDPG_World);
        if (!Part.IsValid() || !Part->bHasConnections)
        {
            return;
        }
        for (const auto& Point : Part->Connection.Connectors)
        {
            const FLinearColor Color = Point.bCanConnect ? FLinearColor(0.1f,1,0.67f) : FLinearColor(1,0.32f,0.05f);
            DrawWireSphere(PDI, Point.PositionCm, Color, 10.f, 24, SDPG_Foreground, 0.0f);
            PDI->DrawLine(Point.PositionCm, Point.PositionCm + Point.Normal * 18, Color, SDPG_Foreground, 0.0f);
        }
    }

    virtual void ProcessClick(FSceneView& View, HHitProxy* Hit, FKey Key, EInputEvent Event,
        uint32 X, uint32 Y) override
    {
        if (Key != EKeys::LeftMouseButton || !Part.IsValid() || !Part->bHasConnections || !Points)
        {
            return;
        }
        // Pick the nearest sphere along the click ray, including disabled and recessed points.
        const FViewportCursorLocation Ray(&View, this, X, Y);
        double Best = TNumericLimits<double>::Max();
        int32 Selected = INDEX_NONE;
        const auto& List = Part->Connection.Connectors;
        for (int32 I = 0; I < List.Num(); ++I)
        {
            const FVector Delta = List[I].PositionCm - Ray.GetOrigin();
            const double Depth = Delta | Ray.GetDirection();
            if (Depth > 0 && Depth < Best && (Delta - Depth * Ray.GetDirection()).SizeSquared() <= 100)
            {
                Best = Depth;
                Selected = I;
            }
        }
        if (Selected != INDEX_NONE)
        {
            if (auto Element = Points->GetChildHandle(Selected))
            {
                if (auto Flag = Element->GetChildHandle(TEXT("bCanConnect")))
                {
                    Flag->SetValue(!List[Selected].bCanConnect);
                }
            }
        }
    }
private:
    TWeakObjectPtr<UBTBPartAsset> Part;
    TSharedPtr<IPropertyHandle> Points;
    FVector Extent;
};

class SPartPreview final : public SEditorViewport
{
public:
    SLATE_BEGIN_ARGS(SPartPreview) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&, UBTBPartAsset* Asset, TSharedPtr<IPropertyHandle> Handles)
    {
        Part = Asset;
        Points = Handles;
        Scene = MakeUnique<FPreviewScene>(FPreviewScene::ConstructionValues());
        SEditorViewport::Construct(SEditorViewport::FArguments());
    }

    virtual ~SPartPreview() override
    {
        if (Client)
        {
            Client->Viewport = nullptr;
            Client.Reset();
        }
    }

    virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override
    {
        return MakeShared<FPartPreviewClient>(*Scene, SharedThis(this), Part.Get(), Points);
    }
private:
    TUniquePtr<FPreviewScene> Scene;
    TWeakObjectPtr<UBTBPartAsset> Part;
    TSharedPtr<IPropertyHandle> Points;
};
