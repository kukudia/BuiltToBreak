// Searches a bounded set of catalog-derived layouts using the same rules as Workshop.
#include "DesignGeneration/VehicleGenerator.h"

#include "Assembly/ShipAssembly.h"
#include "Build/BuildGrid.h"
#include "Design/DesignTopology.h"
#include "Misc/SecureHash.h"
#include "Misc/Crc.h"
#include "Math/RandomStream.h"
#include "Modules/ModuleManager.h"
#include "Power/PowerNetwork.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, BTBDesignGenerator);

namespace BTB::DesignGeneration
{
namespace
{
using namespace Design;
using namespace Build;
using Power::EPowerRole;

enum class ESlot : uint8 { Cockpit, Spine, Controller, Hover, Forward, Turret, Generator, Relay };
constexpr int32 MaxTurrets = 4;
constexpr int32 BeamWidth = 24;
constexpr int32 MaxPerParent = 6;
constexpr int32 MaxGraphChecks = 18000;
constexpr int32 MaxSupportParts = 4;
constexpr double Cell = DefaultGridSizeCm;

const TCHAR* SlotName(ESlot Slot)
{
    switch (Slot)
    {
    case ESlot::Cockpit: return TEXT("cockpit");
    case ESlot::Spine: return TEXT("structure");
    case ESlot::Controller: return TEXT("hover controller");
    case ESlot::Hover: return TEXT("hover thruster");
    case ESlot::Forward: return TEXT("forward thruster");
    case ESlot::Turret: return TEXT("turret");
    case ESlot::Generator: return TEXT("generator");
    case ESlot::Relay: return TEXT("relay");
    }
    return TEXT("unknown");
}

bool HasPowerRole(const FDesignPartDefinition& P, EPowerRole Role)
{
    return P.Power.IsSet() && P.Power->Role == Role;
}

bool Matches(const FDesignPartDefinition& P, ESlot Slot)
{
    if (P.bBaseCore || P.bHangar || P.GridSizeCells.GetMin() < 1 ||
        !P.Connection.IsSet() || P.Connection->Connectors.IsEmpty())
    {
        return false;
    }
    if (P.bCockpit || P.bTurret)
    {
        return P.bCockpit == (Slot == ESlot::Cockpit) && P.bTurret == (Slot == ESlot::Turret) &&
            (!P.bTurret || HasPowerRole(P, EPowerRole::Load));
    }
    const bool bLoad = HasPowerRole(P, EPowerRole::Load);
    switch (Slot)
    {
    case ESlot::Spine: return !P.Power.IsSet() && !P.Thrust.IsSet() && !P.Hover.IsSet();
    case ESlot::Controller: return bLoad && P.Hover.IsSet() && !P.Thrust.IsSet();
    case ESlot::Hover: return bLoad && P.Thrust.IsSet() && P.Thrust->Kind == EBTBPartThrustKind::Hover;
    case ESlot::Forward: return bLoad && P.Thrust.IsSet() &&
        (P.Thrust->Kind == EBTBPartThrustKind::Main || P.Thrust->Kind == EBTBPartThrustKind::Universal);
    case ESlot::Generator: return HasPowerRole(P, EPowerRole::Generator) && P.Power->OutputPower > 0;
    case ESlot::Relay: return HasPowerRole(P, EPowerRole::Relay) && P.Power->PowerRangeCm > 0 && P.Power->ConnectionRangeCm > 0;
    default: return false;
    }
}

int32 Volume(const FDesignPartDefinition& P)
{
    return P.GridSizeCells.X * P.GridSizeCells.Y * P.GridSizeCells.Z;
}

FString Fingerprint(const FDesignCatalog& Catalog)
{
    FString Stream = TEXT("BTBVehicleCatalog1;");
    const auto PutStr = [&](const FString& V) { Stream += FString::Printf(TEXT("%d:%s;"), V.Len(), *V); };
    const auto Put = [&](double V) { Stream += FString::Printf(TEXT("%.17g;"), V == 0.0 ? 0.0 : V); };
    const auto Vec = [&](const FVector& V) { Put(V.X); Put(V.Y); Put(V.Z); };
    for (const auto& P : Catalog)
    {
        PutStr(P.Id); PutStr(P.UnityPath);
        Put(P.bCockpit); Put(P.bTurret); Put(P.bBaseCore); Put(P.bHangar);
        Put(P.MassKg); Put(P.MaxDurability);
        Put(P.GridSizeCells.X); Put(P.GridSizeCells.Y); Put(P.GridSizeCells.Z);
        Vec(P.Collision.SizeCm); Put(P.Collision.SpeedThresholdCmPerSec); Put(P.Collision.DamagePerJoule);
        Put(P.Explosion.bEnabled); Put(P.Explosion.ImpulseNs); Put(P.Explosion.TerrainEnergy);
        Put(P.Explosion.DisconnectProbability);
        Put(P.Connection.IsSet());
        if (P.Connection.IsSet())
        {
            Vec(P.Connection->ProbeCenterCm); Put(P.Connection->bAutoOrient); Put(P.Connection->Connectors.Num());
            for (const auto& Point : P.Connection->Connectors) { Vec(Point.PositionCm); Vec(Point.Normal); }
        }
        Put(P.Power.IsSet());
        if (P.Power.IsSet())
        {
            const auto& V = *P.Power;
            Put(static_cast<int32>(V.Role)); Vec(V.OffsetCm); Put(V.OutputPower); Put(V.PowerRangeCm);
            Put(V.ConnectionRangeCm); Put(V.MinWorkingPower); Put(V.StandardWorkingPower);
        }
        Put(P.Thrust.IsSet());
        if (P.Thrust.IsSet())
        {
            Put(static_cast<int32>(P.Thrust->Kind)); Put(P.Thrust->MaxThrustN); Put(P.Thrust->MaxThrustChangeRateNPerSec);
        }
        Put(P.Hover.IsSet());
        if (P.Hover.IsSet())
        {
            const auto& H = *P.Hover;
            Put(H.TargetHeightCm); Put(H.ToleranceCm); Put(H.HeightI); Put(H.HeightD); Put(H.GravityCompensation);
            Put(H.MaxTiltDeg); Put(H.TiltP); Put(H.TiltD); Put(H.RotationSmoothing); Put(H.HeadingResponse);
        }
    }
    FTCHARToUTF8 Data(*Stream);
    uint8 Digest[20];
    FSHA1::HashBuffer(Data.Get(), Data.Length(), Digest);
    return BytesToHex(Digest, UE_ARRAY_COUNT(Digest));
}

struct FStage
{
    ESlot Slot;
    FVector PreferredCells;
};
struct FCandidate
{
    const FDesignPartDefinition* Part = nullptr;
    FVector Center = FVector::ZeroVector;
    FQuat Rotation = FQuat::Identity;
    double Cost = 0;
    uint32 Tie = 0;
};
struct FState
{
    FDesignDocument Document;
    double Cost = 0;
    double PowerPenalty = 0;
};

struct FPartIdKeys : TDefaultMapKeyFuncs<FString, const FDesignPartDefinition*, false>
{
    static bool Matches(const FString& A, const FString& B) { return A.Equals(B, ESearchCase::CaseSensitive); }
    static uint32 GetKeyHash(const FString& Key) { return FCrc::StrCrc32(*Key); }
};

class FSearch
{
public:
    FSearch(const FDesignCatalog& InCatalog, int32 Seed, FGenerationReport& InReport)
        : Catalog(InCatalog), Random(Seed), SeedBits(static_cast<uint32>(Seed)), Report(InReport)
    {
        for (const auto& Part : Catalog) { ById.Add(Part.Id, &Part); }
    }

    TArray<const FDesignPartDefinition*> Candidates(ESlot Slot) const
    {
        TArray<const FDesignPartDefinition*> Out;
        for (const auto& Part : Catalog)
        {
            if (Matches(Part, Slot)) { Out.Add(&Part); }
        }
        if (Slot == ESlot::Spine)
        {
            Out.StableSort([](const FDesignPartDefinition& A, const FDesignPartDefinition& B)
            {
                return Volume(A) < Volume(B);
            });
            // Prefer compact joiners but cap only this high-cardinality class, not power or thrust alternatives.
            if (Out.Num() > 16) { Out.SetNum(16); }
        }
        return Out;
    }

    bool HasController(const FDesignDocument& Doc) const
    {
        return Doc.Parts.ContainsByPredicate([&](const FDesignPart& P)
        {
            const auto* Type = ById.FindChecked(P.TypeId);
            return Type->Hover.IsSet() && HasPowerRole(*Type, EPowerRole::Load);
        });
    }

    void ReadPower(const FDesignDocument& Doc, FGenerationReport& R) const
    {
        R.GeneratorCapacity = R.RequestedPower = R.DeliveredPower = 0;
        R.WorstSupplyFraction = 1;
        TArray<Power::FPowerNode> Nodes;
        FString Error;
        if (!Power::FPowerNetwork::BuildNodes(Doc, Catalog, Nodes, Error))
        {
            R.WorstSupplyFraction = 0;
            return;
        }
        for (auto& N : Nodes)
        {
            N.bWorkRequested = N.Role == EPowerRole::Load;
            if (N.Role == EPowerRole::Generator) { R.GeneratorCapacity += N.OutputPower; }
        }
        Power::FPowerNetwork Network;
        Network.Rebuild(Nodes);
        for (int32 I = 0; I < Nodes.Num(); ++I)
        {
            if (!Nodes[I].bWorkRequested) { continue; }
            const auto& State = Network.GetState(I);
            const double Need = FMath::Max(Nodes[I].MinWorkingPower, Nodes[I].StandardWorkingPower);
            R.RequestedPower += Need;
            R.DeliveredPower += State.CurrentPower;
            const double Fraction = !State.bWorking ? 0.0 : Need <= 0.0 ? 1.0 :
                FMath::Clamp(static_cast<double>(State.CurrentPower) / Need, 0.0, 1.0);
            R.WorstSupplyFraction = FMath::Min(R.WorstSupplyFraction, Fraction);
        }
    }

    bool Validate(const FDesignDocument& Doc, int32 Turrets, FGenerationReport& R) const
    {
        FString Error;
        FBlockGraph Graph;
        Assembly::FShipBody Body;
        if (!FBlockGraph::Build(Doc, Catalog, Graph, Error) ||
            !Assembly::FShipBody::Build(Doc, Catalog, Body, Error))
        {
            R.Detail = Error;
            return false;
        }
        R.ConnectedComponents = Graph.FindComponents().Num();
        R.PartCount = Body.Parts.Num();
        R.MassKg = Body.MassKg;
        R.BoundsCm = Body.BoundsCm.GetSize();
        R.TurretCount = R.StructuralCells = 0;
        R.Durability = R.HoverCapacityN = R.ForwardCapacityN = 0;
        FVector HoverMoment = FVector::ZeroVector, ForwardMoment = FVector::ZeroVector;
        for (const auto& Part : Body.Parts) { R.Durability += Part.MaxDurability; }
        for (const auto& P : Doc.Parts)
        {
            const auto& T = *ById.FindChecked(P.TypeId);
            R.TurretCount += T.bTurret ? 1 : 0;
            if (Matches(T, ESlot::Spine)) { R.StructuralCells += Volume(T); }
            if (T.Thrust.IsSet() && HasPowerRole(T, EPowerRole::Load))
            {
                const FVector Arm = P.LocalTransform.GetLocation() - Body.CenterOfMassCm;
                if (T.Thrust->Kind == EBTBPartThrustKind::Hover)
                {
                    R.HoverCapacityN += T.Thrust->MaxThrustN;
                    HoverMoment += FVector(Arm.X, Arm.Y, 0) * T.Thrust->MaxThrustN;
                }
                else
                {
                    const double Force = T.Thrust->MaxThrustN *
                        FMath::Max(0.0, P.LocalTransform.GetUnitAxis(EAxis::X).X);
                    R.ForwardCapacityN += Force;
                    ForwardMoment += FVector(0, Arm.Y, Arm.Z) * Force;
                }
            }
        }
        R.HoverCenterOffsetCm = R.HoverCapacityN > 0 ? HoverMoment.Length() / R.HoverCapacityN : 0;
        R.ForwardCenterOffsetCm = R.ForwardCapacityN > 0 ? ForwardMoment.Length() / R.ForwardCapacityN : 0;
        ReadPower(Doc, R);
        if (R.ConnectedComponents != 1 || Body.CockpitPartIndex == INDEX_NONE ||
            !Doc.Parts.IsValidIndex(Body.HoverControllerPartIndex) ||
            !HasPowerRole(*ById.FindChecked(Doc.Parts[Body.HoverControllerPartIndex].TypeId), EPowerRole::Load) ||
            R.HoverCapacityN <= 0 || R.ForwardCapacityN <= 0 || R.TurretCount != Turrets ||
            R.WorstSupplyFraction < 0.99999)
        {
            R.Detail = TEXT("Vehicle failed connected-body, powered flight-part or full-load checks.");
            return false;
        }
        return true;
    }

    TArray<FState> Extend(const TArray<FState>& Beam, const FStage& Stage, bool bRankPower = false)
    {
        TArray<FState> Next;
        const auto Types = Candidates(Stage.Slot);
        for (const auto& State : Beam)
        {
            if (Stage.Slot == ESlot::Controller && HasController(State.Document))
            {
                Next.Add(State);
                continue;
            }
            if (Report.Attempts >= MaxGraphChecks) { break; }
            FBuildSession Session(Catalog);
            FString Error;
            if (!Session.ImportDesign(State.Document, Error)) { continue; }
            const auto& Geometry = Session.GetGeometry();
            TArray<FCandidate> Proposals;
            const bool bRoot = State.Document.Parts.IsEmpty();
            const FVector Origin = bRoot ? FVector::ZeroVector : State.Document.Parts[0].LocalTransform.GetLocation();
            const FVector Target = Origin + Stage.PreferredCells * Cell;
            const auto* PreviousHover = Stage.Slot == ESlot::Hover ?
                State.Document.Parts.FindByPredicate([&](const FDesignPart& P)
                    { return Matches(*ById.FindChecked(P.TypeId), ESlot::Hover); }) : nullptr;
            for (const auto* Type : Types)
            {
                // Full manual lift drives every hover nozzle to its own maximum. Matched capacity
                // avoids a nominally symmetric mount pair producing strongly asymmetric force.
                if (PreviousHover && Type->Thrust->MaxThrustN != ById.FindChecked(PreviousHover->TypeId)->Thrust->MaxThrustN)
                { continue; }
                for (int32 Yaw = 0; Yaw < ((bRoot || Stage.Slot == ESlot::Forward) ? 1 : 4); ++Yaw)
                {
                    const FQuat Rotation = FRotator(0, Yaw * 90, 0).Quaternion();
                    TSet<FIntVector> Seen;
                    const auto Propose = [&](const FVector& Approximate)
                    {
                        const FVector Center = Geometry.SnapCenterByMinCorner(Approximate, Rotation, Type->GridSizeCells);
                        const FIntVector Key(FMath::RoundToInt(Center.X * 2 / Cell), FMath::RoundToInt(Center.Y * 2 / Cell),
                            FMath::RoundToInt(Center.Z * 2 / Cell));
                        if (Seen.Contains(Key)) { return; }
                        Seen.Add(Key);
                        const FBox Bounds = Geometry.GetBounds(Center, Rotation, Type->GridSizeCells);
                        if (bRoot || FVector::DistSquared(Origin, Bounds.GetClosestPointTo(Origin)) <= FMath::Square(12.0 * Cell))
                        {
                            const double Bias = Stage.Slot == ESlot::Spine ? 0.15 * Volume(*Type) :
                                Stage.Slot == ESlot::Hover ? 0.55 * Volume(*Type) : 0.0;
                            Proposals.Add({Type, Center, Rotation, FVector::DistSquared(Center, Target) / (Cell * Cell) +
                                Bias + Random.FRand() * 0.35, Random.GetUnsignedInt()});
                        }
                    };
                    if (bRoot) { Propose(FVector::ZeroVector); continue; }
                    for (const auto& Placed : State.Document.Parts)
                    {
                        const auto* Parent = ById.FindChecked(Placed.TypeId);
                        for (const auto& A : Parent->Connection->Connectors)
                        {
                            const FVector Position = Placed.LocalTransform.TransformPositionNoScale(A.PositionCm);
                            const FVector Normal = Placed.LocalTransform.TransformVectorNoScale(A.Normal);
                            for (const auto& B : Type->Connection->Connectors)
                            {
                                // Opposing normals propose an anchor only. The actual graph owns connection acceptance.
                                if (FVector::DotProduct(Normal, Rotation.RotateVector(B.Normal)) < 0)
                                {
                                    Propose(Position - Rotation.RotateVector(B.PositionCm));
                                }
                            }
                        }
                    }
                }
            }
            Proposals.StableSort([](const FCandidate& A, const FCandidate& B)
            {
                return A.Cost == B.Cost ? A.Tie < B.Tie : A.Cost < B.Cost;
            });
            int32 Accepted = 0;
            for (const auto& P : Proposals)
            {
                if (Accepted >= MaxPerParent || Report.Attempts >= MaxGraphChecks) { break; }
                if (!Session.ValidatePlacement(P.Part->Id, P.Center, P.Rotation, Error)) { continue; }
                // Only this scratch session receives the new instance; Undo restores the parent for each trial.
                const FString Id = FString::Printf(TEXT("gen-%08x-%04d"), SeedBits, State.Document.Parts.Num());
                if (!Session.PlaceWithInstanceId(P.Part->Id, P.Center, P.Rotation, Id, Error)) { continue; }
                FDesignDocument Doc = Session.ExportDesign(TEXT("GeneratedMedium"));
                Session.Undo();
                for (auto& Part : Doc.Parts) { Part.bTurret = ById.FindChecked(Part.TypeId)->bTurret; }
                ++Report.Attempts;
                FBlockGraph Graph;
                if (!FBlockGraph::Build(Doc, Catalog, Graph, Error) || Graph.FindComponents().Num() != 1) { continue; }
                FState& New = Next.Add_GetRef({MoveTemp(Doc), State.Cost + P.Cost, 0});
                if (bRankPower)
                {
                    FGenerationReport Power;
                    ReadPower(New.Document, Power);
                    New.PowerPenalty = (1.0 - Power.WorstSupplyFraction) * 20.0 +
                        (Power.RequestedPower > 0 ? 25.0 * (1.0 - Power.DeliveredPower / Power.RequestedPower) : 0.0);
                }
                ++Accepted;
            }
        }
        Next.StableSort([](const FState& A, const FState& B)
        {
            return A.Cost + A.PowerPenalty < B.Cost + B.PowerPenalty;
        });
        if (Next.Num() > BeamWidth) { Next.SetNum(BeamWidth); }
        return Next;
    }

private:
    const FDesignCatalog& Catalog;
    TMap<FString, const FDesignPartDefinition*, FDefaultSetAllocator, FPartIdKeys> ById;
    FRandomStream Random;
    uint32 SeedBits;
    FGenerationReport& Report;
};
}

const TCHAR* VehicleClassName(EVehicleClass Class)
{
    switch (Class)
    {
    case EVehicleClass::Light: return TEXT("Light");
    case EVehicleClass::Medium: return TEXT("Medium");
    case EVehicleClass::Heavy: return TEXT("Heavy");
    default: return TEXT("Unknown");
    }
}

bool ParseVehicleClass(const FString& Value, EVehicleClass& Out)
{
    for (const auto Class : {EVehicleClass::Light, EVehicleClass::Medium, EVehicleClass::Heavy})
    {
        if (Value.Equals(VehicleClassName(Class), ESearchCase::IgnoreCase)) { Out = Class; return true; }
    }
    return false;
}

bool ParseGenerationInteger(const FString& S, int32& Out)
{
    if (S.IsEmpty() || S.Len() > 11) { return false; }
    const int32 Start = S[0] == TCHAR('-') ? 1 : 0;
    if (Start == S.Len()) { return false; }
    for (int32 I = Start; I < S.Len(); ++I)
    {
        if (S[I] < TCHAR('0') || S[I] > TCHAR('9')) { return false; }
    }
    const int64 N = FCString::Atoi64(*S);
    if (N < MIN_int32 || N > MAX_int32) { return false; }
    Out = static_cast<int32>(N);
    return true;
}

FVehicleResult GenerateVehicle(const FVehicleRequest& Request, const FDesignCatalog& Input)
{
    FVehicleResult Result;
    auto& R = Result.Report;
    FDesignCatalog Catalog = Input;
    Catalog.Sort([](const FDesignPartDefinition& A, const FDesignPartDefinition& B)
    {
        return A.Id.Compare(B.Id, ESearchCase::CaseSensitive) < 0;
    });
    R.CatalogFingerprint = Fingerprint(Catalog);
    const int32 ClassIndex = static_cast<int32>(Request.Class);
    if (Request.TurretCount < 0 || Request.TurretCount > MaxTurrets || ClassIndex > 2)
    {
        R.Code = TEXT("invalid_request");
        R.Detail = FString::Printf(TEXT("Use Light, Medium or Heavy and TurretCount in [0, %d]."), MaxTurrets);
        return Result;
    }
    for (int32 I = 0; I < Catalog.Num(); ++I)
    {
        if (Catalog[I].Id.IsEmpty() || (I > 0 && Catalog[I - 1].Id.Equals(Catalog[I].Id, ESearchCase::CaseSensitive)))
        {
            R.Code = TEXT("invalid_catalog");
            R.Detail = TEXT("Part IDs must be nonempty and unique.");
            return Result;
        }
    }

    FSearch Search(Catalog, Request.Seed, R);
    // Goals are cells relative to the cockpit, not assumptions about individual parts.
    const TArray<FVector> Spine[] = {
        {{-1, 0, 0}},
        {{-1, 0, 0}, {-2, 0, 0}},
        {{-1, 0, 0}, {-2, 0, 0}, {-3, 0, 0}, {-2, -1, 0}, {-2, 1, 0}, {-4, 0, 0}}
    };
    TArray<FStage> Stages = {{ESlot::Cockpit, {0, 0, 0}}};
    for (const auto& Goal : Spine[ClassIndex]) { Stages.Add({ESlot::Spine, Goal}); }
    Stages.Add({ESlot::Controller, {-1, 0, 1}});
    // Provide fore/aft and left/right support even for compact builds; only the span changes by class.
    const double Rear = -1.5 - ClassIndex * 0.75;
    Stages.Add({ESlot::Hover, {0, -1, -1}});
    Stages.Add({ESlot::Hover, {0, 1, -1}});
    Stages.Add({ESlot::Hover, {Rear, -1, -1}});
    Stages.Add({ESlot::Hover, {Rear, 1, -1}});
    Stages.Add({ESlot::Forward, {-2.0 - ClassIndex, 0, 0}});
    for (int32 I = 0; I < Request.TurretCount; ++I)
    {
        Stages.Add({ESlot::Turret, {-1.0 - (I / 2), I % 2 == 0 ? -1.0 : 1.0, 1.0}});
    }
    Stages.Add({ESlot::Generator, {-1, 0, 0}});
    Stages.Add({ESlot::Relay, {-1, 0, 1}});
    TArray<FState> Beam;
    Beam.AddDefaulted();
    for (const auto& Stage : Stages)
    {
        const bool bPower = Stage.Slot == ESlot::Relay;
        Beam = Search.Extend(Beam, Stage, bPower);
        if (Beam.IsEmpty())
        {
            const bool bMissing = Search.Candidates(Stage.Slot).IsEmpty();
            R.Code = bMissing ? TEXT("missing_capability") :
                R.Attempts >= MaxGraphChecks ? TEXT("search_budget") : TEXT("placement_exhausted");
            R.Detail = FString::Printf(TEXT("No viable placement for %s within the vehicle search bounds."), SlotName(Stage.Slot));
            return Result;
        }
    }

    for (int32 Extra = 0; Extra <= MaxSupportParts && !Beam.IsEmpty(); ++Extra)
    {
        int32 Best = INDEX_NONE;
        double BestScore = TNumericLimits<double>::Max();
        FGenerationReport BestReport;
        for (int32 I = 0; I < Beam.Num(); ++I)
        {
            if (!Search.Validate(Beam[I].Document, Request.TurretCount, R)) { continue; }
            // Rank valid designs by the lever arms from the resolved mass center. This is a
            // geometric preference, not a replacement for Chaos or for the existing flight solver.
            const double Score = Beam[I].Cost + 0.45 * R.HoverCenterOffsetCm + 0.18 * R.ForwardCenterOffsetCm;
            if (Score < BestScore) { Best = I; BestScore = Score; BestReport = R; }
        }
        if (Best != INDEX_NONE)
        {
            R = MoveTemp(BestReport);
            R.Code = TEXT("ok");
            R.Detail.Reset();
            Beam[Best].Document.Id = FString(TEXT("Generated")) + VehicleClassName(Request.Class);
            Result.Design.Emplace(MoveTemp(Beam[Best].Document));
            return Result;
        }
        if (Extra == MaxSupportParts) { break; }
        Beam = Search.Extend(Beam, {Extra % 2 ? ESlot::Relay : ESlot::Generator, {-1, 0, 0}}, true);
    }
    R.Code = R.Attempts >= MaxGraphChecks ? TEXT("search_budget") : TEXT("vehicle_checks_failed");
    if (R.Detail.IsEmpty()) { R.Detail = TEXT("No fully powered, connected Vehicle was found."); }
    return Result;
}
}
