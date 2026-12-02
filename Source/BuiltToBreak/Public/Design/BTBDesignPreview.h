// Placeable graybox actor. RebuildPreview imports a design into editable level components.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BTBDesignPreview.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class BUILTTOBREAK_API ABTBDesignPreview : public AActor
{
    GENERATED_BODY()

public:
    ABTBDesignPreview();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Design", meta = (FilePathFilter = "json"))
    FFilePath DesignFile;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Design", meta = (FilePathFilter = "json"))
    FFilePath PartCatalogFile;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Design")
    TObjectPtr<UStaticMesh> GrayboxMesh;

    UFUNCTION(CallInEditor, Category = "Design")
    void RebuildPreview();

    UFUNCTION(BlueprintCallable, Category = "Design")
    bool TryRebuildPreview(FString& OutError);

    const TArray<TObjectPtr<UStaticMeshComponent>>& GetPartComponents() const { return Parts; }

private:
    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> Parts;
};
