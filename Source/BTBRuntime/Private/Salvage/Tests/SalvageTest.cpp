// Covers salvage cargo capacity/reservations/power gating, wreck conversion determinism and the atomic return
// writer that must never lose or double count a player blueprint.
#include "Salvage/Cargo.h"
#include "Salvage/CargoPersistence.h"
#include "Salvage/WreckSalvage.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Design/DesignStore.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

using namespace BTB::Salvage;

namespace
{
FString MakeSalvageDirectory()
{
    const FString Directory = FPaths::ProjectSavedDir() / TEXT("SalvageTests") / FGuid::NewGuid().ToString();
    IFileManager::Get().MakeDirectory(*Directory, true);
    return Directory;
}

bool CopyFinchDesign(const FString& Destination)
{
    FString Text;
    if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json"))))
    {
        return false;
    }
    return FFileHelper::SaveStringToFile(Text, *Destination, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSalvageCargoTest, "BTB.Salvage.Cargo",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSalvageCargoTest::RunTest(const FString& Parameters)
{
    const FSalvageSettings Settings = FSalvageSettings::FromUnityDefaults();
    FString Error;
    TestTrue(TEXT("Unity salvage defaults validate"), Settings.Validate(Error));
    TestEqual(TEXT("Coins per block"), Settings.CoinsPerBlock, 2);
    TestEqual(TEXT("Max currency packets"), Settings.MaxCurrencyPackets, 64);
    TestTrue(TEXT("Five authored special-part paths"), Settings.SpecialPartResources.Num() == 5);

    FCargoItem Coins;
    Coins.Kind = ECargoKind::Coins;
    Coins.Amount = 3;
    TestTrue(TEXT("A coin packet is valid"), Coins.IsValid());
    FCargoItem Part;
    Part.Kind = ECargoKind::SpecialPart;
    Part.Amount = 1;
    TestFalse(TEXT("A special part without a path is invalid"), Part.IsValid());
    Part.ResourcePath = TEXT("Blocks/Turret");
    TestTrue(TEXT("A special part with a path is valid"), Part.IsValid());
    TestFalse(TEXT("A zero amount is invalid"), Part.Copy(0).IsValid());

    TestEqual(TEXT("Short asset paths normalize"), NormalizeResourcePath(TEXT("Assets/Resources/Blocks/Turret.prefab")),
        FString(TEXT("Blocks/Turret")));
    TestEqual(TEXT("Resource paths normalize"), NormalizeResourcePath(TEXT("Blocks/Turret")), FString(TEXT("Blocks/Turret")));
    TestTrue(TEXT("The source list matches an asset path"), IsSpecialPartResource(Settings, TEXT("Assets/Resources/Blocks/Turret.prefab")));
    TestFalse(TEXT("Unknown paths are not special"), IsSpecialPartResource(Settings, TEXT("Blocks/2x2x2")));

    // Capacity, reservations and power gating.
    FCargoHold Hold(ECargoKind::Coins, 8);
    FCargoItem ThreeCoins = Coins;
    ThreeCoins.Amount = 3;
    TestTrue(TEXT("A coin hold accepts coins"), Hold.CanReceive(ThreeCoins));
    TestTrue(TEXT("A coin hold rejects special parts"), !Hold.CanReceive(Part));
    TestTrue(TEXT("Reservation succeeds"), Hold.Reserve(ThreeCoins, TEXT("drop-a")));
    TestTrue(TEXT("A different drop reserves a second slot"), Hold.Reserve(ThreeCoins, TEXT("drop-b")));
    TestEqual(TEXT("Two reservations occupy two slots"), Hold.GetReservedCount(), 2);

    FCargoHold Small(ECargoKind::Coins, 2);
    TestTrue(TEXT("The first slot can be reserved"), Small.Reserve(ThreeCoins, TEXT("drop-a")));
    TestTrue(TEXT("The second slot can be reserved"), Small.Reserve(ThreeCoins, TEXT("drop-b")));
    TestFalse(TEXT("A third drop cannot overbook the hold"), Small.Reserve(ThreeCoins, TEXT("drop-c")));
    TestTrue(TEXT("A reservation may be renewed by its own drop"), Small.CanReceive(ThreeCoins, TEXT("drop-a")));

    Hold.SetOperational(false);
    TestTrue(TEXT("An unpowered hold is still discoverable for reservation"), Hold.CanReceive(ThreeCoins, TEXT("drop-a")));
    TestEqual(TEXT("An unpowered hold stores nothing"), Hold.Store(ThreeCoins, TEXT("drop-a")), 0);
    Hold.SetOperational(true);
    TestEqual(TEXT("An operational hold stores the packet"), Hold.Store(ThreeCoins, TEXT("drop-a")), 3);
    TestEqual(TEXT("The stored amount is counted"), Hold.GetUsed(), 3);
    TestEqual(TEXT("The free amount follows"), Hold.GetFree(), 5);
    TestEqual(TEXT("Contents merge into one entry"), Hold.GetContents().Num(), 1);
    TestEqual(TEXT("The merged amount is visible"), Hold.GetContents()[0].Amount, 3);

    FCargoHold Full(ECargoKind::Coins, 2);
    TestEqual(TEXT("The hold clamps the packet to its capacity"), Full.Store(ThreeCoins), 2);
    TestEqual(TEXT("A full hold stores nothing"), Full.Store(ThreeCoins), 0);

    // Special parts keep one entry per unit so a lost module can be identified individually.
    FCargoHold PartHold(ECargoKind::SpecialPart, 2);
    FCargoItem Turret = Part;
    Turret.ResourcePath = TEXT("Blocks/Turret");
    TestEqual(TEXT("Two special parts fit"), PartHold.Store(Turret), 1);
    TestEqual(TEXT("A second special part fits"), PartHold.Store(Turret), 1);
    TestEqual(TEXT("A third special part is rejected"), PartHold.Store(Turret), 0);
    TestEqual(TEXT("Special parts are not stacked"), PartHold.GetContents().Num(), 2);

    // Restore filters wrong kinds and overflow, and clears the released latch.
    TArray<FCargoItem> RestoreInput;
    FCargoItem FiveCoins = Coins;
    FiveCoins.Amount = 5;
    RestoreInput.Add(FiveCoins);
    RestoreInput.Add(Part);
    FCargoHold Restored(ECargoKind::Coins, 3);
    Restored.Restore(RestoreInput);
    TestEqual(TEXT("Restore clamps to capacity and drops the wrong kind"), Restored.GetUsed(), 3);
    TestEqual(TEXT("Restored contents are one entry"), Restored.GetContents().Num(), 1);

    // Release spawns copies exactly once.
    int32 Spawned = 0;
    int32 SpawnedAmount = 0;
    Restored.ReleaseContents([&Spawned, &SpawnedAmount](const FCargoItem& Item)
    {
        ++Spawned;
        SpawnedAmount += Item.Amount;
    });
    TestEqual(TEXT("Release spawns the surviving entry"), Spawned, 1);
    TestEqual(TEXT("Release spawns every unit"), SpawnedAmount, 3);
    TestTrue(TEXT("A released hold is latched"), Restored.IsReleased());
    Restored.ReleaseContents([&Spawned](const FCargoItem&) { ++Spawned; });
    TestEqual(TEXT("A second release spawns nothing"), Spawned, 1);

    // JSON accepts Unity numeric kinds and readable names.
    TArray<TSharedPtr<FJsonValue>> Rows;
    auto UnityRow = MakeShared<FJsonObject>();
    UnityRow->SetNumberField(TEXT("kind"), 1);
    UnityRow->SetStringField(TEXT("resourcePath"), TEXT(""));
    UnityRow->SetNumberField(TEXT("amount"), 100);
    Rows.Add(MakeShared<FJsonValueObject>(UnityRow));
    FCargoItem Decoded;
    TestTrue(TEXT("Unity numeric cargo decodes"), CargoItemFromJson(UnityRow, Decoded, Error));
    TestTrue(TEXT("The numeric kind maps to coins"), Decoded.Kind == ECargoKind::Coins);
    TestEqual(TEXT("The authored amount survives"), Decoded.Amount, 100);

    auto NamedRow = MakeShared<FJsonObject>();
    NamedRow->SetStringField(TEXT("kind"), TEXT("Technology"));
    NamedRow->SetNumberField(TEXT("amount"), 65);
    TestTrue(TEXT("Named cargo decodes"), CargoItemFromJson(NamedRow, Decoded, Error));
    TestTrue(TEXT("The named kind maps to technology"), Decoded.Kind == ECargoKind::Technology);

    auto BadAmount = MakeShared<FJsonObject>();
    BadAmount->SetNumberField(TEXT("kind"), 1);
    BadAmount->SetNumberField(TEXT("amount"), 0);
    TestFalse(TEXT("Zero amounts are rejected"), CargoItemFromJson(BadAmount, Decoded, Error));

    auto SpecialWithoutPath = MakeShared<FJsonObject>();
    SpecialWithoutPath->SetNumberField(TEXT("kind"), 0);
    SpecialWithoutPath->SetNumberField(TEXT("amount"), 1);
    TestFalse(TEXT("A special part without a path is rejected"), CargoItemFromJson(SpecialWithoutPath, Decoded, Error));

    TArray<FCargoItem> Items;
    TestTrue(TEXT("A cargo array decodes"), CargoArrayFromJson(Rows, Items, Error) && Items.Num() == 1);
    const TArray<TSharedPtr<FJsonValue>> Encoded = CargoArrayToJson(Items);
    TestTrue(TEXT("The encoded array is readable"), CargoArrayFromJson(Encoded, Items, Error) && Items.Num() == 1);

    TArray<TSharedPtr<FJsonValue>> Oversized;
    for (int32 Index = 0; Index < MaximumCargoEntries + 1; ++Index)
    {
        Oversized.Add(MakeShared<FJsonValueObject>(UnityRow));
    }
    TestFalse(TEXT("Oversized cargo arrays are rejected"), CargoArrayFromJson(Oversized, Items, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSalvageWreckTest, "BTB.Salvage.Wreck",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSalvageWreckTest::RunTest(const FString& Parameters)
{
    FSalvageSettings Settings = FSalvageSettings::FromUnityDefaults();
    Settings.SpecialPartChance = 1.0f;
    Settings.CoinDropChance = 1.0f;

    FRandomStream SpecialRandom(7);
    const FWreckConversion Special = ConvertWreckBlock(Settings, TEXT("Assets/Resources/Blocks/Turret.prefab"), true,
        false, SpecialRandom);
    TestTrue(TEXT("A listed module survives as a special part"), Special.bHasDrop);
    TestTrue(TEXT("The special drop has the special kind"), Special.Drop.Kind == ECargoKind::SpecialPart);
    TestEqual(TEXT("The special drop keeps one unit"), Special.Drop.Amount, 1);
    TestEqual(TEXT("The special drop stores the short path"), Special.Drop.ResourcePath, FString(TEXT("Blocks/Turret")));

    Settings.SpecialPartChance = 0.0f;
    FRandomStream CoinRandom(11);
    const FWreckConversion Coins = ConvertWreckBlock(Settings, TEXT("Assets/Resources/Blocks/Turret.prefab"), true,
        false, CoinRandom);
    TestTrue(TEXT("A failed special roll falls back to the coin roll"), Coins.bHasDrop);
    TestTrue(TEXT("The fallback drop is coins"), Coins.Drop.Kind == ECargoKind::Coins);
    TestEqual(TEXT("The coin amount follows the settings"), Coins.Drop.Amount, 2);

    Settings.CoinDropChance = 0.0f;
    FRandomStream NoDropRandom(3);
    TestFalse(TEXT("A zero coin chance produces no packet"),
        ConvertWreckBlock(Settings, TEXT("Assets/Resources/Blocks/Turret.prefab"), true, false, NoDropRandom).bHasDrop);
    TestFalse(TEXT("A non-enemy wreck produces no packet"),
        ConvertWreckBlock(Settings, TEXT("Assets/Resources/Blocks/Turret.prefab"), false, false, NoDropRandom).bHasDrop);
    TestFalse(TEXT("An already converted module produces no second packet"),
        ConvertWreckBlock(Settings, TEXT("Assets/Resources/Blocks/Turret.prefab"), true, true, NoDropRandom).bHasDrop);

    // The world must be able to replay the same stream deterministically.
    Settings.SpecialPartChance = 0.5f;
    Settings.CoinDropChance = 0.5f;
    FRandomStream First(99);
    FRandomStream Second(99);
    const TCHAR* Paths[] = {TEXT("Blocks/Turret"), TEXT("Blocks/Rack"), TEXT("Blocks/PowerGeneratingUnit"),
        TEXT("Blocks/2x2x2")};
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const FWreckConversion A = ConvertWreckBlock(Settings, Paths[Index], true, false, First);
        const FWreckConversion B = ConvertWreckBlock(Settings, Paths[Index], true, false, Second);
        TestEqual(TEXT("Repeated streams agree on the drop flag"), A.bHasDrop, B.bHasDrop);
        if (A.bHasDrop && B.bHasDrop)
        {
            TestTrue(TEXT("Repeated streams agree on the kind"), A.Drop.Kind == B.Drop.Kind);
            TestEqual(TEXT("Repeated streams agree on the amount"), A.Drop.Amount, B.Drop.Amount);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSalvagePersistenceTest, "BTB.Salvage.Persistence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSalvagePersistenceTest::RunTest(const FString& Parameters)
{
    BTB::Design::FDesignCatalog Catalog;
    BTB::Design::FDesignDocument Design;
    FString Error;
    if (!TestTrue(TEXT("Load the part catalog"),
        BTB::Design::FDesignStore::LoadCatalog(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"), Catalog, Error)) ||
        !TestTrue(TEXT("Load Finch"),
            BTB::Design::FDesignStore::Load(FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/Finch.design.json"),
                Catalog, Design, Error)))
    {
        return false;
    }

    const FString Directory = MakeSalvageDirectory();
    const FString DesignPath = Directory / TEXT("Finch.design.json");
    if (!TestTrue(TEXT("Copy the fixture"), CopyFinchDesign(DesignPath)))
    {
        return false;
    }

    const FString PartId = Design.Parts[0].Id;
    FCargoHold Hold(ECargoKind::SpecialPart, 8);
    FCargoItem Turret;
    Turret.Kind = ECargoKind::SpecialPart;
    Turret.ResourcePath = TEXT("Blocks/Turret");
    Turret.Amount = 1;
    Hold.Store(Turret);
    Hold.Store(Turret);
    Hold.Store(Turret);

    TArray<FCargoOwnerRecord> Owners;
    Owners.Add({PartId, TEXT("player"), true, true, &Hold});

    FString Failure;
    FString Detail;
    TestTrue(TEXT("The return writes"), SaveReturnCargo(DesignPath, Catalog, true, Owners, Failure, Detail));
    TestTrue(TEXT("The failure reason is empty on success"), Failure.IsEmpty());
    TestTrue(TEXT("A backup of the previous design exists"), IFileManager::Get().FileExists(*(DesignPath + TEXT(".cargo.bak"))));
    TestTrue(TEXT("No temporary payload remains"), !IFileManager::Get().FileExists(*(DesignPath + TEXT(".cargo.tmp"))));

    BTB::Design::FDesignDocument Reloaded;
    if (!TestTrue(TEXT("Reload the returned design"),
        BTB::Design::FDesignStore::Load(DesignPath, Catalog, Reloaded, Error)))
    {
        return false;
    }

    TestEqual(TEXT("Every module survives the return"), Reloaded.Parts.Num(), Design.Parts.Num());
    const BTB::Design::FDesignPart* ReturnedPart = Reloaded.Parts.FindByPredicate(
        [&PartId](const BTB::Design::FDesignPart& Part) { return Part.Id == PartId; });
    TestTrue(TEXT("The cargo part is present"), ReturnedPart != nullptr);
    if (!ReturnedPart || !TestTrue(TEXT("The returned cargo is typed"), ReturnedPart->Cargo.IsSet()))
    {
        return false;
    }
    TestEqual(TEXT("All three special parts are stored"), ReturnedPart->Cargo->Num(), 3);

    // Simulate the build-mode reload: restore contents into a fresh hold and return again. The saved payload must
    // stay at three units, not become six.
    FCargoHold ReopenedHold(ECargoKind::SpecialPart, 8);
    ReopenedHold.Restore(ReturnedPart->Cargo.GetValue());
    TArray<FCargoOwnerRecord> SecondOwners;
    SecondOwners.Add({PartId, TEXT("player"), true, true, &ReopenedHold});
    TestTrue(TEXT("The second return writes"), SaveReturnCargo(DesignPath, Catalog, true, SecondOwners, Failure, Detail));

    BTB::Design::FDesignDocument Twice;
    if (!TestTrue(TEXT("Reload the second return"), BTB::Design::FDesignStore::Load(DesignPath, Catalog, Twice, Error)))
    {
        return false;
    }
    const BTB::Design::FDesignPart* TwicePart = Twice.Parts.FindByPredicate(
        [&PartId](const BTB::Design::FDesignPart& Part) { return Part.Id == PartId; });
    if (!TestTrue(TEXT("The twice-returned part exists"), TwicePart != nullptr && TwicePart->Cargo.IsSet()))
    {
        return false;
    }
    TestEqual(TEXT("A reload and return do not double count"), TwicePart->Cargo->Num(), 3);

    // Geometry is preserved across the cargo write.
    TestTrue(TEXT("The first transform survives"),
        Twice.Parts[0].LocalTransform.GetLocation().Equals(Design.Parts[0].LocalTransform.GetLocation(), 0.001));
    TestTrue(TEXT("The rotation survives"),
        Twice.Parts[0].LocalTransform.GetRotation().Equals(Design.Parts[0].LocalTransform.GetRotation(), 0.001));

    // A lost run clears every hold instead of persisting loot.
    FCargoHold DeathHold(ECargoKind::Coins, 4);
    FCargoItem CoinPacket;
    CoinPacket.Kind = ECargoKind::Coins;
    CoinPacket.Amount = 4;
    DeathHold.Store(CoinPacket);
    TArray<FCargoOwnerRecord> DeathOwners;
    DeathOwners.Add({Design.Parts[0].Id, TEXT("player"), true, true, &DeathHold});
    TestTrue(TEXT("A death return writes"), SaveReturnCargo(DesignPath, Catalog, false, DeathOwners, Failure, Detail));
    BTB::Design::FDesignDocument Dead;
    TestTrue(TEXT("Reload the death return"), BTB::Design::FDesignStore::Load(DesignPath, Catalog, Dead, Error));
    TestTrue(TEXT("A lost run clears cargo"), Dead.Parts[0].Cargo.IsSet() && Dead.Parts[0].Cargo->IsEmpty());

    // Missing named design: refuse and keep the session alive.
    const FString MissingPath = Directory / TEXT("Missing.design.json");
    TestFalse(TEXT("A missing design refuses the return"),
        SaveReturnCargo(MissingPath, Catalog, true, Owners, Failure, Detail));
    TestTrue(TEXT("The missing reason is actionable"), Failure.Contains(TEXT("missing")));
    TestTrue(TEXT("No file is created for a missing design"), !IFileManager::Get().FileExists(*MissingPath));

    // Damaged JSON: refuse without overwriting the source.
    const FString DamagedPath = Directory / TEXT("Damaged.design.json");
    const FString DamagedText = TEXT("{\"schemaVersion\":1,\"designId\":\"broken\",\"blocks\":[");
    TestTrue(TEXT("Write a damaged design"), FFileHelper::SaveStringToFile(DamagedText, *DamagedPath,
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
    TestFalse(TEXT("A damaged design refuses the return"),
        SaveReturnCargo(DamagedPath, Catalog, true, Owners, Failure, Detail));
    TestTrue(TEXT("The damaged reason is actionable"), Failure.Contains(TEXT("damaged")));
    FString AfterDamaged;
    TestTrue(TEXT("Read the damaged design back"), FFileHelper::LoadFileToString(AfterDamaged, *DamagedPath));
    TestEqual(TEXT("A damaged design is not overwritten"), AfterDamaged, DamagedText);

    // A directory squatting on the backup path forces the atomic publish to fail without touching the design.
    const FString BlockedPath = Directory / TEXT("Blocked.design.json");
    if (TestTrue(TEXT("Copy a design for the blocked write"), CopyFinchDesign(BlockedPath)))
    {
        FString Original;
        FFileHelper::LoadFileToString(Original, *BlockedPath);
        IFileManager::Get().MakeDirectory(*(BlockedPath + TEXT(".cargo.bak")), true);
        TestFalse(TEXT("A failed backup refuses the return"),
            SaveReturnCargo(BlockedPath, Catalog, true, Owners, Failure, Detail));
        TestTrue(TEXT("The write reason is actionable"), Failure.Contains(TEXT("written")));
        FString AfterBlocked;
        TestTrue(TEXT("Read the blocked design back"), FFileHelper::LoadFileToString(AfterBlocked, *BlockedPath));
        TestEqual(TEXT("A failed backup leaves the design untouched"), AfterBlocked, Original);
        TestTrue(TEXT("A failed backup leaves no temporary payload"),
            !IFileManager::Get().FileExists(*(BlockedPath + TEXT(".cargo.tmp"))));
    }

#if PLATFORM_WINDOWS
    // A file held with no sharing must be reported as a write failure while the session keeps its data.
    const FString LockedPath = Directory / TEXT("Locked.design.json");
    if (TestTrue(TEXT("Copy a design for the locked write"), CopyFinchDesign(LockedPath)))
    {
        FString Original;
        FFileHelper::LoadFileToString(Original, *LockedPath);
        HANDLE Handle = ::CreateFileW(*LockedPath, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (TestTrue(TEXT("Lock the design"), Handle != INVALID_HANDLE_VALUE))
        {
            TestFalse(TEXT("A locked design refuses the return"),
                SaveReturnCargo(LockedPath, Catalog, true, Owners, Failure, Detail));
            TestTrue(TEXT("The locked write reason is actionable"), Failure.Contains(TEXT("written")));
            ::CloseHandle(Handle);
            FString AfterLocked;
            TestTrue(TEXT("Read the locked design back"), FFileHelper::LoadFileToString(AfterLocked, *LockedPath));
            TestEqual(TEXT("A locked design is untouched"), AfterLocked, Original);
        }
    }
#endif

    // Capture filters by faction and cockpit exactly like CargoPersistence.CapturePlayerContents.
    FCargoContentsByPart Captured = CapturePlayerContents(Owners, true);
    TestEqual(TEXT("A surviving player hold is captured"), Captured.Num(), 1);
    TestTrue(TEXT("A lost run captures nothing"), CapturePlayerContents(Owners, false).IsEmpty());
    TArray<FCargoOwnerRecord> Enemy = Owners;
    Enemy[0].bPlayerOwned = false;
    TestTrue(TEXT("Enemy holds are not persisted"), CapturePlayerContents(Enemy, true).IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTBSalvageDesignTest, "BTB.Salvage.Design",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBTBSalvageDesignTest::RunTest(const FString& Parameters)
{
    BTB::Design::FDesignCatalog Catalog;
    BTB::Design::FDesignDocument Design;
    FString Error;
    if (!TestTrue(TEXT("Load the part catalog"),
        BTB::Design::FDesignStore::LoadCatalog(FPaths::ProjectConfigDir() / TEXT("DesignParts.json"), Catalog, Error)) ||
        !TestTrue(TEXT("Load the salvage fixture"),
            BTB::Design::FDesignStore::Load(FPaths::ProjectDir() / TEXT("Docs/Migration/Fixtures/SalvageFinch.design.json"),
                Catalog, Design, Error)))
    {
        return false;
    }

    int32 CargoHolds = 0;
    int32 CoinHolds = 0;
    int32 TechnologyHolds = 0;
    int32 BotContainers = 0;
    for (const BTB::Design::FDesignPart& Part : Design.Parts)
    {
        if (Part.ResourcePath.EndsWith(TEXT("CargoHold.prefab")))
        {
            ++CargoHolds;
        }
        else if (Part.ResourcePath.EndsWith(TEXT("CoinHold.prefab")))
        {
            ++CoinHolds;
        }
        else if (Part.ResourcePath.EndsWith(TEXT("TechnologyHold.prefab")))
        {
            ++TechnologyHolds;
        }
        else if (Part.ResourcePath.EndsWith(TEXT("CollectionBotContainer.prefab")))
        {
            ++BotContainers;
        }
        if (Part.Cargo.IsSet())
        {
            TestTrue(TEXT("Authored cargo starts empty"), Part.Cargo->IsEmpty());
        }
    }
    TestEqual(TEXT("The fixture keeps the Finch part count"), Design.Parts.Num(), 95);
    TestEqual(TEXT("Two special cargo holds"), CargoHolds, 2);
    TestEqual(TEXT("One coin hold"), CoinHolds, 1);
    TestEqual(TEXT("The Finch technology holds stay"), TechnologyHolds, 2);
    TestEqual(TEXT("One collection bot container"), BotContainers, 1);
    return true;
}
#endif
