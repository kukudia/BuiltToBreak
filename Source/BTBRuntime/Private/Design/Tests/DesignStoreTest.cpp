// Exercises file round trips and failure isolation through the production design store.
#include "Design/DesignStore.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

using namespace BTB::Design;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBDesignStoreTest, "BTB.Design.Store",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBDesignStoreTest::RunTest(const FString& Parameters)
{
    auto& Files = IFileManager::Get();
    const FString Dir = FPaths::ProjectSavedDir() / TEXT("DesignTests") / FGuid::NewGuid().ToString();
    if (!TestTrue(TEXT("Create isolated directory"), Files.MakeDirectory(*Dir, true)))
    {
        return false;
    }
    struct FCleanup
    {
        FString Dir;
        ~FCleanup() { IFileManager::Get().DeleteDirectory(*Dir, false, true); }
    } Cleanup{Dir};

    FDesignCatalog Catalog;
    FDesignDocument Active;
    FString Error;
    if (!TestTrue(TEXT("Load versioned catalog"), FDesignStore::LoadCatalog(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"), Catalog, Error)) ||
        !TestTrue(TEXT("Load Finch"), FDesignStore::Load(FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json"), Catalog, Active, Error)))
    {
        AddError(Error);
        return false;
    }

    TSet<FString> Types;
    int32 Turrets = 0;
    for (const FDesignPart& Part : Active.Parts)
    {
        Types.Add(Part.TypeId);
        Turrets += Part.bTurret ? 1 : 0;
    }
    TestEqual(TEXT("Finch part count"), Active.Parts.Num(), 95);
    TestEqual(TEXT("Finch type count"), Types.Num(), 15);
    TestEqual(TEXT("Finch turret count"), Turrets, 4);

    const FString Output = Dir / TEXT("Finch.design.json");
    FDesignDocument RoundTrip;
    if (!TestTrue(TEXT("Save Finch"), FDesignStore::Save(Output, Catalog, Active, Error)) ||
        !TestTrue(TEXT("Reload Finch"), FDesignStore::Load(Output, Catalog, RoundTrip, Error)) ||
        !TestEqual(TEXT("Reloaded part count"), RoundTrip.Parts.Num(), Active.Parts.Num()))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("Reloaded design ID"), RoundTrip.Id, Active.Id);
    for (int32 Index = 0; Index < Active.Parts.Num(); ++Index)
    {
        const auto& Before = Active.Parts[Index];
        const auto& After = RoundTrip.Parts[Index];
        TestTrue(TEXT("Part identity and pose survive round trip"), Before.Id.Equals(After.Id, ESearchCase::CaseSensitive) &&
            Before.TypeId == After.TypeId && Before.LocalTransform.Equals(After.LocalTransform, 0.0001));
    }

    const FString Legacy = Dir / TEXT("Legacy.design.json");
    const FString LegacyJson = TEXT(R"json({"blocks":[{"id":"Legacy_01","resourcePath":"Assets/Resources/Blocks/1x1x1.prefab","x":2,"y":3,"z":4,"posX":1,"posY":2,"posZ":3,"rotX":0,"rotY":0.7071067811865475,"rotZ":0,"rotW":0.7071067811865475,"cargo":[{"opaque":17}]}]})json");
    FDesignDocument Migrated;
    if (!TestTrue(TEXT("Write legacy input"), FFileHelper::SaveStringToFile(LegacyJson, *Legacy)) ||
        !TestTrue(TEXT("Read v0 by alias"), FDesignStore::Load(Legacy, Catalog, Migrated, Error)) ||
        !TestEqual(TEXT("Legacy part count"), Migrated.Parts.Num(), 1))
    {
        AddError(Error);
        return false;
    }
    const auto& Part = Migrated.Parts[0];
    TestEqual(TEXT("Legacy ID from filename"), Migrated.Id, FString(TEXT("Legacy")));
    TestEqual(TEXT("Legacy alias resolves GUID"), Part.TypeId, FString(TEXT("330999dca4fa22a48b04ae70b152aee1")));
    TestTrue(TEXT("Unity position maps to UE centimeters"), Part.LocalTransform.GetLocation().Equals(FVector(300, 100, 200)));
    TestTrue(TEXT("Asymmetric grid size remaps"), Part.LocalTransform.GetScale3D().Equals(FVector(4, 2, 3)));
    TestTrue(TEXT("Unity Y rotation becomes UE Z rotation"), Part.LocalTransform.GetRotation().RotateVector(FVector::ForwardVector).Equals(FVector::RightVector));
    if (!TestTrue(TEXT("Upgrade legacy file to v1"), FDesignStore::Save(Legacy, Catalog, Migrated, Error)) ||
        !TestTrue(TEXT("Read upgraded file"), FDesignStore::Load(Legacy, Catalog, Migrated, Error)))
    {
        AddError(Error);
        return false;
    }
    const auto& Cargo = Migrated.Parts[0].SourceFields->GetArrayField(TEXT("cargo"));
    TestTrue(TEXT("Opaque cargo fields survive update"), Cargo.Num() == 1 &&
        Cargo[0]->AsObject()->GetNumberField(TEXT("opaque")) == 17);

    FString Original;
    FFileHelper::LoadFileToString(Original, *Output);
    FDesignDocument Invalid = Active;
    const FString LastId = Invalid.Parts.Last().Id;
    Invalid.Parts.Last().TypeId = TEXT("unknown-part");
    TestFalse(TEXT("Reject invalid save"), FDesignStore::Save(Output, Catalog, Invalid, Error));
    FString AfterFailedSave;
    TestTrue(TEXT("Original file survives invalid save"), FFileHelper::LoadFileToString(AfterFailedSave, *Output) && Original == AfterFailedSave);

    const FString BadInput = Dir / TEXT("unknown.design.json");
    const int32 LastTypePosition = Original.Find(Active.Parts.Last().TypeId, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
    if (!TestTrue(TEXT("Locate final saved part ID"), LastTypePosition != INDEX_NONE))
    {
        return false;
    }
    FString UnknownJson = Original;
    UnknownJson.RemoveAt(LastTypePosition, Active.Parts.Last().TypeId.Len());
    UnknownJson.InsertAt(LastTypePosition, TEXT("unknown-part"));
    if (!TestTrue(TEXT("Write unknown part fixture"), FFileHelper::SaveStringToFile(UnknownJson, *BadInput)))
    {
        return false;
    }
    const FDesignPart* PreviousParts = Active.Parts.GetData();
    TestFalse(TEXT("Unknown final part rejects entire import"), FDesignStore::Load(BadInput, Catalog, Active, Error));
    TestTrue(TEXT("Error identifies part and instance"), Error.Contains(TEXT("unknown-part")) && Error.Contains(LastId));
    TestTrue(TEXT("Active snapshot remains in place"), Active.Parts.GetData() == PreviousParts && Active.Id == TEXT("finch"));

    const FString BlockedDestination = Dir / TEXT("existing-directory.design.json");
    Files.MakeDirectory(*BlockedDestination);
    TestFalse(TEXT("Saving over a directory fails"), FDesignStore::Save(BlockedDestination, Catalog, Active, Error));
    TestTrue(TEXT("Existing destination survives failed publication"), Files.DirectoryExists(*BlockedDestination));
    TArray<FString> LeftoverFiles;
    Files.FindFiles(LeftoverFiles, *(Dir / TEXT("*.tmp")), true, false);
    TestTrue(TEXT("Failed publication cleans up the temporary file"), LeftoverFiles.IsEmpty());
    return true;
}
#endif
