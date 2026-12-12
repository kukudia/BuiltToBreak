// Design-time diagnostics reuse the production topology and wireless allocation rules.
// Rebuild only after an edit; all loads request power to show design capacity, not live flight activity.
#include "Build/BTBBuildStage.h"

#include "DrawDebugHelpers.h"
#include "Design/StructuralMaterials.h"
#include "Engine/World.h"

bool ABTBBuildStage::IsDiagnosticEnabled(int32 Index) const
{
    return Index >= 0 && Index < UE_ARRAY_COUNT(DiagnosticFlags) && DiagnosticFlags[Index];
}

void ABTBBuildStage::SetDiagnosticEnabled(int32 Index, bool bEnabled)
{
    if (Index >= 0 && Index < UE_ARRAY_COUNT(DiagnosticFlags))
    {
        DiagnosticFlags[Index] = bEnabled;
    }
}

void ABTBBuildStage::RebuildDiagnostics()
{
    bDiagnosticsDirty = false;
    DiagnosticNodes.Reset();
    DiagnosticLoadByPart.Reset();
    DiagnosticLinks.Reset();
    DiagnosticPower.Clear();
    DiagnosticGraph = BTB::Design::FBlockGraph();
    DiagnosticError.Reset();
    DiagnosticDesign = Workshop->GetSession().ExportDesign(TEXT("Workshop Diagnostic"));
    if (!BTB::Design::FBlockGraph::Build(DiagnosticDesign, Workshop->GetCatalog(), DiagnosticGraph, DiagnosticError) ||
        !BTB::Power::FPowerNetwork::BuildNodes(DiagnosticDesign, Workshop->GetCatalog(), DiagnosticNodes, DiagnosticError))
    {
        return;
    }
    for (int32 Index = 0; Index < DiagnosticNodes.Num(); ++Index)
    {
        auto& Node = DiagnosticNodes[Index];
        Node.bWorkRequested = Node.Role == BTB::Power::EPowerRole::Load;
        if (Node.bWorkRequested)
        {
            DiagnosticLoadByPart.Add(Node.PartIndex, Index);
        }
    }
    DiagnosticPower.Rebuild(DiagnosticNodes);
    DiagnosticPower.GatherLinks(DiagnosticNodes, DiagnosticLinks);
}

void ABTBBuildStage::DrawDiagnostics()
{
    bool bAny = false;
    for (const bool bEnabled : DiagnosticFlags)
    {
        bAny |= bEnabled;
    }
    if (!bAny || !Workshop || !Workshop->HasSession() || !GetWorld())
    {
        return;
    }
    if (bDiagnosticsDirty)
    {
        RebuildDiagnostics();
    }
    if (!DiagnosticError.IsEmpty())
    {
        return;
    }
    const auto Enabled = [this](EBTBWorkshopDiagnostic Flag)
    {
        return IsDiagnosticEnabled(static_cast<int32>(Flag));
    };
    const auto States = DiagnosticPower.GetStates();
    const FVector Camera = Workshop->GetCameraLocation();
    constexpr double RangeSquared = 22000.0 * 22000.0;
    if (Enabled(EBTBWorkshopDiagnostic::PowerCoverage))
    {
        for (int32 Index = 0; Index < DiagnosticNodes.Num(); ++Index)
        {
            const auto& Node = DiagnosticNodes[Index];
            if (Node.Role == BTB::Power::EPowerRole::Relay && Node.bEnabled && Node.PowerRangeCm > 0 &&
                FVector::DistSquared(Camera, Node.LocalPositionCm) < RangeSquared)
            {
                DrawDebugBox(GetWorld(), Node.LocalPositionCm, FVector(Node.PowerRangeCm),
                    States[Index].AvailableNetworkPower > 0 ? FColor::Green : FColor::Red, false, -1, 0, 1);
            }
        }
    }
    if (Enabled(EBTBWorkshopDiagnostic::PowerConnections))
    {
        for (const auto& Link : DiagnosticLinks)
        {
            DrawDebugLine(GetWorld(), DiagnosticNodes[Link.X].LocalPositionCm,
                DiagnosticNodes[Link.Y].LocalPositionCm, FColor::Cyan, false, -1, 0, 1.5f);
        }
    }
    int32 Drawn = 0;
    for (int32 Index = 0; Index < DiagnosticDesign.Parts.Num() && Drawn < 512; ++Index)
    {
        const auto& Part = DiagnosticDesign.Parts[Index];
        const FVector Location = Part.LocalTransform.GetLocation();
        if (FVector::DistSquared(Camera, Location) > RangeSquared)
        {
            continue;
        }
        const auto* Definition = Workshop->FindPart(Part.TypeId);
        if (!Definition)
        {
            continue;
        }
        FString Status;
        bool bWarning = false;
        if (Enabled(EBTBWorkshopDiagnostic::ConnectionStatus) && Definition->Connection.IsSet())
        {
            const int32 Neighbors = DiagnosticGraph.GetNeighbors(Index).Num();
            Status += FString::Printf(TEXT("LINKS %d  "), Neighbors);
            bWarning |= Neighbors == 0 && !Definition->Connection->Connectors.IsEmpty();
        }
        if (Enabled(EBTBWorkshopDiagnostic::Durability))
        {
            const float Maximum = BTB::Design::ResolveStructuralProperties(*Definition,
                Part.MaterialId, Part.LocalTransform.GetScale3D()).Durability;
            Status += FString::Printf(TEXT("HP %.0f/%.0f  "), Maximum, Maximum);
        }
        if (Enabled(EBTBWorkshopDiagnostic::PowerStatus))
        {
            if (const int32* NodeIndex = DiagnosticLoadByPart.Find(Index))
            {
                const auto& State = States[*NodeIndex];
                Status += FString::Printf(TEXT("POWER %.0f%%"), State.bWorking ? State.SupplyEfficiency * 100 : 0);
                bWarning |= !State.bWorking || State.SupplyEfficiency < 1;
            }
        }
        if (!Status.IsEmpty())
        {
            ++Drawn;
            DrawDebugString(GetWorld(), Location + FVector(0, 0, 55), Status, nullptr,
                bWarning ? FColor::Orange : FColor::Green, 0, true);
        }
    }
}
