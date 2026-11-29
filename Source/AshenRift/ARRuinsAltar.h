#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ARRuinsAltar.generated.h"

class AARBranchCache;
class AARPlayerCharacter;
class UPointLightComponent;
class UProceduralMeshComponent;
class UStaticMeshComponent;

UCLASS()
class ASHENRIFT_API AARRuinsAltar : public AActor
{
    GENERATED_BODY()
public:
    AARRuinsAltar();
    virtual void Tick(float DeltaSeconds) override;

    void Configure(AARBranchCache* InChest, int32 Tier);
    bool IsNearby(const AARPlayerCharacter* Player) const;
    bool ShowsPrompt(const AARPlayerCharacter* Player) const;
    bool Activate(AARPlayerCharacter* Player);
    FString Prompt(const AARPlayerCharacter* Player) const;
    FString MapStatus() const;
    bool IsCharging() const { return ChargingUntil > 0.f; }
    bool IsSpent() const { return bSpent; }
    float SecondsRemaining() const;
    static constexpr float PulseRadius = 255.f;

private:
    bool HasClaimedBaseReward() const;
    bool IsWithin(const AARPlayerCharacter* Player, float Radius) const;
    void FinishCharge();
    void HideWarning();
    void DrawCharge(float Progress);
    void DrawPulse(float Progress);
    void Resolve();

    UPROPERTY(VisibleAnywhere) UStaticMeshComponent* Plate;
    UPROPERTY(VisibleAnywhere) UPointLightComponent* Glow;
    UPROPERTY(VisibleAnywhere) UProceduralMeshComponent* Warning;

    TWeakObjectPtr<AARBranchCache> Chest;
    TWeakObjectPtr<AARPlayerCharacter> Activator;
    float ChargingUntil = 0.f;
    float PulseEndsAt = 0.f;
    float FloorOffset = 0.f;
    float Damage = 20.f;
    int32 BonusRunes = 1;
    bool bSpent = false;
    bool bFinalCuePlayed = false;
};
