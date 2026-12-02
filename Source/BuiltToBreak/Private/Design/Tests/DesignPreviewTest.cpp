// Verifies that the baked Finch level reloads and rejects a bad import without losing its current parts.
#include "Design/BTBDesignPreview.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Design/DesignStore.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBDesignPreviewTest, "BTB.Design.Preview",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBDesignPreviewTest::RunTest(const FString& Parameters)
{
    using namespace BTB::Design;
    const FString Map = FPaths::ProjectContentDir() / TEXT("BTB/Maps/L_FinchPreview.umap");
    if (!TestTrue(TEXT("Open baked Finch level"), FEditorFileUtils::LoadMap(FPaths::ConvertRelativePathToFull(Map), false, false)))
    {
        return false;
    }
    UWorld* World = GEditor->GetEditorWorldContext().World();
    TActorIterator<ABTBDesignPreview> It(World);
    if (!TestTrue(TEXT("Saved preview actor exists"), static_cast<bool>(It)))
    {
        return false;
    }
    ABTBDesignPreview& Preview = **It;
    FString Error;
    FDesignCatalog Catalog;
    FDesignDocument Source;
    const FString Base = FPaths::ProjectDir();
    if (!TestTrue(TEXT("Saved source paths resolve"), FPaths::IsRelative(Preview.DesignFile.FilePath) &&
        FPaths::IsRelative(Preview.PartCatalogFile.FilePath) &&
        FDesignStore::LoadCatalog(Base / Preview.PartCatalogFile.FilePath, Catalog, Error) &&
        FDesignStore::Load(Base / Preview.DesignFile.FilePath, Catalog, Source, Error)) ||
        !TestEqual(TEXT("Finch fixture size"), Source.Parts.Num(), 95) ||
        !TestEqual(TEXT("Baked part count"), Preview.GetPartComponents().Num(), 95))
    {
        AddError(Error);
        return false;
    }

    int32 Turrets = 0;
    TSet<FName> Types;
    for (int32 Index = 0; Index < Source.Parts.Num(); ++Index)
    {
        const auto& Part = Source.Parts[Index];
        const UStaticMeshComponent* Mesh = Preview.GetPartComponents()[Index];
        if (!TestTrue(TEXT("Part is editable, attached, visible and matches its source"), IsValid(Mesh) &&
            Mesh->CreationMethod == EComponentCreationMethod::Instance && Mesh->IsRegistered() &&
            Mesh->GetAttachParent() == Preview.GetRootComponent() && Mesh->IsVisible() &&
            Mesh->GetStaticMesh() == Preview.GrayboxMesh && Mesh->ComponentHasTag(FName(*Part.Id)) &&
            Mesh->ComponentHasTag(FName(*Part.TypeId)) && Mesh->GetRelativeTransform().Equals(Part.LocalTransform, 0.001)))
        {
            AddError(Part.Id);
            return false;
        }
        Types.Add(FName(*Part.TypeId));
        Turrets += Mesh->ComponentHasTag(TEXT("DesignTurret")) ? 1 : 0;
    }
    TestEqual(TEXT("Finch part types"), Types.Num(), 15);
    TestEqual(TEXT("Finch turret markers"), Turrets, 4);

    const FString BadInput = FPaths::ProjectSavedDir() / (FGuid::NewGuid().ToString() + TEXT(".design.json"));
    FString Json;
    if (!TestTrue(TEXT("Create unknown-part input"), FFileHelper::LoadFileToString(Json, *(Base / Preview.DesignFile.FilePath)) &&
        Json.ReplaceInline(*Source.Parts.Last().TypeId, TEXT("unknown-part")) > 0 &&
        FFileHelper::SaveStringToFile(Json, *BadInput)))
    {
        return false;
    }

    const TArray<TObjectPtr<UStaticMeshComponent>> SavedParts = Preview.GetPartComponents();
    const FFilePath SavedSource = Preview.DesignFile;
    const bool bWasDirty = World->GetOutermost()->IsDirty();
    Preview.DesignFile.FilePath = FPaths::ConvertRelativePathToFull(BadInput);
    TestFalse(TEXT("Reject unknown part during preview rebuild"), Preview.TryRebuildPreview(Error));
    TestTrue(TEXT("Preview error names the unknown part"), Error.Contains(TEXT("unknown-part")));
    TestTrue(TEXT("Rejecting a file preserves the original scene parts"), Preview.GetPartComponents() == SavedParts &&
        World->GetOutermost()->IsDirty() == bWasDirty);
    for (const UStaticMeshComponent* Mesh : SavedParts)
    {
        TestTrue(TEXT("Old preview part remains registered and visible"), IsValid(Mesh) && Mesh->IsRegistered() && Mesh->IsVisible());
    }
    Preview.DesignFile = SavedSource;
    IFileManager::Get().Delete(*BadInput);
    return true;
}
#endif
