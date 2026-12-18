// Rebuild dirty cells before traversing the quotient graph for structures and hulls.
#include "Assembly/ChunkConnectivity.h"

namespace BTB::Assembly
{
void FChunkConnectivity::Initialize(int32 Count, TFunctionRef<FVector(int32)> Center)
{
    Cells.Reset();
    Pending.Reset();
    CellOf.SetNum(Count);
    ClusterOf.Init(INDEX_NONE, Count);
    TMap<FIntVector, int32> Lookup;
    for (int32 I = 0; I < Count; ++I)
    {
        const FVector P = Center(I) / Width;
        const FIntVector Key(FMath::FloorToInt(P.X), FMath::FloorToInt(P.Y), FMath::FloorToInt(P.Z));
        const int32 Id = Lookup.FindOrAdd(Key, Cells.Num());
        if (Id == Cells.Num())
        {
            Cells.AddDefaulted_GetRef().Key = Key;
        }
        CellOf[I] = Id;
        Cells[Id].Parts.Add(I);
    }
    DirtyAll();
}

void FChunkConnectivity::Dirty(int32 Part)
{
    Pending.Add(CellOf[Part]);
}

void FChunkConnectivity::DirtyAll()
{
    for (int32 I = 0; I < Cells.Num(); ++I)
    {
        Pending.Add(I);
    }
}

const FChunkConnectivity::FCluster* FChunkConnectivity::Resolve(int32 Part) const
{
    return ClusterOf[Part] == INDEX_NONE ? nullptr : &Cells[CellOf[Part]].Clusters[ClusterOf[Part]];
}

void FChunkConnectivity::Update(TFunctionRef<bool(int32)> Alive, FNeighbors Neighbors,
    TFunctionRef<bool(int32)> Supported)
{
    Rebuilt = Pending.Num();
    for (int32 Id : Pending)
    {
        auto& Cell = Cells[Id];
        Cell.Clusters.Reset();
        for (int32 Part : Cell.Parts)
        {
            ClusterOf[Part] = INDEX_NONE;
        }
        for (int32 Root : Cell.Parts)
        {
            if (ClusterOf[Root] != INDEX_NONE || !Alive(Root))
            {
                continue;
            }
            const int32 Label = Cell.Clusters.Num();
            auto& Cluster = Cell.Clusters.AddDefaulted_GetRef();
            ClusterOf[Root] = Label;
            Cluster.Members.Add(Root);
            for (int32 Head = 0; Head < Cluster.Members.Num(); ++Head)
            {
                const int32 Part = Cluster.Members[Head];
                Cluster.bSupported |= Supported(Part);
                Neighbors(Part, [&](int32 Other)
                {
                    if (CellOf[Other] != Id)
                    {
                        Cluster.Exits.Add(Other);
                    }
                    else if (ClusterOf[Other] == INDEX_NONE && Alive(Other))
                    {
                        ClusterOf[Other] = Label;
                        Cluster.Members.Add(Other);
                    }
                });
            }
        }
    }
    Pending.Reset();
}

void FChunkConnectivity::Collect(TConstArrayView<int32> Seeds, bool bFull, TArray<TArray<int32>>& Groups)
{
    Visited = 0;
    Groups.Reset();
    TSet<const FCluster*> Seen;
    TSet<const FCluster*> Safe;
    TArray<const FCluster*> Queue;
    auto Search = [&](const FCluster* Root)
    {
        if (!Root || Seen.Contains(Root))
        {
            return;
        }
        Queue.Reset();
        Queue.Add(Root);
        Seen.Add(Root);
        bool bSafe = false;
        for (int32 Head = 0; Head < Queue.Num(); ++Head)
        {
            ++Visited;
            const FCluster* Node = Queue[Head];
            bSafe |= Node->bSupported;
            if (bSafe && !bFull)
            {
                break;
            }
            for (int32 Part : Node->Exits)
            {
                const FCluster* Next = Resolve(Part);
                if (Next && !Seen.Contains(Next))
                {
                    Seen.Add(Next);
                    Queue.Add(Next);
                }
                else if (Next && Safe.Contains(Next))
                {
                    bSafe = true;
                }
            }
        }
        if (bSafe)
        {
            Safe.Append(Queue);
            return;
        }
        auto& Parts = Groups.AddDefaulted_GetRef();
        for (auto* Node : Queue)
        {
            Parts.Append(Node->Members);
        }
        Parts.Sort();
    };
    if (bFull)
    {
        for (const auto& Cell : Cells)
        {
            for (const auto& Cluster : Cell.Clusters)
            {
                Search(&Cluster);
            }
        }
        Groups.Sort([](const auto& A, const auto& B) { return A[0] < B[0]; });
    }
    else
    {
        for (int32 Root : Seeds)
        {
            Search(Resolve(Root));
        }
    }
}
}
