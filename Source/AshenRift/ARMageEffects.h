#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ARMageEffects.generated.h"

class UProceduralMeshComponent;
class UPointLightComponent;

enum class EARMageEffect : uint8 { Charge, Release, Impact };

UCLASS()
class ASHENRIFT_API AARMageEffect : public AActor
{
    GENERATED_BODY()
public:
    AARMageEffect();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    static AARMageEffect* Spawn(const UObject* Context, EARMageEffect Kind, bool bHeavy,
        FVector Location, FRotator Rotation, float BurstRadius = 0.f, float FloorOffset = 0.f);
    static void DrawTrail(UProceduralMeshComponent& Mesh, bool bHeavy, float Distance, float Age);
    static FLinearColor Tint(bool bHeavy);
    void SetCharge(float Progress, FVector Floor, FVector Hand);
    EARMageEffect Kind() const { return Effect; }

private:
    UPROPERTY(VisibleAnywhere) UProceduralMeshComponent* Shape;
    UPROPERTY(VisibleAnywhere) UPointLightComponent* Light;

    EARMageEffect Effect = EARMageEffect::Charge;
    bool bHeavySpell = false;
    float DamageRadius = 0.f;
    float GroundZ = 0.f;
    float Duration = .4f;
    float Age = 0.f;
    void DrawPulse(float Progress);
};
