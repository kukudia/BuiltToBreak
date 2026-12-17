// V4 design bar for bundled examples: firepower, vertical scale, hangars and structure dominance.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Design/DesignStore.h"
#include "Design/Parts/PartCatalog.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Power/PowerTypes.h"

namespace
{
struct FDemoDesignStats
{
    int32 Blocks = 0;
    int32 Turrets = 0;
    int32 RepairBots = 0;
    int32 CollectionBots = 0;
    int32 Generators = 0;
    int32 Relays = 0;
    int32 CargoHolds = 0;
    int32 CoinHolds = 0;
    int32 TechHolds = 0;
    int32 Hangars = 0;
    int32 Cores = 0;
    int32 OversizeParts = 0;
    double MaxOtherSideM = 0.0;
    double HeightCm = 0.0;
    double HangarVolume = 0.0;
    double OtherVolume = 0.0;
    double HangarFootprintCm2 = 0.0;
    TArray<double> HangarHeightsCm;
    TArray<double> HangarWidthsCm;
    TArray<double> HangarDepthsCm;
    TArray<bool> HangarRoofEntrances;
    FVector CoreLocation = FVector::ZeroVector;
    TArray<FBox> OtherBoxes;
};

bool CollectDemoStats(const BTB::Design::FDesignDocument& Design, const BTB::Design::FDesignCatalog& Catalog,
    FDemoDesignStats& Out)
{
    for (const auto& Part : Design.Parts)
    {
        const auto* Definition = Catalog.FindByPredicate([&Part](const auto& Entry) { return Entry.Id == Part.TypeId; });
        if (!Definition)
        {
            return false;
        }
        ++Out.Blocks;
        const FVector Scale = Part.LocalTransform.GetScale3D();
        const double Volume = Scale.X * Scale.Y * Scale.Z;
        const double TopCm = Part.LocalTransform.GetLocation().Z + Scale.Z * 50.0;
        Out.HeightCm = FMath::Max(Out.HeightCm, TopCm);
        if (Definition->bHangar)
        {
            ++Out.Hangars;
            Out.HangarVolume += Volume;
            // LocalTransform scales are in metres (50 cm grid cells); keep the stored dims in cm.
            Out.HangarHeightsCm.Add(Scale.Z * 100.0);
            Out.HangarWidthsCm.Add(Scale.Y * 100.0);
            Out.HangarDepthsCm.Add(Scale.X * 100.0);
            Out.HangarRoofEntrances.Add(Part.HangarEntrance.Get(BTB::Siege::EHangarEntrance::Front) ==
                BTB::Siege::EHangarEntrance::Roof);
            Out.HangarFootprintCm2 += Scale.X * Scale.Y * 10000.0;
        }
        else
        {
            Out.OtherVolume += Volume;
            Out.OtherBoxes.Add(FBox(-FVector(Scale.X, Scale.Y, Scale.Z) * 50.0,
                FVector(Scale.X, Scale.Y, Scale.Z) * 50.0).TransformBy(Part.LocalTransform));
            // V5: example modules only use parts with every side below 3 m (the standard
            // 1x1x1 / 2x1x1 / 2x2x1 / 2x2x2 definition bricks and 1-2 m functional modules).
            Out.MaxOtherSideM = FMath::Max(Out.MaxOtherSideM, FMath::Max3(Scale.X, Scale.Y, Scale.Z));
            if (Scale.X >= 2.5 || Scale.Y >= 2.5 || Scale.Z >= 2.5)
            {
                ++Out.OversizeParts;
            }
        }
        if (Definition->bTurret)
        {
            ++Out.Turrets;
        }
        if (Definition->bBaseCore)
        {
            ++Out.Cores;
            Out.CoreLocation = Part.LocalTransform.GetLocation();
        }
        if (Part.ResourcePath.EndsWith(TEXT("/RepairBotContianer.prefab")))
        {
            ++Out.RepairBots;
        }
        else if (Part.ResourcePath.EndsWith(TEXT("/CollectionBotContainer.prefab")))
        {
            ++Out.CollectionBots;
        }
        else if (Part.ResourcePath.EndsWith(TEXT("/CargoHold.prefab")))
        {
            ++Out.CargoHolds;
        }
        else if (Part.ResourcePath.EndsWith(TEXT("/CoinHold.prefab")))
        {
            ++Out.CoinHolds;
        }
        else if (Part.ResourcePath.EndsWith(TEXT("/TechnologyHold.prefab")))
        {
            ++Out.TechHolds;
        }
        if (Definition->Power.IsSet())
        {
            if (Definition->Power->Role == BTB::Power::EPowerRole::Generator)
            {
                ++Out.Generators;
            }
            else if (Definition->Power->Role == BTB::Power::EPowerRole::Relay)
            {
                ++Out.Relays;
            }
        }
    }
    return true;
}

int32 HangarShellTiles(double DepthM, double WidthM, double HeightM, bool bRoof)
{
    const int32 W = FMath::RoundToInt(WidthM);
    const int32 H = FMath::RoundToInt(HeightM);
    const int32 D = FMath::RoundToInt(DepthM);
    if (bRoof)
    {
        return W * H / 2 + (D - 2) * H / 2 + (W - 2) * (D - 2) / 4;
    }
    return W * D / 2 + (H - 2) * D / 2 + (W - 2) * (H - 2) / 4;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBDemoDesignRequirementsTest, "BTB.Editor.DemoDesignRequirements",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBDemoDesignRequirementsTest::RunTest(const FString& Parameters)
{
    BTB::Design::FDesignCatalog Catalog;
    FString Error;
    if (!TestTrue(TEXT("Load the production part catalog"), BTB::Design::LoadPartCatalog(Catalog, Error)))
    {
        AddError(Error);
        return false;
    }
    const FString DemoRoot = FPaths::ProjectContentDir() / TEXT("Demo");

    // --- Buildings: at least 6x the old 7-8 Turrets / 7 Repair / 7 Collection, with vertical scale.
    TArray<FString> BuildingFiles;
    IFileManager::Get().FindFiles(BuildingFiles, *(DemoRoot / TEXT("Buildings") / TEXT("*.json")), true, false);
    TestEqual(TEXT("Six Building examples are bundled"), BuildingFiles.Num(), 6);
    for (const FString& File : BuildingFiles)
    {
        BTB::Design::FDesignDocument Design;
        if (!TestTrue(File + TEXT(" loads"), BTB::Design::FDesignStore::Load(DemoRoot / TEXT("Buildings") / File, Catalog,
            Design, Error)))
        {
            AddError(Error);
            continue;
        }
        FDemoDesignStats Stats;
        TestTrue(File + TEXT(" uses catalog parts"), CollectDemoStats(Design, Catalog, Stats));
        AddInfo(FString::Printf(TEXT("%s: blocks=%d height=%.0fm turrets=%d repair=%d collection=%d "
            "generators=%d relays=%d holds=%d/%d/%d"), *File, Stats.Blocks, Stats.HeightCm / 100.0, Stats.Turrets,
            Stats.RepairBots, Stats.CollectionBots, Stats.Generators, Stats.Relays, Stats.CargoHolds,
            Stats.CoinHolds, Stats.TechHolds));
        TestTrue(File + TEXT(" keeps at least 48 turrets (6x the old 7-8)"), Stats.Turrets >= 48);
        TestTrue(File + TEXT(" keeps at least 42 repair bots (6x)"), Stats.RepairBots >= 42);
        TestTrue(File + TEXT(" keeps at least 42 collection bots (6x)"), Stats.CollectionBots >= 42);
        TestTrue(File + TEXT(" has full power generation"), Stats.Generators >= 6 && Stats.Relays >= 8);
        TestTrue(File + TEXT(" keeps cargo, coin and technology holds"), Stats.CargoHolds >= 1 && Stats.CoinHolds >= 1 &&
            Stats.TechHolds >= 1);
        TestTrue(File + TEXT(" is a real multi-storey structure (height >= 26 m)"), Stats.HeightCm >= 2600.0);
        TestTrue(File + TEXT(" is a redesigned layout, not the old 200-350 block template"), Stats.Blocks >= 800);
        TestTrue(File + TEXT(" uses only definition parts with every side below 3 m"), Stats.OversizeParts == 0 &&
            Stats.MaxOtherSideM <= 2.0 + 1e-4);
        TestEqual(File + TEXT(" is not a base or vehicle"), Stats.Hangars + Stats.Cores, 0);
    }

    // --- Bases: 6x Turrets/Bots, taller/wider hangars, non-hangar structures dominate, 2/4/6 bays.
    struct FBaseExpectation
    {
        const TCHAR* File;
        int32 Hangars;
        double MinHeightCm;
        double MinHeavyHangarHeightCm;
    };
    const FBaseExpectation Expectations[] = {
        {TEXT("Harbor.json"), 2, 4200.0, 1800.0},
        {TEXT("Citadel.json"), 4, 4800.0, 1800.0},
        {TEXT("Crown.json"), 6, 5400.0, 1800.0}
    };
    for (const FBaseExpectation& Expected : Expectations)
    {
        const FString Path = DemoRoot / TEXT("Bases") / Expected.File;
        BTB::Design::FDesignDocument Design;
        if (!TestTrue(FString(Expected.File) + TEXT(" loads"), BTB::Design::FDesignStore::Load(Path, Catalog, Design, Error)))
        {
            AddError(Error);
            continue;
        }
        FDemoDesignStats Stats;
        TestTrue(FString(Expected.File) + TEXT(" uses catalog parts"), CollectDemoStats(Design, Catalog, Stats));
        const double HangarShare = Stats.HangarVolume + Stats.OtherVolume > 0.0
            ? 100.0 * Stats.HangarVolume / (Stats.HangarVolume + Stats.OtherVolume) : 100.0;
        int32 ShellTiles = 0;
        for (int32 Index = 0; Index < Stats.Hangars; ++Index)
        {
            ShellTiles += HangarShellTiles(Stats.HangarDepthsCm[Index] / 100.0, Stats.HangarWidthsCm[Index] / 100.0,
                Stats.HangarHeightsCm[Index] / 100.0, Stats.HangarRoofEntrances[Index]);
        }
        AddInfo(FString::Printf(TEXT("%s: blocks=%d runtime=%d height=%.0fm turrets=%d repair=%d collection=%d "
            "generators=%d relays=%d hangars=%d hangar_vol=%.0f other_vol=%.0f other_share=%.1f%%"), Expected.File,
            Stats.Blocks, Stats.Blocks - Stats.Hangars + ShellTiles, Stats.HeightCm / 100.0, Stats.Turrets,
            Stats.RepairBots, Stats.CollectionBots, Stats.Generators, Stats.Relays, Stats.Hangars,
            Stats.HangarVolume, Stats.OtherVolume, 100.0 - HangarShare));
        TestTrue(FString(Expected.File) + TEXT(" has exactly one BaseCore"), Stats.Cores == 1);
        TestTrue(FString(Expected.File) + TEXT(" keeps at least 192 turrets (6x the old 32)"), Stats.Turrets >= 192);
        TestTrue(FString(Expected.File) + TEXT(" keeps at least 168 repair bots (6x the old 28)"), Stats.RepairBots >= 168);
        TestTrue(FString(Expected.File) + TEXT(" keeps at least 168 collection bots (6x the old 28)"),
            Stats.CollectionBots >= 168);
        TestTrue(FString(Expected.File) + TEXT(" powers every load"), Stats.Generators >= 22 && Stats.Relays >= 20);
        TestTrue(FString(Expected.File) + TEXT(" keeps storage holds"), Stats.CargoHolds >= 4 && Stats.CoinHolds >= 4 &&
            Stats.TechHolds >= 4);
        TestEqual(FString(Expected.File) + TEXT(" keeps its advertised bay count"), Stats.Hangars, Expected.Hangars);
        TestTrue(FString(Expected.File) + TEXT(" raises the base skyline"), Stats.HeightCm >= Expected.MinHeightCm);
        TestTrue(FString(Expected.File) + TEXT(" keeps every hangar at least 14 m tall"), Stats.HangarHeightsCm.Num() ==
            Expected.Hangars && !Stats.HangarHeightsCm.ContainsByPredicate([](double Height) { return Height < 1400.0; }));
        TestTrue(FString(Expected.File) + TEXT(" has a heavy hangar at least 18 m tall"), Stats.HangarHeightsCm.ContainsByPredicate(
            [&Expected](double Height) { return Height >= Expected.MinHeavyHangarHeightCm; }));
        TestTrue(FString(Expected.File) + TEXT(" widens and deepens its hangars beyond 22x30 m"),
            Stats.HangarWidthsCm.Num() == Expected.Hangars && !Stats.HangarWidthsCm.ContainsByPredicate(
                [](double Width) { return Width < 2600.0; }) && !Stats.HangarDepthsCm.ContainsByPredicate(
                [](double Depth) { return Depth < 3400.0; }));
        // Other structures must occupy more volume and ground area than the hangars.
        TestTrue(FString(Expected.File) + TEXT(" gives non-hangar structures the larger share (>= 55% volume)"),
            Stats.OtherVolume * 100.0 >= 55.0 * (Stats.OtherVolume + Stats.HangarVolume));
        if (Design.Foundation.IsSet())
        {
            const double FoundationArea = Design.Foundation->WidthM * Design.Foundation->LengthM * 10000.0;
            TestTrue(FString(Expected.File) + TEXT(" keeps hangars below half the foundation footprint"),
                FoundationArea > 0.0 && Stats.HangarFootprintCm2 < FoundationArea * 0.45);
        }
        TestTrue(FString(Expected.File) + TEXT(" uses only definition parts with every side below 3 m"),
            Stats.OversizeParts == 0 && Stats.MaxOtherSideM <= 2.0 + 1e-4);
        // V5: replacing the large Armor*/Structure_* plates with 1-2 m bricks multiplies the
        // module count (14.5 m3 minimum per 2x2x2 brick); keep the raised deployed-module ceiling.
        TestTrue(FString(Expected.File) + TEXT(" stays within the V5 small-brick module budget (<= 35000 with shells)"),
            Stats.Blocks - Stats.Hangars + ShellTiles <= 35000);
        // The core needs a real roof/cover module above it for the vertical entry trace.
        const FVector Core = Stats.CoreLocation;
        const bool bCovered = Stats.OtherBoxes.ContainsByPredicate([&Core](const FBox& Box)
        {
            return Box.Min.Z > Core.Z + 100.0 && Box.Max.Z < Core.Z + 5000.0 &&
                Box.Min.X < Core.X && Box.Max.X > Core.X && Box.Min.Y < Core.Y && Box.Max.Y > Core.Y;
        });
        TestTrue(FString(Expected.File) + TEXT(" covers the core with a real module"), bCovered);
    }
    return true;
}
#endif
