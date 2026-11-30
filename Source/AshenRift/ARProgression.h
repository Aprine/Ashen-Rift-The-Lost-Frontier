#pragma once
#include "CoreMinimal.h"
#include "ARPrototype.h"
#include "ARWardenTelegraph.h"
#include "ARProgression.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class UPointLightComponent;

UCLASS()
class ASHENRIFT_API AARSpell : public AActor
{
    GENERATED_BODY()
public:
    AARSpell();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY(VisibleAnywhere) USphereComponent* Collision;
    UPROPERTY(VisibleAnywhere) UStaticMeshComponent* Mesh;
    UPROPERTY(VisibleAnywhere) UProjectileMovementComponent* Movement;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Damage = 18;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float BurstRadius = 0;
private:
    UPROPERTY(VisibleAnywhere) UProceduralMeshComponent* Trail;
    UPROPERTY(VisibleAnywhere) UPointLightComponent* Glow;
    FVector LaunchPoint = FVector::ZeroVector;
    float TrailAge = 0.f;
    bool bResolved = false;
    UFUNCTION() void Hit(UPrimitiveComponent* Component, AActor* Other, UPrimitiveComponent* OtherComponent, FVector Impulse, const FHitResult& Result);
};

// Fixed telegraph: the player can step outside before the delayed hit.
UCLASS()
class ASHENRIFT_API AARBlastZone : public AActor
{
    GENERATED_BODY()
public:
    AARBlastZone();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY(VisibleAnywhere) UStaticMeshComponent* Mesh;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Radius = 280;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Delay = 1.2f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Damage = 25;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bHurtsPlayer = true;
    bool bShowDefaultWarning = true;
private:
    friend class AARBoss;
    void ResolveImpact();
    float ResolveAt = 0;
    bool bResolved = false;
};

UCLASS()
class ASHENRIFT_API AARBoss : public AAREnemy
{
    GENERATED_BODY()
public:
    AARBoss();
    virtual void Tick(float DeltaSeconds) override;
    virtual float TakeDamage(float Amount, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer) override;
    UPROPERTY(BlueprintReadOnly) bool bCasting = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat") float SlamDamage = 25.f;
    UPROPERTY(VisibleAnywhere) UARWardenTelegraph* Telegraph;
    EARWardenAttack WindingAttack() const { return Attack; }
    const FARWardenFootprint& WarningFootprint() const { return Footprint; }
    float WarningImpactAt() const { return ImpactAt; }
protected:
    virtual void Died() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    void CancelAttack();
    void ResolveMelee(AARPlayerCharacter* Player);
    void StartAttack(EARWardenAttack Move, AARPlayerCharacter* Player, float Now);

    FARWardenFootprint Footprint;
    EARWardenAttack Attack = EARWardenAttack::None;
    TWeakObjectPtr<AARBlastZone> Blast;
    TWeakObjectPtr<AARPlayerCharacter> ProvokedPlayer;
    float WindupStartedAt = 0.f;
    float ImpactAt = 0.f;
    float NextCastAt = 0.f;
    bool bNextPunch = false;
};

UCLASS()
class ASHENRIFT_API AARShop : public AActor
{
    GENERATED_BODY()
public:
    AARShop();
    UPROPERTY(VisibleAnywhere) UStaticMeshComponent* Mesh;
    UPROPERTY(BlueprintReadOnly) int32 PotionsSold = 0;
    UPROPERTY(BlueprintReadOnly) int32 UpgradesSold = 0;
    UFUNCTION(BlueprintPure) bool CanTrade(AARPlayerCharacter* Player) const;
    UFUNCTION(BlueprintCallable) bool Purchase(AARPlayerCharacter* Player, int32 Offer);
    void ResetStock();
    void SetCounterCollision(UPrimitiveComponent* Collision);
private:
    TWeakObjectPtr<UPrimitiveComponent> CounterCollision;
    bool bProcessing = false;
};
