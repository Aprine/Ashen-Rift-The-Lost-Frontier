#pragma once
#include "CoreMinimal.h"
#include "ARPrototype.h"
#include "AREnemyVariants.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class UPrimitiveComponent;
class UProceduralMeshComponent;

UCLASS()
class ASHENRIFT_API AAREnemyBolt : public AActor
{
    GENERATED_BODY()
public:
    AAREnemyBolt();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) USphereComponent* Collision;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) UStaticMeshComponent* Mesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) UProjectileMovementComponent* Movement;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Damage = 18;
private:
    UPROPERTY(VisibleAnywhere) UProceduralMeshComponent* Trail;
    FVector FlightOrigin = FVector::ZeroVector;
    float DrawnTrailLength = -1.f;
    bool bResolved = false;
    bool IsAttackActive() const;
    void UpdateTrail();
    UFUNCTION() void Hit(UPrimitiveComponent* Component, AActor* Other, UPrimitiveComponent* OtherComponent, FVector Impulse, const FHitResult& Result);
};

UCLASS()
class ASHENRIFT_API AARRangedEnemy : public AAREnemy
{
    GENERATED_BODY()
public:
    AARRangedEnemy();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat") float FireRange = 1050;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) UStaticMeshComponent* Staff;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) UStaticMeshComponent* AimLine;
private:
    UPROPERTY(VisibleAnywhere) UProceduralMeshComponent* CastWarning;
    FVector LockedTarget;
    float WindupStartedAt = 0.f;
    FTransform BoltLaunch() const;
    void FireBolt();
    void UpdateCastWarning(const AARPlayerCharacter& Player, float Now);
    UFUNCTION() void ClearCastWarning();
};

UCLASS()
class ASHENRIFT_API AAREliteEnemy : public AAREnemy
{
    GENERATED_BODY()
public:
    AAREliteEnemy();
    virtual void BeginPlay() override;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) UStaticMeshComponent* Shield;
};
