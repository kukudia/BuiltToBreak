#include "DesignGeneration/VehicleGenerator.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Algo/Reverse.h"
#include "Build/BuildGrid.h"
#include "Design/Parts/PartCatalog.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

using namespace BTB;
using namespace BTB::DesignGeneration;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBMediumVehicleM1, "BTB.DesignGeneration.Vehicle.Medium",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBMediumVehicleM1::RunTest(const FString&)
{
    Design::FDesignCatalog Catalog;
    FString Error;
    if (!Design::LoadPartCatalog(Catalog, Error)) { AddError(Error); return false; }
    const FVehicleRequest Request{42, 2};
    const auto First = GenerateVehicle(Request, Catalog);
    if (!First.Design.IsSet())
    {
        AddError(First.Report.Code + TEXT(": ") + First.Report.Detail);
        return false;
    }

    Build::FBuildSession Replay(Catalog);
    for (const auto& P : First.Design->Parts)
    {
        if (!Replay.Place(P.TypeId, P.LocalTransform.GetLocation(), P.LocalTransform.GetRotation(), Error, P.MaterialId))
        {
            AddError(Error);
            return false;
        }
        const auto& B = Replay.GetBlocks().Last();
        TestTrue(TEXT("Manual replay preserves position, rotation and footprint"),
            B.CenterCm.Equals(P.LocalTransform.GetLocation()) && B.Rotation.Equals(P.LocalTransform.GetRotation()) &&
            FVector(B.Dimensions).Equals(P.LocalTransform.GetScale3D()));
    }
    TestEqual(TEXT("Topology components"), First.Report.ConnectedComponents, 1);
    TestEqual(TEXT("Requested turret count"), First.Report.TurretCount, Request.TurretCount);
    TestTrue(TEXT("Every load is supplied"), First.Report.WorstSupplyFraction >= 0.99999);
    TestTrue(TEXT("Powered suspension and forward capacity"), First.Report.HoverCapacityN > 0 && First.Report.ForwardCapacityN > 0);

    Design::FDesignCatalog Reordered = Catalog;
    Algo::Reverse(Reordered);
    const auto Second = GenerateVehicle(Request, Reordered);
    TestEqual(TEXT("Fingerprint ignores catalog ordering"), Second.Report.CatalogFingerprint, First.Report.CatalogFingerprint);
    if (!TestTrue(TEXT("Reordered catalog still generates"), Second.Design.IsSet())) { return false; }

    const FString Dir = FPaths::ProjectSavedDir() / TEXT("Automation/DesignGeneration") / FGuid::NewGuid().ToString();
    const FString A = Dir / TEXT("a.design.json");
    const FString B = Dir / TEXT("b.design.json");
    TestTrue(TEXT("Save first"), Design::FDesignStore::SaveNew(A, Catalog, *First.Design, Error));
    TestTrue(TEXT("Save second"), Design::FDesignStore::SaveNew(B, Reordered, *Second.Design, Error));
    TArray<uint8> ABytes, BBytes, After;
    TestTrue(TEXT("Deterministic output bytes"), FFileHelper::LoadFileToArray(ABytes, *A) &&
        FFileHelper::LoadFileToArray(BBytes, *B) && ABytes == BBytes);
    Design::FDesignDocument Loaded;
    TestTrue(TEXT("Read generated Design"), Design::FDesignStore::Load(A, Catalog, Loaded, Error));
    TestEqual(TEXT("Round-trip part count"), Loaded.Parts.Num(), First.Design->Parts.Num());
    if (Loaded.Parts.Num() == First.Design->Parts.Num())
    {
        for (int32 I = 0; I < Loaded.Parts.Num(); ++I)
        {
            const auto& P = Loaded.Parts[I]; const auto& Q = First.Design->Parts[I];
            TestTrue(TEXT("Round-trip ID, type and transform"), P.Id == Q.Id && P.TypeId == Q.TypeId &&
                P.LocalTransform.Equals(Q.LocalTransform, 0.0001));
        }
    }
    Loaded.Id = TEXT("DoNotOverwrite");
    TestFalse(TEXT("Create-only save rejects a preexisting destination"), Design::FDesignStore::SaveNew(A, Catalog, Loaded, Error));
    TestTrue(TEXT("Collision leaves original bytes intact"), FFileHelper::LoadFileToArray(After, *A) && ABytes == After);
    IFileManager::Get().DeleteDirectory(*Dir, false, true);

    auto Mutated = Catalog;
    auto* Used = Mutated.FindByPredicate([&](const auto& P) { return P.Id == First.Design->Parts[0].TypeId; });
    if (!TestNotNull(TEXT("Generated cockpit resolves in fixture catalog"), Used)) { return false; }
    const double DeltaKg = Used->MassKg;
    Used->MassKg *= 2;
    const auto Modified = GenerateVehicle(Request, Mutated);
    TestTrue(TEXT("Relevant catalog edit changes fingerprint"), Modified.Report.CatalogFingerprint != First.Report.CatalogFingerprint);
    TestTrue(TEXT("Mass is recomputed from changed definitions"), Modified.Design.IsSet() &&
        FMath::IsNearlyEqual(Modified.Report.MassKg, First.Report.MassKg + DeltaKg, 0.05));

    // The fixture keeps capabilities but none of the original type IDs.
    auto Reidentified = Catalog;
    for (auto& P : Reidentified) { P.Id = TEXT("M1-fixture-") + P.Id; }
    const auto ReidentifiedResult = GenerateVehicle(Request, Reidentified);
    if (TestTrue(TEXT("Replacement IDs are discovered by capability"), ReidentifiedResult.Design.IsSet()))
    {
        for (const auto& P : ReidentifiedResult.Design->Parts)
        {
            TestTrue(TEXT("No generated block uses an old ID"), P.TypeId.StartsWith(TEXT("M1-fixture-")));
        }
        TestEqual(TEXT("Replacement fixture supplies the requested turrets"),
            ReidentifiedResult.Report.TurretCount, Request.TurretCount);
    }

    Mutated.RemoveAll([](const auto& P) { return P.bTurret; });
    const auto Missing = GenerateVehicle(Request, Mutated);
    TestFalse(TEXT("Missing capability never returns a partial Design"), Missing.Design.IsSet());
    TestEqual(TEXT("Missing capability is reported"), Missing.Report.Code, FString(TEXT("missing_capability")));
    const auto Invalid = GenerateVehicle({42, -1}, Catalog);
    TestFalse(TEXT("Invalid request publishes nothing"), Invalid.Design.IsSet());
    TestEqual(TEXT("Invalid request status"), Invalid.Report.Code, FString(TEXT("invalid_request")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBVehicleClasses, "BTB.DesignGeneration.Vehicle.Classes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBVehicleClasses::RunTest(const FString&)
{
    Design::FDesignCatalog Catalog;
    FString Error;
    if (!Design::LoadPartCatalog(Catalog, Error)) { AddError(Error); return false; }
    int32 Previous = 0;
    for (const auto Class : {EVehicleClass::Light, EVehicleClass::Medium, EVehicleClass::Heavy})
    {
        const FVehicleRequest Req{42, 2, Class};
        const auto Result = GenerateVehicle(Req, Catalog);
        const auto Label = FString(VehicleClassName(Class));
        if (!Result.Design.IsSet())
        {
            AddError(Label + TEXT(": ") + Result.Report.Code + TEXT(" ") + Result.Report.Detail);
            return false;
        }
        TestTrue(Label + TEXT(" structural occupied cells grow"), Result.Report.StructuralCells > Previous);
        Previous = Result.Report.StructuralCells;
        TestEqual(Label + TEXT(" exact turret count"), Result.Report.TurretCount, Req.TurretCount);
        TestEqual(Label + TEXT(" one connected component"), Result.Report.ConnectedComponents, 1);
        TestTrue(Label + TEXT(" full load and meaningful forward capacity"),
            Result.Report.WorstSupplyFraction >= 0.99999 && Result.Report.ForwardCapacityN > 0);
        Build::FBuildSession Replay(Catalog);
        for (const auto& P : Result.Design->Parts)
        {
            if (!Replay.Place(P.TypeId, P.LocalTransform.GetLocation(), P.LocalTransform.GetRotation(), Error))
            { AddError(Label + TEXT(" replay: ") + Error); return false; }
        }
        const auto Without = GenerateVehicle({57, 0, Class}, Catalog);
        TestTrue(Label + TEXT(" zero turrets on another seed"), Without.Design.IsSet() && Without.Report.TurretCount == 0);
        AddInfo(FString::Printf(TEXT("%s generated %d parts / %d structural cells, %.2f kg, bounds %s cm"),
            *Label, Result.Report.PartCount, Result.Report.StructuralCells, Result.Report.MassKg,
            *Result.Report.BoundsCm.ToString()));
    }
    return true;
}

namespace
{
void AuthorBox(Design::FDesignPartDefinition& P, const FIntVector Size)
{
    P.GridSizeCells = Size;
    P.Collision.SizeCm = FVector(Size) * 100.0;
    P.Connection.Emplace();
    P.Connection->Connectors.Reset();
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        const int32 U = (Axis + 1) % 3;
        const int32 V = (Axis + 2) % 3;
        for (const int32 Sign : {-1, 1})
        {
            for (int32 I = 0; I < Size[U]; ++I)
            {
                for (int32 J = 0; J < Size[V]; ++J)
                {
                    FVector Position = FVector::ZeroVector, Normal = FVector::ZeroVector;
                    Position[Axis] = Sign * Size[Axis] * 50.0;
                    Position[U] = (I + 0.5 - Size[U] * 0.5) * 100.0;
                    Position[V] = (J + 0.5 - Size[V] * 0.5) * 100.0;
                    Normal[Axis] = Sign;
                    P.Connection->Connectors.Add({Position, Normal});
                }
            }
        }
    }
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBVehicleGeometryAdaptation, "BTB.DesignGeneration.Vehicle.Geometry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBVehicleGeometryAdaptation::RunTest(const FString&)
{
    Design::FDesignCatalog Catalog;
    const auto Part = [&](const TCHAR* Id, EBTBPartPowerRole Role) -> Design::FDesignPartDefinition&
    {
        auto& P = Catalog.AddDefaulted_GetRef();
        P.Id = Id;
        AuthorBox(P, FIntVector(1, 1, 1));
        if (Role != EBTBPartPowerRole::None)
        {
            P.Power.Emplace();
            P.Power->Role = Role;
            if (Role == EBTBPartPowerRole::Load) { P.Power->MinWorkingPower = P.Power->StandardWorkingPower = 10; }
            if (Role == EBTBPartPowerRole::Generator) { P.Power->OutputPower = 500; }
            if (Role == EBTBPartPowerRole::Relay)
            { P.Power->PowerRangeCm = P.Power->ConnectionRangeCm = 800; }
        }
        return P;
    };
    Part(TEXT("fixture-cockpit"), EBTBPartPowerRole::None).bCockpit = true;
    Part(TEXT("fixture-spine"), EBTBPartPowerRole::None);
    Part(TEXT("fixture-controller"), EBTBPartPowerRole::Load).Hover.Emplace();
    for (const auto Kind : {EBTBPartThrustKind::Hover, EBTBPartThrustKind::Main})
    {
        auto& T = Part(Kind == EBTBPartThrustKind::Hover ? TEXT("fixture-hover") : TEXT("fixture-forward"),
            EBTBPartPowerRole::Load);
        T.Thrust.Emplace();
        T.Thrust->Kind = Kind;
        T.Thrust->MaxThrustN = 100;
    }
    Part(TEXT("fixture-turret"), EBTBPartPowerRole::Load).bTurret = true;
    Part(TEXT("fixture-generator"), EBTBPartPowerRole::Generator);
    Part(TEXT("fixture-relay"), EBTBPartPowerRole::Relay);

    const FVehicleRequest Req{42, 2, EVehicleClass::Medium};
    AuthorBox(Catalog[1], FIntVector(2, 1, 1));
    const auto First = GenerateVehicle(Req, Catalog);
    if (!TestTrue(TEXT("Independent synthetic catalog generates"), First.Design.IsSet())) { AddError(First.Report.Detail); return false; }
    AuthorBox(Catalog[1], FIntVector(1, 2, 2));
    Catalog[1].Id = TEXT("fixture-joiner-revised");
    Catalog[1].MaxDurability += 20;
    const auto Revised = GenerateVehicle(Req, Catalog);
    if (!TestTrue(TEXT("New footprint, ID and connectors generate"), Revised.Design.IsSet())) { AddError(Revised.Report.Detail); return false; }
    TestTrue(TEXT("Geometry changes fingerprint"), Revised.Report.CatalogFingerprint != First.Report.CatalogFingerprint);
    int32 Count = 0;
    for (const auto& P : Revised.Design->Parts)
    {
        if (P.TypeId == Catalog[1].Id)
        {
            ++Count;
            TestTrue(TEXT("Revised footprint is stored"), P.LocalTransform.GetScale3D() == FVector(1, 2, 2));
        }
    }
    TestTrue(TEXT("Revised part is selected and contributes durability"), Count > 0 &&
        Revised.Report.Durability > First.Report.Durability);
    Catalog[1].Connection->Connectors.Reset();
    const auto Disconnected = GenerateVehicle(Req, Catalog);
    TestFalse(TEXT("Removed connection capability yields no partial vehicle"), Disconnected.Design.IsSet());
    return true;
}
#endif
