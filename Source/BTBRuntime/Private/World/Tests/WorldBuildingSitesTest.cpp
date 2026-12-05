#include "World/WorldBuildingSites.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWorldBuildingSitesTest, "BTB.World.BuildingSites",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWorldBuildingSitesTest::RunTest(const FString& Parameters)
{
    using namespace BTB::World;
    FWorldGenerationSettings Settings;
    Settings.ChunkSize = 8;
    Settings.BuildingChance = 1.0f;
    FWorldBuildingTemplate Barn;
    Barn.FootprintCm = FBox(FVector(-200, -100, 0), FVector(400, 200, 0));
    FWorldBuildingTemplate Tower;
    Tower.FootprintCm = FBox(FVector(-200, -400, 0), FVector(200, 400, 0));
    const TArray<FWorldBuildingTemplate> Templates{Barn, Tower};
    const FWorldBuildingSites Sites(Settings, Templates);
    const FWorldBuildingSites Reopened(Settings, Templates);
    const FIntPoint Column(2, -2);
    const auto Site = Sites.Select(Column);
    const auto Same = Reopened.Select(Column);
    TestFalse(TEXT("The spawn clearance excludes buildings"), Sites.Select(FIntPoint::ZeroValue).IsSet());
    TestFalse(TEXT("Off-grid columns cannot host a building"), Sites.Select(FIntPoint(3, -2)).IsSet());
    if (!TestTrue(TEXT("The planned column has a stable site"), Site.IsSet() && Same.IsSet()))
    {
        return false;
    }
    TestEqual(TEXT("Same seed and column choose the same template"), Same->TemplateIndex, Site->TemplateIndex);
    TestTrue(TEXT("Same seed and column choose the same transform"),
        Same->BuildingToWorld.Equals(Site->BuildingToWorld));

    FWorldSession Session(Settings, Settings.Seed, {}, [&Sites](int32 X, int32 Y) { return Sites.SampleHeight(X, Y); });
    Session.LoadColumn(FIntVector(Column.X, Column.Y, 0));
    const int32 X = Column.X * Settings.ChunkSize + Settings.ChunkSize / 2;
    const int32 Y = Column.Y * Settings.ChunkSize + Settings.ChunkSize / 2;
    uint8 Material = 0;
    TestEqual(TEXT("Voxel collision surface meets the platform"), Session.FindSurface(X, Y, Material),
        Site->PlateauCell);
    TestEqual(TEXT("Distant terrain meets the same platform"), Session.SampleBaseHeightCm(X, Y),
        static_cast<float>(Site->BuildingToWorld.GetLocation().Z));

    FWorldGenerationSettings Other = Settings;
    ++Other.Seed;
    const FWorldBuildingSites OtherSites(Other, Templates);
    bool bChanged = false;
    for (int32 Index = 2; Index <= 10; Index += 2)
    {
        const auto A = Sites.Select(FIntPoint(Index, -2));
        const auto B = OtherSites.Select(FIntPoint(Index, -2));
        bChanged |= A && B && (A->TemplateIndex != B->TemplateIndex ||
            !A->BuildingToWorld.Equals(B->BuildingToWorld));
    }
    TestTrue(TEXT("Changing seed can select different poses or templates"), bChanged);
    return true;
}
#endif
