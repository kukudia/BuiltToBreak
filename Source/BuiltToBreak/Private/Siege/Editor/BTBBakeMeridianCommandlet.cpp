// Bakes the Unity Meridian Airworks layout into independently editable UE level actors.
#include "Siege/Editor/BTBBakeMeridianCommandlet.h"

#if WITH_EDITOR
#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Siege/Editor/MeridianEnvironment.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Siege/BTBSiegeGameMode.h"
#include "Siege/BTBSiegeStage.h"
#include "Siege/Hangars/BTBSiegeHangar.h"

namespace
{
constexpr TCHAR MeridianLayout[] = TEXT("Docs/Migration/Fixtures/MeridianAirworks.layout.json");

AStaticMeshActor* PlaceBlock(UWorld& World, UStaticMesh& Mesh, const FVector& Location,
    const FQuat& Rotation, const FVector& DimensionsM, const FString& Label)
{
    AStaticMeshActor* Actor = World.SpawnActor<AStaticMeshActor>(Location, Rotation.Rotator());
    Actor->SetActorLabel(Label);
    Actor->GetStaticMeshComponent()->SetStaticMesh(&Mesh);
    Actor->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
    Actor->SetActorScale3D(DimensionsM);
    return Actor;
}
}
#endif

UBTBBakeMeridianCommandlet::UBTBBakeMeridianCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBTBBakeMeridianCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    if (FParse::Param(*Params, TEXT("BakeRoofMaterial")))
    {
        return BTB::Editor::BakeMeridianRoofMaterial() ? 0 : 1;
    }
    FString MapPath = TEXT("/Game/BTB/Maps/L_MeridianSiege");
    FParse::Value(*Params, TEXT("Map="), MapPath);
    if (!FPackageName::IsValidLongPackageName(MapPath))
    {
        UE_LOG(LogTemp, Error, TEXT("Invalid map package: %s"), *MapPath);
        return 1;
    }
    if (FParse::Param(*Params, TEXT("UpdateBaseDesign")))
    {
        UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(MapPath);
        if (!World)
        {
            return 1;
        }
        TActorIterator<ABTBSiegeStage> Stage(World);
        if (!Stage)
        {
            UE_LOG(LogTemp, Error, TEXT("Map has no siege stage: %s"), *MapPath);
            return 1;
        }
        Stage->Modify();
        Stage->BaseDesignFile.FilePath = MeridianLayout;
        return UEditorLoadingAndSavingUtils::SaveMap(World, MapPath) ? 0 : 1;
    }
    if (FParse::Param(*Params, TEXT("UpdateFinishes")))
    {
        UWorld* ExistingWorld = UEditorLoadingAndSavingUtils::LoadMap(MapPath);
        if (!ExistingWorld || !static_cast<bool>(TActorIterator<ABTBSiegeStage>(ExistingWorld)))
        {
            UE_LOG(LogTemp, Error, TEXT("Open an existing Meridian siege map: %s"), *MapPath);
            return 1;
        }
        const int32 Changed = BTB::Editor::ApplyMeridianFinishes(*ExistingWorld);
        UE_LOG(LogTemp, Display, TEXT("BTBBakeMeridian: %d finish slots changed."), Changed);
        return Changed < 0 || (Changed > 0 && !UEditorLoadingAndSavingUtils::SaveMap(ExistingWorld, MapPath)) ? 1 : 0;
    }
    if (FParse::Param(*Params, TEXT("UpdateEnvironment")))
    {
        UWorld* ExistingWorld = UEditorLoadingAndSavingUtils::LoadMap(MapPath);
        if (!ExistingWorld || !static_cast<bool>(TActorIterator<ABTBSiegeStage>(ExistingWorld)))
        {
            UE_LOG(LogTemp, Error, TEXT("Open an existing Meridian siege map: %s"), *MapPath);
            return 1;
        }
        // Remove the stock lights placed by the original gray-box bake.
        for (TActorIterator<ADirectionalLight> Sun(ExistingWorld); Sun; ++Sun)
        {
            if (Sun->Tags.IsEmpty() && Sun->GetActorLabel().StartsWith(TEXT("DirectionalLight")) &&
                Sun->GetActorLocation().IsNearlyZero())
            {
                ExistingWorld->EditorDestroyActor(*Sun, true);
                break;
            }
        }
        for (TActorIterator<ASkyLight> Sky(ExistingWorld); Sky; ++Sky)
        {
            if (Sky->Tags.IsEmpty() && Sky->GetActorLabel().StartsWith(TEXT("SkyLight")) &&
                Sky->GetActorLocation().IsNearlyZero())
            {
                ExistingWorld->EditorDestroyActor(*Sky, true);
                break;
            }
        }
        BTB::Editor::ApplyMeridianEnvironment(*ExistingWorld);
        return UEditorLoadingAndSavingUtils::SaveMap(ExistingWorld, MapPath) ? 0 : 1;
    }
    if (FPackageName::DoesPackageExist(MapPath))
    {
        UE_LOG(LogTemp, Error, TEXT("Choose an unused map package: %s"), *MapPath);
        return 1;
    }

    FString Json;
    FString InputPath = FPaths::ProjectDir() / MeridianLayout;
    FParse::Value(*Params, TEXT("Source="), InputPath);
    TSharedPtr<FJsonObject> Layout;
    if (!FFileHelper::LoadFileToString(Json, *InputPath) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Layout) || !Layout.IsValid())
    {
        UE_LOG(LogTemp, Error, TEXT("Could not read Meridian layout: %s"), *InputPath);
        return 1;
    }

    const TArray<TSharedPtr<FJsonValue>>* Blocks = nullptr;
    FString CoreId;
    if (!Layout->TryGetArrayField(TEXT("blocks"), Blocks) || !Layout->TryGetStringField(TEXT("siegeCoreId"), CoreId))
    {
        UE_LOG(LogTemp, Error, TEXT("Meridian layout is missing blocks or a core ID."));
        return 1;
    }

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UWorld* World = Cube ? UEditorLoadingAndSavingUtils::NewBlankMap(false) : nullptr;
    if (!World)
    {
        UE_LOG(LogTemp, Error, TEXT("Could not create the blank Meridian world."));
        return 1;
    }
    World->GetWorldSettings()->DefaultGameMode = ABTBSiegeGameMode::StaticClass();
    ABTBSiegeStage* Stage = World->SpawnActor<ABTBSiegeStage>();
    Stage->SetActorLabel(TEXT("Meridian Siege Stage"));
    Stage->bAutoAdvanceWaves = false;
    // Custom bake inputs remain previews until a validated deployable file is assigned.
    if (InputPath == (FPaths::ProjectDir() / MeridianLayout))
    {
        Stage->BaseDesignFile.FilePath = MeridianLayout;
    }
    auto* Ground = PlaceBlock(*World, *Cube, FVector(0, 0, -50), FQuat::Identity, FVector(320, 320, 1),
        TEXT("Arena Ground"));
    Ground->SetFolderPath(TEXT("Arena"));
    Ground->Tags.Add(TEXT("SiegeGroundPreview"));
    ACameraActor* Camera = World->SpawnActor<ACameraActor>();
    Camera->Tags.Add(TEXT("SiegeOverview"));
    Camera->SetActorLabel(TEXT("Siege Overview"));
    BTB::Editor::ApplyMeridianEnvironment(*World);

    int32 NextSlot = 0;
    int32 BlockCount = 0;
    bool bHasCore = false;
    for (const TSharedPtr<FJsonValue>& Entry : *Blocks)
    {
        const TSharedPtr<FJsonObject> Block = Entry->AsObject();
        if (!Block.IsValid())
        {
            return 1;
        }
        const FString Id = Block->GetStringField(TEXT("id"));
        const FVector Location = FVector(Block->GetNumberField(TEXT("posZ")), Block->GetNumberField(TEXT("posX")),
            Block->GetNumberField(TEXT("posY"))) * 100.0;
        const FQuat Rotation(Block->GetNumberField(TEXT("rotZ")), Block->GetNumberField(TEXT("rotX")),
            Block->GetNumberField(TEXT("rotY")), Block->GetNumberField(TEXT("rotW")));
        const FIntVector Dimensions(Block->GetIntegerField(TEXT("z")), Block->GetIntegerField(TEXT("x")),
            Block->GetIntegerField(TEXT("y")));
        const FString Resource = Block->GetStringField(TEXT("resourcePath"));
        if (Resource == TEXT("Hangars/Hangar"))
        {
            ABTBSiegeHangar* Hangar = World->SpawnActorDeferred<ABTBSiegeHangar>(ABTBSiegeHangar::StaticClass(),
                FTransform(Rotation, Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            Hangar->BayId = Id;
            Hangar->Slot = NextSlot++;
            Hangar->SizeMetres = Dimensions;
            Hangar->bRoofEntrance = Block->GetIntegerField(TEXT("hangarEntrance")) == 1;
            Hangar->FinishSpawning(FTransform(Rotation, Location));
            Hangar->SetActorLabel(Id);
            Hangar->SetFolderPath(TEXT("Meridian/Hangars"));
        }
        else
        {
            AStaticMeshActor* Actor = PlaceBlock(*World, *Cube, Location, Rotation, FVector(Dimensions), Id);
            Actor->SetFolderPath(TEXT("Meridian/Modules"));
            Actor->Tags.Add(FName(*Resource));
            if (Id == CoreId)
            {
                Actor->Tags.Add(TEXT("SiegeCore"));
                bHasCore = true;
            }
        }
        ++BlockCount;
    }

    if (!bHasCore || NextSlot != 4 || BTB::Editor::ApplyMeridianFinishes(*World) < 0 ||
        !UEditorLoadingAndSavingUtils::SaveMap(World, MapPath))
    {
        UE_LOG(LogTemp, Error, TEXT("Meridian map bake failed (core=%d, hangars=%d)."), bHasCore, NextSlot);
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("BTBBakeMeridian: saved %s with %d authored blocks and %d hangars."),
        *MapPath, BlockCount, NextSlot);
    return 0;
#else
    return 1;
#endif
}
