// Adds a six-face connector overview to the Part asset editor.
#pragma once

#include "IDetailCustomization.h"
#include "DetailLayoutBuilder.h"
#include "DetailCategoryBuilder.h"
#include "DetailWidgetRow.h"
#include "Design/Parts/PartCatalogAsset.h"
#include "PropertyHandle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/AppStyle.h"
#include "AssetThumbnail.h"
#include "Engine/StaticMesh.h"
#include "IPropertyUtilities.h"

class FPartConnectorDetails final : public IDetailCustomization
{
    static int32 FaceOf(const FVector& Normal)
    {
        const FVector N = Normal.GetAbs();
        const int32 Axis = N.X >= N.Y && N.X >= N.Z ? 0 : (N.Y >= N.Z ? 1 : 2);
        return Axis * 2 + (Normal[Axis] < 0 ? 1 : 0);
    }

    static TSharedRef<SWidget> Toggle(TSharedPtr<IPropertyHandle> Flag, FString Label, FVector Position)
    {
        return SNew(SBox).WidthOverride(108).HeightOverride(38)
        [
            SNew(SButton).HAlign(HAlign_Center).VAlign(VAlign_Center).ContentPadding(2)
            .ToolTipText(FText::FromString(Label + TEXT("  |  ") + Position.ToString() + TEXT(" cm")))
            .ButtonColorAndOpacity_Lambda([Flag]()
            {
                bool Enabled = false;
                Flag->GetValue(Enabled);
                return FSlateColor(Enabled ? FLinearColor(0.04f, 0.62f, 0.38f) : FLinearColor(0.78f, 0.15f, 0.09f));
            })
            .OnClicked_Lambda([Flag]()
            {
                bool Enabled = false;
                if (Flag->GetValue(Enabled) == FPropertyAccess::Success)
                {
                    Flag->SetValue(!Enabled);
                }
                return FReply::Handled();
            })
            [
                SNew(STextBlock).Font(FAppStyle::GetFontStyle("SmallFont"))
                .Text_Lambda([Flag, Label]()
                {
                    bool Enabled = false;
                    Flag->GetValue(Enabled);
                    return FText::FromString(Label + (Enabled ? TEXT("   ON") : TEXT("   OFF")));
                })
            ]
        ];
    }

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
        auto* Part = Cast<UBTBPartAsset>(Objects[0].Get());
        if (!Part)
        {
            return;
        }
        const TWeakPtr<IPropertyUtilities> Utilities = Builder.GetPropertyUtilities();
        auto Refresh = FSimpleDelegate::CreateLambda([Utilities]()
        {
            if (auto Pinned = Utilities.Pin())
            {
                Pinned->RequestForceRefresh();
            }
        });
        Builder.GetProperty(GET_MEMBER_NAME_CHECKED(UBTBPartAsset, Mesh))->SetOnPropertyValueChanged(Refresh);
        Builder.GetProperty(GET_MEMBER_NAME_CHECKED(UBTBPartAsset, bHasConnections))->SetOnPropertyValueChanged(Refresh);
        auto& Overview = Builder.EditCategory("PartOverview", FText::FromString(TEXT("部件总览")), ECategoryPriority::Important);
        Overview.SetSortOrder(0);
        auto Cards = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
        Overview.AddCustomRow(FText::FromString(TEXT("Mesh Connector CanConnect 总览"))).WholeRowContent()[Cards];
        if (auto* Mesh = Part->Mesh.LoadSynchronous())
        {
            Thumbnail = MakeShared<FAssetThumbnail>(Mesh, 256, 256, Builder.GetThumbnailPool());
            Cards->AddSlot()
            [
                SNew(SBox).WidthOverride(128).HeightOverride(128)[Thumbnail->MakeThumbnailWidget()]
            ];
        }
        auto Points = Builder.GetProperty(GET_MEMBER_NAME_CHECKED(UBTBPartAsset, Connection))->GetChildHandle(TEXT("Connectors"));
        if (!Points || !Part->bHasConnections || Part->Connection.Connectors.IsEmpty())
        {
            Cards->AddSlot()[SNew(STextBlock).Text(FText::FromString(TEXT("无启用的连接点数组")))];
            return;
        }
        const auto& List = Part->Connection.Connectors;
        const TCHAR* Names[] = {TEXT("Forward"), TEXT("Back"), TEXT("Right"), TEXT("Left"), TEXT("Up"), TEXT("Down")};
        const TCHAR* Titles[] = {TEXT("前  +X"), TEXT("后  -X"), TEXT("右  +Y"), TEXT("左  -Y"), TEXT("上  +Z"), TEXT("下  -Z")};
        for (int32 Face = 0; Face < 6; ++Face)
        {
            const int32 Axis = Face / 2;
            const int32 H = Axis == 0 ? 1 : 0;
            const int32 V = Axis == 2 ? 1 : 2;
            const int32 Sign = (Face % 2 == (Axis == 1 ? 1 : 0)) ? 1 : -1;
            auto Grid = SNew(SGridPanel);
            Cards->AddSlot()
            [
                SNew(SBorder).Padding(6)
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(2, 0, 2, 4)
                    [SNew(STextBlock).Text(FText::FromString(Titles[Face]))]
                    + SVerticalBox::Slot().AutoHeight()[Grid]
                ]
            ];
            // Rank local coordinates independently so opposite faces mirror without changing asset order.
            TArray<double> Columns, Rows;
            for (const auto& Point : List)
            {
                if (FaceOf(Point.Normal) == Face)
                {
                    Columns.AddUnique(Sign * Point.PositionCm[H]);
                    Rows.AddUnique(-Point.PositionCm[V]);
                }
            }
            Columns.Sort();
            Rows.Sort();
            int32 Number = 0;
            for (int32 Index = 0; Index < List.Num(); ++Index)
            {
                const auto& Point = List[Index];
                if (FaceOf(Point.Normal) != Face)
                {
                    continue;
                }
                auto Element = Points->GetChildHandle(Index);
                if (!Element)
                {
                    continue;
                }
                const FString Label = FString::Printf(TEXT("%s %d"), Names[Face], ++Number);
                Element->SetPropertyDisplayName(FText::FromString(Label));
                Element->GetChildHandle(TEXT("PositionCm"))->SetOnChildPropertyValueChanged(Refresh);
                Element->GetChildHandle(TEXT("Normal"))->SetOnChildPropertyValueChanged(Refresh);
                auto Flag = Element->GetChildHandle(TEXT("bCanConnect"));
                if (Flag)
                {
                    Grid->AddSlot(Columns.Find(Sign * Point.PositionCm[H]), Rows.Find(-Point.PositionCm[V]))
                        .Padding(2)[Toggle(Flag, Label, Point.PositionCm)];
                }
            }
            if (!Number)
            {
                Grid->AddSlot(0, 0)[SNew(STextBlock).Text(FText::FromString(TEXT("—")))];
            }
        }
    }

private:
    TSharedPtr<FAssetThumbnail> Thumbnail;
};
