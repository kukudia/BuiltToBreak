// Adds a local orthographic connector viewport to the Part asset editor.
#pragma once

#include "IDetailCustomization.h"
#include "DetailLayoutBuilder.h"
#include "DetailCategoryBuilder.h"
#include "DetailWidgetRow.h"
#include "Design/Parts/PartCatalogAsset.h"
#include "PropertyHandle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

class FPartConnectorDetails final : public IDetailCustomization
{
public:
    static TSharedRef<IDetailCustomization> Create()
    {
        return MakeShared<FPartConnectorDetails>();
    }

    virtual void CustomizeDetails(IDetailLayoutBuilder& Builder) override
    {
        TArray<TWeakObjectPtr<UObject>> Objects;
        Builder.GetObjectsBeingCustomized(Objects);
        if (Objects.Num() != 1)
        {
            return;
        }
        UBTBPartAsset* Part = Cast<UBTBPartAsset>(Objects[0].Get());
        if (!Part || !Part->bHasConnections)
        {
            return;
        }
        auto Connection = Builder.GetProperty(GET_MEMBER_NAME_CHECKED(UBTBPartAsset, Connection));
        auto Points = Connection->GetChildHandle(TEXT("Connectors"));
        if (!Points.IsValid())
        {
            return;
        }
        // Keep the array expanded in the property tree even when the Details row is collapsed.
        auto Canvas = SNew(SConstraintCanvas);
        auto Faces = SNew(SHorizontalBox);
        auto View = MakeShared<int32>(0);
        const TCHAR* Labels[] = {TEXT("+X"), TEXT("-X"), TEXT("+Y"), TEXT("-Y"), TEXT("+Z"), TEXT("-Z")};
        for (int32 Face = 0; Face < 6; ++Face)
        {
            Faces->AddSlot().FillWidth(1)
            [
                SNew(SButton).Text(FText::FromString(Labels[Face]))
                .ButtonColorAndOpacity_Lambda([View, Face]()
                {
                    return FSlateColor(*View == Face ? FLinearColor(0.1f, 0.5f, 1) : FLinearColor::White);
                })
                .OnClicked_Lambda([View, Face]()
                {
                    *View = Face;
                    return FReply::Handled();
                })
            ];
        }
        const auto& List = Part->Connection.Connectors;
        FBox Bounds(ForceInit);
        for (const auto& Point : List)
        {
            Bounds += Point.PositionCm;
        }
        for (int32 Index = 0; Index < List.Num(); ++Index)
        {
            auto Element = Points->GetChildHandle(Index);
            auto Flag = Element.IsValid() ? Element->GetChildHandle(TEXT("bCanConnect")) : nullptr;
            if (!Flag.IsValid())
            {
                continue;
            }
            const auto& Point = List[Index];
            const int32 Axis = Point.Normal.GetAbsMax() == FMath::Abs(Point.Normal.X) ? 0 :
                (FMath::Abs(Point.Normal.Y) >= FMath::Abs(Point.Normal.Z) ? 1 : 2);
            const int32 Face = Axis * 2 + (Point.Normal[Axis] < 0 ? 1 : 0);
            const FVector Local = Point.PositionCm - Bounds.GetCenter();
            const int32 Horizontal = Axis == 0 ? 1 : 0;
            const int32 Vertical = Axis == 2 ? 1 : 2;
            const FVector Extent = Bounds.GetExtent();
            const double Scale = 0.42 / FMath::Max(1.0, FMath::Max(Extent[Horizontal], Extent[Vertical]));
            const float X = 0.5 + Local[Horizontal] * Scale * ((Face % 2) == (Axis == 1 ? 1 : 0) ? 1 : -1);
            const float Y = 0.5 - Local[Vertical] * Scale;
            Canvas->AddSlot().Anchors(FAnchors(X, Y)).Alignment(FVector2D(0.5, 0.5))
                .Offset(FMargin(0, 0, 32, 26))
            [
                SNew(SButton)
                .Visibility_Lambda([View, Face]()
                {
                    return *View == Face ? EVisibility::Visible : EVisibility::Collapsed;
                })
                .HAlign(HAlign_Center).ContentPadding(0)
                .ToolTipText(FText::FromString(FString::Printf(TEXT("Connector %d | %s cm | CanConnect"),
                    Index, *Point.PositionCm.ToString())))
                .ButtonColorAndOpacity_Lambda([Flag]()
                {
                    bool Enabled = false;
                    Flag->GetValue(Enabled);
                    return FSlateColor(Enabled ? FLinearColor(0.05f, 0.8f, 0.22f) : FLinearColor(0.9f, 0.08f, 0.05f));
                })
                .Text_Lambda([Flag]()
                {
                    bool Enabled = false;
                    Flag->GetValue(Enabled);
                    return FText::FromString(Enabled ? TEXT("ON") : TEXT("OFF"));
                })
                .OnClicked_Lambda([Flag]()
                {
                    // Property handles supply undo, package dirtying and Details notifications.
                    bool Enabled = false;
                    if (Flag->GetValue(Enabled) == FPropertyAccess::Success)
                    {
                        Flag->SetValue(!Enabled);
                    }
                    return FReply::Handled();
                })
            ];
        }
        Builder.EditCategory("Connections", FText::GetEmpty(), ECategoryPriority::Important)
            .AddCustomRow(FText::FromString(TEXT("Connector Viewport CanConnect"))).WholeRowContent()
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()[Faces]
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
            [
                SNew(SBox).WidthOverride(320).HeightOverride(320)[Canvas]
            ]
        ];
    }
};
