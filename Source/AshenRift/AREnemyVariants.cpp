#include "AREnemyVariants.h"
#include "ARHealthComponent.h"
#include "ARRunGameInstance.h"
#include "ARCombatFeedback.h"
#include "ARSpellMesh.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float BoltRadius = 14.f;
    const FName BoltCollisionProfile(TEXT("BlockAllDynamic"));
    const FLinearColor Ember(1.f, .30f, .025f);
    const FLinearColor Amber(1.f, .67f, .14f);
    const FLinearColor Soot(.13f, .026f, .014f);
    using ARSpellMesh::Alpha;
    using ARSpellMesh::FMesh;

    void Stroke(FMesh& Shape, const FVector& From, const FVector& To, float HalfWidth,
        const FVector& Normal, FLinearColor Color)
    {
        const FVector Side = FVector::CrossProduct(Normal, To - From).GetSafeNormal() * HalfWidth;
        Shape.Quad(From - Side, From + Side, To + Side, To - Side, Color, Color);
    }

    void Diamond(FMesh& Shape, const FVector& Center, const FVector& Along, const FVector& Across,
        FLinearColor LeftColor, FLinearColor RightColor)
    {
        Shape.Quad(Center - Along, Center + Across, Center + Along, Center - Across, LeftColor, RightColor);
    }

    void ApplyBodyMaterial(AAREnemy* Enemy, const TCHAR* Path)
    {
        if (auto* Material = LoadObject<UMaterialInterface>(nullptr, Path))
            for (int32 Slot = 0; Slot < Enemy->GetMesh()->GetNumMaterials(); ++Slot) Enemy->GetMesh()->SetMaterial(Slot, Material);
    }
}
AAREnemyBolt::AAREnemyBolt()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
    RootComponent = Collision;
    Collision->InitSphereRadius(BoltRadius);
    Collision->SetCollisionProfileName(BoltCollisionProfile);
    Collision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
    Collision->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    Collision->SetCanEverAffectNavigation(false);
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(RootComponent);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Mesh->SetStaticMesh(Sphere.Object);
    Mesh->SetRelativeScale3D(FVector(.29f, .20f, .20f));
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Core(
        TEXT("/Game/AshenRift/Materials/M_ARImpact.M_ARImpact"));
    Mesh->SetMaterial(0, Core.Object);
    Trail = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("HexTrail"));
    ARSpellMesh::Configure(*Trail, RootComponent);
    Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
    Movement->UpdatedComponent = Collision;
    Movement->InitialSpeed = Movement->MaxSpeed = 850;
    Movement->ProjectileGravityScale = 0;
    Movement->bRotationFollowsVelocity = true;
    Movement->Velocity = FVector(1, 0, 0);
    InitialLifeSpan = 3;
}
void AAREnemyBolt::BeginPlay()
{
    Super::BeginPlay();
    Collision->IgnoreActorWhenMoving(GetOwner(), true);
    Collision->OnComponentHit.AddDynamic(this, &AAREnemyBolt::Hit);
    if (auto* Material = Mesh->CreateDynamicMaterialInstance(0))
        Material->SetVectorParameterValue(TEXT("Color"), Ember);
    FlightOrigin = GetActorLocation();
    UpdateTrail();
}
bool AAREnemyBolt::IsAttackActive() const
{
    auto* Enemy = Cast<AAREnemy>(GetOwner());
    auto* State = Cast<UARRunGameInstance>(GetGameInstance());
    auto* Player = Cast<AARPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    return IsValid(Enemy) && !Enemy->IsActorBeingDestroyed() && !Enemy->Health->bDead && State && Player && Player->CanPlay() &&
        (State->Phase == EARRunPhase::InDungeon || State->Phase == EARRunPhase::Extracting);
}
void AAREnemyBolt::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!IsAttackActive()) { Destroy(); return; }
    UpdateTrail();
}
void AAREnemyBolt::UpdateTrail()
{
    const float Length = FMath::Min(146.f, FVector::Dist(FlightOrigin, GetActorLocation()));
    if (FMath::IsNearlyEqual(Length, DrawnTrailLength)) return;
    DrawnTrailLength = Length;
    FMesh Shape;
    for (const FVector Side : {FVector::RightVector, FVector::UpVector})
    {
        Shape.Streak(FVector::ZeroVector, -FVector::ForwardVector * Length, Side, 19.f, Alpha(Soot, .92f), 0.f);
        Shape.Streak(FVector::ZeroVector, -FVector::ForwardVector * Length, Side, 11.f, Alpha(Ember, .9f), 0.f);
        Diamond(Shape, FVector(5, 0, 0), FVector(23, 0, 0), Side * 16.f, Amber, Ember);
    }
    Shape.Draw(*Trail);
}
void AAREnemyBolt::Hit(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, FVector, const FHitResult&)
{
    if (bResolved || Other == GetOwner()) return;
    bResolved = true;
    if (IsAttackActive())
    {
        AARImpactEffect::Spawn(this, GetActorLocation(), 0, Ember);
        if (auto* Player = Cast<AARPlayerCharacter>(Other))
            UGameplayStatics::ApplyDamage(Player, Damage, GetInstigatorController(), this, nullptr);
    }
    Destroy();
}

AARRangedEnemy::AARRangedEnemy()
{
    DisplayName = TEXT("HEXER");
    Health->MaxHealth = 45;
    Damage = 18;
    GoldReward = 12;
    AttackInterval = 2.4f;
    AttackWindup = .8f;
    GetCharacterMovement()->MaxWalkSpeed = 160;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Staff = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Staff"));
    Staff->SetupAttachment(GetMesh(), TEXT("hand_r"));
    Staff->SetStaticMesh(Cube.Object);
    Staff->SetRelativeLocation(FVector(0, 0, 35));
    Staff->SetRelativeScale3D(FVector(.09f, .09f, 1.2f));
    Staff->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Staff->SetCanEverAffectNavigation(false);
    AimLine = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AimLine"));
    AimLine->SetupAttachment(RootComponent);
    AimLine->SetStaticMesh(Cube.Object);
    AimLine->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    AimLine->SetCanEverAffectNavigation(false);
    AimLine->SetVisibility(false);
    AimLine->SetCastShadow(false);
    CastWarning = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("HexCastWarning"));
    ARSpellMesh::Configure(*CastWarning, RootComponent);
    CastWarning->SetVisibility(false);
}
void AARRangedEnemy::BeginPlay()
{
    Super::BeginPlay();
    Health->OnDied.AddDynamic(this, &AARRangedEnemy::ClearCastWarning);
    if (Feedback->UsesKayKitEnemy()) Staff->SetVisibility(false);
    else
    {
        ApplyBodyMaterial(this, TEXT("/Game/AshenRift/Materials/M_Hexer.M_Hexer"));
        if (auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/AshenRift/Materials/M_Arcane.M_Arcane"))) Staff->SetMaterial(0, Material);
    }
    if (auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/AshenRift/Materials/M_Threat.M_Threat"))) AimLine->SetMaterial(0, Material);
}
void AARRangedEnemy::ClearCastWarning()
{
    CastWarning->SetVisibility(false);
    AimLine->SetVisibility(false);
}
FTransform AARRangedEnemy::BoltLaunch() const
{
    const FVector Origin = GetActorLocation() + FVector(0, 0, 15);
    const FRotator Aim = (LockedTarget - Origin).Rotation();
    return FTransform(Aim, Origin + Aim.Vector() * 75.f);
}
void AARRangedEnemy::UpdateCastWarning(const AARPlayerCharacter& Player, float Now)
{
    const FTransform Launch = BoltLaunch();
    const FVector Start = Launch.GetLocation();
    const FVector Forward = Launch.GetUnitAxis(EAxis::X);
    const float Reach = FMath::Max(0.f, FVector::DotProduct(LockedTarget - Start, Forward));
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ARHexCastWarning), false, this);
    Query.AddIgnoredActor(&Player);
    FHitResult Cover;
    const bool bBlocked = GetWorld()->SweepSingleByProfile(Cover, Start, Start + Forward * Reach,
        FQuat::Identity, BoltCollisionProfile, FCollisionShape::MakeSphere(BoltRadius), Query);
    const float ClearLength = bBlocked ? Cover.Distance : Reach;
    if (!CastWarning->GetMaterial(0))
    {
        AimLine->SetVisibility(ClearLength > 0.f);
        AimLine->SetWorldLocation(Start + Forward * ClearLength * .5f);
        AimLine->SetWorldRotation(Forward.Rotation());
        AimLine->SetWorldScale3D(FVector(ClearLength / 100.f, .035f, .035f));
        return;
    }

    const float Progress = FMath::Clamp((Now - WindupStartedAt) / (HitAt - WindupStartedAt), 0.f, 1.f);
    const FTransform ToLocal = CastWarning->GetComponentTransform().Inverse();
    const FVector Flat = Forward.GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Flat);
    FMesh Shape;
    for (float Distance = 38.f; Distance + 32.f < ClearLength; Distance += 94.f)
    {
        const FVector Point = Start + Forward * Distance;
        FHitResult Floor;
        if (!GetWorld()->LineTraceSingleByChannel(Floor, Point - FVector(0, 0, 34), Point - FVector(0, 0, 175),
            ECC_Visibility, Query) || Floor.ImpactNormal.Z < .65f) continue;
        // The modular KayKit tiles sit above their hidden collision floor.
        const FVector Center = Floor.ImpactPoint + Floor.ImpactNormal * 12.f;
        const FVector AlongFloor = FVector::VectorPlaneProject(Flat, Floor.ImpactNormal).GetSafeNormal();
        const FVector AcrossFloor = FVector::CrossProduct(Floor.ImpactNormal, AlongFloor);
        const FVector Tip = ToLocal.TransformPosition(Center + AlongFloor * 24.f);
        const FVector Normal = ToLocal.TransformVectorNoScale(Floor.ImpactNormal);
        const float Pulse = .5f + .5f * FMath::Cos((Distance / 285.f - Progress * 1.7f) * 2.f * PI);
        const FLinearColor Color = FMath::Lerp(Ember, Amber, Pulse);
        for (float Sign : {-1.f, 1.f})
        {
            const FVector Edge = ToLocal.TransformPosition(Center - AlongFloor * 19.f + AcrossFloor * (27.f * Sign));
            Stroke(Shape, Edge, Tip, 8.5f, Normal, Alpha(Soot, .92f));
            const FVector Lift = Normal * .8f;
            Stroke(Shape, Edge + Lift, Tip + Lift, 4.5f, Normal, Alpha(Color, .74f + Progress * .26f));
        }
    }
    static const FName Hand(TEXT("hand_r"));
    const FVector Focus = GetMesh()->DoesSocketExist(Hand) ? GetMesh()->GetSocketLocation(Hand) :
        GetActorLocation() + FVector(0, 0, 30.f);
    const FVector LocalFocus = ToLocal.TransformPosition(Focus + Flat * 34.f + FVector(0, 0, 25.f));
    const FVector Height = ToLocal.TransformVectorNoScale(FVector::UpVector) * FMath::Lerp(12.f, 26.f, Progress);
    for (const FVector& FlatAxis : {Flat, Side})
    {
        const FVector Width = ToLocal.TransformVectorNoScale(FlatAxis) * Height.Size() * .63f;
        Diamond(Shape, LocalFocus, Height * 1.18f, Width * 1.22f, Soot, Soot);
        Diamond(Shape, LocalFocus, Height, Width, Amber, Ember);
    }
    Shape.Draw(*CastWarning);
    CastWarning->SetVisibility(true);
}
void AARRangedEnemy::FireBolt()
{
    const FTransform Transform = BoltLaunch();
    auto* Bolt = GetWorld()->SpawnActorDeferred<AAREnemyBolt>(AAREnemyBolt::StaticClass(), Transform, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (Bolt) { Bolt->Damage = Damage; UGameplayStatics::FinishSpawningActor(Bolt, Transform); if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(EARFeedbackCue::Cast, GetActorLocation() + FVector(0, 0, 15)); }
}
void AARRangedEnemy::Tick(float DeltaSeconds)
{
    // Avoid the base melee timer: this variant has a locked, dodgeable ranged attack.
    ACharacter::Tick(DeltaSeconds);
    auto* Player = Cast<AARPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    if (Health->bDead || !Player || !Player->CanPlay())
    {
        bHasTarget = bWindingAttack = false;
        ClearCastWarning();
        GetCharacterMovement()->StopMovementImmediately();
        return;
    }
    const float Now = GetWorld()->GetTimeSeconds();
    if (bWindingAttack)
    {
        if (Now >= HitAt)
        {
            bWindingAttack = false;
            ClearCastWarning();
            if (ClearSight(Player)) FireBolt();
        }
        else UpdateCastWarning(*Player, Now);
        return;
    }
    if (!CanPursue(Player)) return;
    const FVector Offset = Player->GetActorLocation() - GetActorLocation();
    if (Offset.Size() > FireRange || !ClearSight(Player)) { Pursue(Player); return; }
    GetCharacterMovement()->StopMovementImmediately();
    SetActorRotation(FRotator(0, Offset.Rotation().Yaw, 0));
    if (Now >= NextAttackAt)
    {
        LockedTarget = Player->GetActorLocation() + FVector(0, 0, 10);
        bWindingAttack = true;
        WindupStartedAt = Now;
        HitAt = Now + FMath::Max(.3f, AttackWindup);
        NextAttackAt = HitAt + FMath::Max(.5f, AttackInterval);
        UpdateCastWarning(*Player, Now);
        Feedback->PlayAction(EARCombatAction::Cast, AttackWindup);
        if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(EARFeedbackCue::Charge, GetActorLocation());
        Player->ShowNotice(TEXT("HEXER AIMING - move sideways to dodge the bolt"));
    }
}

AAREliteEnemy::AAREliteEnemy()
{
    DisplayName = TEXT("SENTINEL");
    Health->MaxHealth = 120;
    Damage = 20;
    GoldReward = 20;
    RuneReward = 1;
    AttackInterval = 2;
    AttackWindup = .9f;
    MeleeReach = 250;
    StopRange = 200;
    AttackFacingDot = .35f;
    GetCharacterMovement()->MaxWalkSpeed = 145;
    SetActorScale3D(FVector(1.15f));
    Shield = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shield"));
    Shield->SetupAttachment(RootComponent);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Shield->SetStaticMesh(Cube.Object);
    Shield->SetRelativeLocation(FVector(40, -50, 10));
    Shield->SetRelativeScale3D(FVector(.15f, .65f, .9f));
    Shield->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shield->SetCanEverAffectNavigation(false);
}
void AAREliteEnemy::BeginPlay()
{
    Super::BeginPlay();
    if (Feedback->UsesKayKitEnemy())
    {
        Shield->SetVisibility(false);
        return;
    }
    ApplyBodyMaterial(this, TEXT("/Game/AshenRift/Materials/M_Sentinel.M_Sentinel"));
    if (auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/AshenRift/Materials/M_Sentinel.M_Sentinel"))) Shield->SetMaterial(0, Material);
    const auto* Audio = UARFeedbackSubsystem::Get(this);
    if (Audio && Audio->EnemyAnimation(EARCombatAction::Heavy))
        Shield->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepWorldTransform, TEXT("lowerarm_l"));
}
