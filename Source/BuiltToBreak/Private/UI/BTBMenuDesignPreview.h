// Read-only Design model viewport shared by the main menu and Workshop library.
#pragma once

#include "Blueprint/UserWidget.h"
#include "BTBMenuDesignPreview.generated.h"

namespace BTB::Design { struct FDesignDocument; }

UCLASS()
class UBTBMenuDesignPreview : public UUserWidget
{
    GENERATED_BODY()

public:
    // Workshop uses the static, centered composition.
    void EnableMenuOrbit() { bMenuOrbit = true; }
    bool LoadDesign(const FString& Path);
    void SetDesign(const BTB::Design::FDesignDocument& Design);
    void Clear();
    int32 GetPartCount() const { return PartCount; }

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<class UViewport> Viewport;
    TWeakObjectPtr<AActor> Model;
    TSharedPtr<BTB::Design::FDesignDocument> Pending;
    int32 PartCount = 0;
    FVector2D LastSize = FVector2D::ZeroVector;
    FBox ModelBounds = FBox(ForceInit);
    bool bMenuOrbit = false;
    double OrbitSeconds = 0;
    void Assemble();
};
