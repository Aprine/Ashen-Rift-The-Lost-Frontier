#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "ARWardenTelegraph.generated.h"

class UMaterialInstanceDynamic;

enum class EARWardenAttack : uint8 { None, Slam, Sweep, Punch };

struct FARWardenFootprint
{
    FVector Center = FVector::ZeroVector;
    FVector Forward = FVector::ForwardVector;
    float Radius = 0.f;
    float HalfAngle = 180.f;

    bool Contains2D(const FVector& Point) const;
};

UCLASS()
class UARWardenTelegraph : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    explicit UARWardenTelegraph(const FObjectInitializer& ObjectInitializer);
    bool Show(const FARWardenFootprint& Footprint, const FLinearColor& Color, const AActor* Player);
    void SetProgress(float Progress);
    void Hide();

private:
    UPROPERTY(Transient) UMaterialInstanceDynamic* WarningMaterial = nullptr;
};
