#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ARRuinsTreatment.generated.h"

class AARPlayerCharacter;
class UPointLightComponent;

UCLASS()
class ASHENRIFT_API AARRuinsTreatment : public AActor
{
    GENERATED_BODY()

public:
    AARRuinsTreatment();
    bool IsNearby(const AARPlayerCharacter* Player) const;
    bool Treat(AARPlayerCharacter* Player);
    FString Prompt(const AARPlayerCharacter* Player) const;
    FString MapStatus(const AARPlayerCharacter* Player = nullptr) const;
    bool IsUsed() const { return bUsed; }

private:
    static float RestorableHealth(const AARPlayerCharacter& Player);

    UPROPERTY(VisibleAnywhere) UPointLightComponent* Glow;
    bool bUsed = false;
};
