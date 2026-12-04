// Covers voxel generation/edits, streaming columns, in-session edit retention and the player guard.
#include "World/VoxelWorldData.h"
#include "World/VoxelWorldEdits.h"
#include "World/WorldStreaming.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace BTB::World;

namespace
{
FWorldGenerationSettings MakeStreamingSettings()
{
    FWorldGenerationSettings Settings;
    Settings.Seed = 14721;
    Settings.CellSizeCm = 200.0f;
    Settings.ChunkSize = 8;
    Settings.WorldHeight = 16;
    Settings.WorldRadiusInChunks = 16;
    Settings.LoadRadius = 2;
    Settings.UnloadRadius = 4;
    Settings.SpawnClearanceCm = 600.0f;
    return Settings;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBVoxelDataTest, "BTB.World.VoxelData",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBVoxelDataTest::RunTest(const FString& Parameters)
{
    FString Error;
    FVoxelWorldData World;
    TestFalse(TEXT("Too-small dimensions are rejected"), World.Generate(FIntVector(8, 16, 8), 7, Error));
    TestFalse(TEXT("Too-tall dimensions are rejected"), World.Generate(FIntVector(16, 16, 65), 7, Error));
    TestTrue(TEXT("A valid world generates"), World.Generate(FIntVector(32, 32, 32), 14721, Error));
    TestTrue(TEXT("The generated world is valid"), World.IsValid());
    TestEqual(TEXT("The cell count matches the volume"), World.GetCellCount(), 32 * 32 * 32);
    TestTrue(TEXT("Terrain has solid cells"), World.SolidCount > 0);

    FVoxelWorldData Same;
    FVoxelWorldData Other;
    TestTrue(TEXT("The same seed regenerates"), Same.Generate(FIntVector(32, 32, 32), 14721, Error));
    TestTrue(TEXT("A different seed generates"), Other.Generate(FIntVector(32, 32, 32), 99, Error));
    TestEqual(TEXT("The same seed has the same fingerprint"), World.Fingerprint(), Same.Fingerprint());
    TestTrue(TEXT("A different seed changes the fingerprint"), World.Fingerprint() != Other.Fingerprint());

    const FIntVector Cell(4, 4, 30);
    const uint8 Before = World.Get(Cell);
    const int32 SolidBefore = World.SolidCount;
    TestEqual(TEXT("The sample cell starts as air"), Before, static_cast<uint8>(0));
    TestTrue(TEXT("A material write succeeds"), World.Set(Cell, static_cast<uint8>(EVoxelMaterial::Metal)));
    TestEqual(TEXT("A material write is visible"), World.Get(Cell), static_cast<uint8>(EVoxelMaterial::Metal));
    TestEqual(TEXT("A changed solid adjusts the solid count"), World.SolidCount, SolidBefore + 1);
    TestFalse(TEXT("A no-op write is ignored"), World.Set(Cell, static_cast<uint8>(EVoxelMaterial::Metal)));
    TestFalse(TEXT("An out-of-range write is ignored"), World.Set(FIntVector(-1, 0, 0), 1));
    TestFalse(TEXT("An unknown material is rejected"), World.Set(Cell, 4));
    TestEqual(TEXT("Out-of-range reads are air"), World.Get(FIntVector(999, 999, 999)), static_cast<uint8>(0));

    World.Set(Cell, static_cast<uint8>(EVoxelMaterial::Air));
    TestTrue(TEXT("Carving air adjusts the solid count"), World.SolidCount == SolidBefore);
    World.Recount();
    TestEqual(TEXT("Recount agrees with the tracked count"), World.SolidCount, SolidBefore);
    FVoxelWorldData Empty;
    TestTrue(TEXT("An empty volume initializes"), Empty.InitializeEmpty(FIntVector(4, 4, 4), Error));
    TestTrue(TEXT("An empty volume is valid"), Empty.IsValid());
    TestEqual(TEXT("An empty volume has no solids"), Empty.SolidCount, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBVoxelEditsTest, "BTB.World.VoxelEdits",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBVoxelEditsTest::RunTest(const FString& Parameters)
{
    constexpr int32 Seed = 14721;
    const FIntVector Size(24, 24, 24);
    FString Error;
    FVoxelWorldData Current;
    TestTrue(TEXT("The edited world generates"), Current.Generate(Size, Seed, Error));

    int32 SurfaceZ = Size.Z - 1;
    while (SurfaceZ > 0 && Current.Get(FIntVector(3, 3, SurfaceZ)) == 0)
    {
        --SurfaceZ;
    }
    const FIntVector Carved(3, 3, SurfaceZ);
    const FIntVector Built(5, 5, 20);
    const uint8 CarvedBefore = Current.Get(Carved);
    TestTrue(TEXT("Carve a cell"), Current.Set(Carved, static_cast<uint8>(EVoxelMaterial::Air)));
    TestTrue(TEXT("Build a metal cell"), Current.Set(Built, static_cast<uint8>(EVoxelMaterial::Metal)));

    FVoxelWorldEdits Edits;
    TestTrue(TEXT("Capture the delta"), FVoxelWorldEdits::Capture(Current, Seed, Edits, Error));
    TestTrue(TEXT("The capture records both edits"), Edits.Edits.Num() >= 2);
    TestEqual(TEXT("The capture stores the seed"), Edits.Seed, Seed);
    TestEqual(TEXT("The capture stores the dimensions"), Edits.Dimensions, Size);
    TestEqual(TEXT("The baseline fingerprint is eight hex digits"), Edits.BaselineFingerprint.Len(), 8);

    FVoxelWorldData Restored;
    TestTrue(TEXT("Restore validates and applies"), Edits.Restore(Restored, Seed, Size, Error));
    TestEqual(TEXT("The carved cell survives"), Restored.Get(Carved), static_cast<uint8>(EVoxelMaterial::Air));
    TestEqual(TEXT("The built cell survives"), Restored.Get(Built), static_cast<uint8>(EVoxelMaterial::Metal));
    TestTrue(TEXT("The carved cell differs from the baseline"), CarvedBefore != Restored.Get(Carved));

    FVoxelWorldData Untouched;
    TestTrue(TEXT("Prepare a sentinel world"), Untouched.Generate(FIntVector(16, 16, 16), 5, Error));
    FVoxelWorldData SentinalCopy = Untouched;
    TestFalse(TEXT("A wrong seed is rejected"), Edits.Restore(SentinalCopy, Seed + 1, Size, Error));
    TestTrue(TEXT("A rejected restore does not mutate its target"), SentinalCopy.Fingerprint() == Untouched.Fingerprint());
    TestFalse(TEXT("Wrong dimensions are rejected"), Edits.Restore(SentinalCopy, Seed, FIntVector(24, 24, 25), Error));

    FVoxelWorldEdits WrongFingerprint = Edits;
    WrongFingerprint.BaselineFingerprint = TEXT("00000000");
    TestFalse(TEXT("A generator fingerprint mismatch is rejected"),
        WrongFingerprint.Restore(SentinalCopy, Seed, Size, Error));

    FVoxelWorldEdits Duplicate = Edits;
    const FVoxelCellEdit DuplicateElement = Duplicate.Edits[0];
    Duplicate.Edits.Add(DuplicateElement);
    TestFalse(TEXT("Duplicate cells are rejected"), Duplicate.Restore(SentinalCopy, Seed, Size, Error));

    FVoxelWorldEdits BadMaterial = Edits;
    BadMaterial.Edits[0].Material = 9;
    TestFalse(TEXT("Unknown materials are rejected"), BadMaterial.Restore(SentinalCopy, Seed, Size, Error));

    FVoxelWorldEdits Outside = Edits;
    Outside.Edits.Add({FIntVector(-1, 0, 0), 1});
    TestFalse(TEXT("Out-of-bounds edits are rejected"), Outside.Restore(SentinalCopy, Seed, Size, Error));

    FVoxelWorldEdits WrongVersion = Edits;
    WrongVersion.Version = 2;
    TestFalse(TEXT("An unknown edit version is rejected"), WrongVersion.Restore(SentinalCopy, Seed, Size, Error));

    FVoxelWorldData Clean;
    TestTrue(TEXT("A clean world generates"), Clean.Generate(Size, Seed, Error));
    FVoxelWorldEdits EmptyEdits;
    TestTrue(TEXT("A clean world captures an empty delta"), FVoxelWorldEdits::Capture(Clean, Seed, EmptyEdits, Error));
    TestTrue(TEXT("The clean delta is empty"), EmptyEdits.Edits.IsEmpty());
    TestTrue(TEXT("An empty delta restores"), EmptyEdits.Restore(SentinalCopy, Seed, Size, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBWorldStreamingTest, "BTB.World.Streaming",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBWorldStreamingTest::RunTest(const FString& Parameters)
{
    FWorldGenerationSettings Settings = MakeStreamingSettings();
    FString Error;
    TestTrue(TEXT("Streaming settings validate"), Settings.Validate(Error));

    FWorldGenerationSettings Bad = Settings;
    Bad.UnloadRadius = Bad.LoadRadius - 1;
    TestFalse(TEXT("An unload radius below the load radius is rejected"), Bad.Validate(Error));

    FWorldSession Session(Settings, Settings.Seed);
    TestTrue(TEXT("The center column is in bounds"), Session.IsColumnInBounds(FIntVector(0, 0, 0)));
    TestTrue(TEXT("A far column is out of bounds"),
        !Session.IsColumnInBounds(FIntVector(Settings.WorldRadiusInChunks + 1, 0, 0)));
    // UE axes: X and Y are horizontal, so world-to-column keeps the same two axes.
    TestTrue(TEXT("World X maps to column X and world Y to column Y"),
        Session.WorldToColumn(FVector(Settings.GetColumnSpanCm() * 1.5f, -Settings.GetColumnSpanCm() * 0.5f, 900.0f)) ==
            FIntVector(1, -1, 0));

    FRegionStreaming Streaming(Session, Settings);
    double Now = 0.0;
    for (int32 Step = 0; Step < 200 && Streaming.LoadNext(FIntVector(0, 0, 0), Now).bLoadedWork; ++Step)
    {
        Now += 0.01;
    }
    const int32 ExpectedColumns = (Settings.LoadRadius * 2 + 1) * (Settings.LoadRadius * 2 + 1);
    TestEqual(TEXT("The ring loads every column in the radius"), Session.GetLoadedColumnCount(), ExpectedColumns);
    TestTrue(TEXT("The nearest column is loaded"), Session.HasColumn(FIntVector(0, 0, 0)));
    TestTrue(TEXT("A ring edge is loaded"), Session.HasColumn(FIntVector(Settings.LoadRadius, 0, 0)));
    TestFalse(TEXT("The ring outside the radius is not loaded"),
        Session.HasColumn(FIntVector(Settings.LoadRadius + 1, 0, 0)));

    // In-session edit retention: modify, unload, reload, verify.
    const FIntVector WorldCell(1, 1, 10);
    const uint8 Before = Session.GetCell(WorldCell);
    TestTrue(TEXT("A terrain edit succeeds"), Session.SetCell(WorldCell, static_cast<uint8>(EVoxelMaterial::Metal)));
    TestEqual(TEXT("The edit is visible"), Session.GetCell(WorldCell), static_cast<uint8>(EVoxelMaterial::Metal));
    const int32 GeneratedBefore = Session.GetGeneratedColumnCount();
    const int32 CenterGeneration = Session.GetColumnGenerationSerial(FIntVector(0, 0, 0));
    TestTrue(TEXT("A generated column has a serial"), CenterGeneration > 0);
    TestTrue(TEXT("The center column unloads"), Session.UnloadColumn(FIntVector(0, 0, 0)));
    TestFalse(TEXT("The unloaded column is not present"), Session.HasColumn(FIntVector(0, 0, 0)));
    TestEqual(TEXT("The edited cell is retained while unloaded"), Session.GetCell(WorldCell),
        static_cast<uint8>(EVoxelMaterial::Metal));
    TestTrue(TEXT("The center column reloads"), Session.LoadColumn(FIntVector(0, 0, 0)));
    TestEqual(TEXT("The edit survives the reload"), Session.GetCell(WorldCell),
        static_cast<uint8>(EVoxelMaterial::Metal));
    TestEqual(TEXT("Reloading does not regenerate the column"), Session.GetGeneratedColumnCount(), GeneratedBefore);
    TestEqual(TEXT("Reloading keeps the one-time generation serial"),
        Session.GetColumnGenerationSerial(FIntVector(0, 0, 0)), CenterGeneration);

    // Moving the focus retires distant columns but keeps their data for the return trip.
    const FIntVector FarFocus(10, 0, 0);
    FStreamingStep Step;
    bool bSawRetire = false;
    for (int32 Attempt = 0; Attempt < 400; ++Attempt)
    {
        Step = Streaming.LoadNext(FarFocus, Now);
        Now += 0.01;
        bSawRetire |= Step.bRetiredWork;
        if (!Step.bLoadedWork && !Step.bRetiredWork)
        {
            break;
        }
    }
    TestTrue(TEXT("Distant columns retire"), bSawRetire);
    TestFalse(TEXT("The old center retired"), Session.HasColumn(FIntVector(0, 0, 0)));
    TestEqual(TEXT("The retired column's edit is still retained"), Session.GetCell(WorldCell),
        static_cast<uint8>(EVoxelMaterial::Metal));

    // Return to the origin: the same generated data comes back without duplicate generation.
    Streaming.Reset();
    const int32 GeneratedAtReturn = Session.GetGeneratedColumnCount();
    for (int32 Attempt = 0; Attempt < 400; ++Attempt)
    {
        Step = Streaming.LoadNext(FIntVector(0, 0, 0), Now);
        Now += 0.01;
        if (!Step.bLoadedWork && !Step.bRetiredWork && Session.HasColumn(FIntVector(0, 0, 0)))
        {
            break;
        }
    }
    TestTrue(TEXT("The origin reloads on return"), Session.HasColumn(FIntVector(0, 0, 0)));
    TestEqual(TEXT("The return does not duplicate generated columns"), Session.GetGeneratedColumnCount(), GeneratedAtReturn);
    TestEqual(TEXT("The in-session edit survives the round trip"), Session.GetCell(WorldCell),
        static_cast<uint8>(EVoxelMaterial::Metal));

    // The spawn pose sits above the generated surface at the origin.
    const FVector Spawn = Session.GetSpawnPositionCm();
    TestTrue(TEXT("Spawn X is zero"), FMath::IsNearlyZero(Spawn.X));
    TestTrue(TEXT("Spawn is above ground"), Spawn.Z > Settings.CellSizeCm * 2.0f);
    TestTrue(TEXT("Spawn is inside the world bounds"), Session.GetWorldBoundsCm().IsInsideOrOn(Spawn));
    return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBVoxelBlastTest, "BTB.World.VoxelBlast",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBVoxelBlastTest::RunTest(const FString& Parameters)
{
    const FWorldGenerationSettings Settings = MakeStreamingSettings();
    FWorldSession Session(Settings, Settings.Seed);
    const auto SetMaterial = [&Session](FIntVector Cell, EVoxelMaterial Material)
    {
        return Session.SetCell(Cell, static_cast<uint8>(Material));
    };
    const FIntVector Metal(0, 0, 15);
    const FIntVector Rock(1, 0, 15);
    const FIntVector Soil(-1, 0, 15);
    const FIntVector Outside(0, 2, 15);
    TestTrue(TEXT("Arrange materials across a column seam"),
        SetMaterial(Metal, EVoxelMaterial::Metal) && SetMaterial(Rock, EVoxelMaterial::Rock) &&
        SetMaterial(Soil, EVoxelMaterial::Soil) && SetMaterial(Outside, EVoxelMaterial::Soil));
    const FVector Origin = (FVector(Metal) + FVector(0.5)) * Settings.CellSizeCm;
    // Adjacent centres sit on the radius and receive the minimum falloff.
    TestEqual(TEXT("The first pulse leaves all cells in place"), Session.DamageSphere(Origin, 200.0, 70.0).Num(), 0);
    const auto Removed = Session.DamageSphere(Origin, 200.0, 70.0);
    TestTrue(TEXT("The second pulse removes centre metal and the soil on the boundary"),
        Removed.Num() == 2 && Removed.Contains(Metal) && Removed.Contains(Soil));
    TestEqual(TEXT("Boundary rock keeps its higher hardness"), Session.GetCell(Rock), static_cast<uint8>(EVoxelMaterial::Rock));
    TestEqual(TEXT("Outside soil is unaffected"), Session.GetCell(Outside), static_cast<uint8>(EVoxelMaterial::Soil));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBStreamingGuardTest, "BTB.World.StreamingGuard",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBStreamingGuardTest::RunTest(const FString& Parameters)
{
    FWorldGenerationSettings Settings = MakeStreamingSettings();
    Settings.WorldRadiusInChunks = 64;
    Settings.LoadRadius = 6;
    Settings.UnloadRadius = 8;
    FPlayerStreamingGuard Guard(Settings);
    const FVector Extents(200.0f, 100.0f, 200.0f);

    int32 Calls = 0;
    float Readiness = 1.0f;
    auto Area = [&Calls, &Readiness](const FBox& Bounds)
    {
        ++Calls;
        return Readiness;
    };

    const FVector Start(1000.0f, 50.0f, 1000.0f);
    FStreamingGuardOutput Output = Guard.Tick(Start, FVector(500.0f, 0.0f, 0.0f), Extents, 0.016f, Area);
    TestFalse(TEXT("A ready area does not hold the player"), Output.bHold);
    TestTrue(TEXT("A ready player keeps its position"), Output.Position.Equals(Start, 0.001));
    TestTrue(TEXT("The readiness callback runs"), Calls == 1);
    TestTrue(TEXT("The focus leads the player"), Output.Focus.X > Start.X);
    TestFalse(TEXT("A ready guard is not waiting"), Guard.IsWaiting());

    Readiness = 0.4f;
    Output = Guard.Tick(Start, FVector(500.0f, 0.0f, 0.0f), Extents, 0.016f, Area);
    TestTrue(TEXT("An unready area holds the player"), Output.bHold);
    TestTrue(TEXT("A hold reports partial progress"), FMath::IsNearlyEqual(Output.Progress, 0.4f));
    TestTrue(TEXT("The guard remembers the hold"), Guard.IsWaiting());

    Readiness = 1.0f;
    const FVector Moved = Start + FVector(1000.0f, 0.0f, 0.0f);
    Output = Guard.Tick(Moved, FVector(500.0f, 0.0f, 0.0f), Extents, 0.016f, Area);
    TestFalse(TEXT("A ready area releases the hold"), Output.bHold);
    TestTrue(TEXT("A release teleports to the held target"), Output.bTeleport);
    TestTrue(TEXT("The held target is the pose at the hold"), Output.Position.Equals(Start, 0.001));
    TestTrue(TEXT("The captured velocity is restored"), Output.Velocity.Equals(FVector(500.0f, 0.0f, 0.0f), 0.01));
    TestFalse(TEXT("The released guard is no longer waiting"), Guard.IsWaiting());

    // Boundaries and extreme speed.
    const FVector Huge(1.0e9f, 0.0f, 1.0e9f);
    Output = Guard.Tick(Huge, FVector(1.0e9f, 0.0f, 0.0f), Extents, 0.016f, Area);
    TestTrue(TEXT("An extreme position is clamped inside the world"), Output.Position.X < 1.0e9f &&
        Output.Position.X < Settings.WorldRadiusInChunks * Settings.GetColumnSpanCm());
    TestTrue(TEXT("An extreme velocity is clamped to one load window"),
        Output.Velocity.Size() <= (Settings.GetColumnSpanCm() * (Settings.LoadRadius * 2 - 1)) / 0.016f + 1.0f);

    // Cancel during a hold restores the captured pose and velocity.
    FPlayerStreamingGuard Cancelled(Settings);
    Readiness = 0.0f;
    Guard.Tick(Start, FVector(10.0f, 0.0f, 0.0f), Extents, 0.016f, Area);
    Readiness = 0.0f;
    Cancelled.Tick(Start, FVector(250.0f, 0.0f, 0.0f), Extents, 0.016f, Area);
    TestTrue(TEXT("The cancel fixture holds"), Cancelled.IsWaiting());
    Cancelled.Release();
    TestFalse(TEXT("Cancel drops the waiting state"), Cancelled.IsWaiting());
    TestTrue(TEXT("Cancel retains the held target for the caller"), Cancelled.GetHeldTarget().Equals(Start, 0.001));
    TestTrue(TEXT("Cancel retains the held velocity for the caller"),
        Cancelled.GetHeldVelocity().Equals(FVector(250.0f, 0.0f, 0.0f), 0.01));
    return true;
}
#endif
