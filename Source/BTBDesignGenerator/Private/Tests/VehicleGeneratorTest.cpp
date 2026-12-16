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
    const auto First = GenerateMediumVehicle(Request, Catalog);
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
    const auto Second = GenerateMediumVehicle(Request, Reordered);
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
    const auto Modified = GenerateMediumVehicle(Request, Mutated);
    TestTrue(TEXT("Relevant catalog edit changes fingerprint"), Modified.Report.CatalogFingerprint != First.Report.CatalogFingerprint);
    TestTrue(TEXT("Mass is recomputed from changed definitions"), Modified.Design.IsSet() &&
        FMath::IsNearlyEqual(Modified.Report.MassKg, First.Report.MassKg + DeltaKg, 0.05));

    // The fixture keeps capabilities but none of the original type IDs.
    auto Reidentified = Catalog;
    for (auto& P : Reidentified) { P.Id = TEXT("M1-fixture-") + P.Id; }
    const auto ReidentifiedResult = GenerateMediumVehicle(Request, Reidentified);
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
    const auto Missing = GenerateMediumVehicle(Request, Mutated);
    TestFalse(TEXT("Missing capability never returns a partial Design"), Missing.Design.IsSet());
    TestEqual(TEXT("Missing capability is reported"), Missing.Report.Code, FString(TEXT("missing_capability")));
    const auto Invalid = GenerateMediumVehicle({42, -1}, Catalog);
    TestFalse(TEXT("Invalid request publishes nothing"), Invalid.Design.IsSet());
    TestEqual(TEXT("Invalid request status"), Invalid.Report.Code, FString(TEXT("invalid_request")));
    return true;
}
#endif
