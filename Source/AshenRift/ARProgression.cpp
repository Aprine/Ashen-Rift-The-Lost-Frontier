#include "ARProgression.h"
#include "ARHealthComponent.h"
#include "ARInventoryComponent.h"
#include "AREquipmentComponent.h"
#include "ARCombatFeedback.h"
#include "ARMageEffects.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "ARRunGameInstance.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    UARRunGameInstance* GetRun(const UObject* Object)
    { return Cast<UARRunGameInstance>(UGameplayStatics::GetGameInstance(Object)); }
}

bool AARPlayerCharacter::SelectClass(EARPlayerClass Class)
{
    auto* State = GetRun(this);
    if (!State || !IsAtCamp() || (Class != EARPlayerClass::Warrior && Class != EARPlayerClass::Mage)) return false;
    SelectedClass = Class;
    State->MatchLoadoutToClass(this);
    ResetCombatForRun();
    ShowNotice(Class == EARPlayerClass::Mage ? TEXT("Mage selected: ranged bolts, mana and Arcane Burst [F]") : TEXT("Warrior selected: sword and Whirlwind [F]"));
    return true;
}
void AARPlayerCharacter::ResetCombatForRun()
{
    ClearMageCharge();
    bPreviewAttack = false;
    NextDodgeTime = DodgeTimeRemaining = 0.f;
    Feedback->ResetFeedback();
    Equipment->ClearEquipment();
    Health->MaxHealth = BaseMaxHealth();
    Health->ResetHealth();
    Mana = 100;
    RunPowerBonus = 0;
    NextSkillTime = NextAttackTime = ExtractUntil = 0;
    bShopOpen = false;
    ActiveShop = nullptr;
    Sword->SetRelativeScale3D(SelectedClass == EARPlayerClass::Mage ? FVector(.06f, .06f, 1.1f) : FVector(.07f, .07f, .85f));
    Sword->SetRelativeRotation(FRotator::ZeroRotator);
    ConfigurePreviewCharacter();
}
void AARPlayerCharacter::OptionOne()
{
    if (bShopOpen && IsValid(ActiveShop)) ActiveShop->Purchase(this, 1);
    else SelectClass(EARPlayerClass::Warrior);
}
void AARPlayerCharacter::OptionTwo()
{
    if (bShopOpen && IsValid(ActiveShop)) ActiveShop->Purchase(this, 2);
    else SelectClass(EARPlayerClass::Mage);
}
float AARPlayerCharacter::SkillRemaining() const
{ return FMath::Max(0.f, NextSkillTime - GetWorld()->GetTimeSeconds()); }
FVector AARPlayerCharacter::MageVisualHand() const
{
    static const FName HandName(TEXT("hand_r"));
    if (bPreviewCharacter && GetMesh()->DoesSocketExist(HandName))
        return GetMesh()->GetSocketLocation(HandName) + GetActorForwardVector() * 37.f + FVector(0, 0, 12);
    return GetActorLocation() + GetActorForwardVector() * 45.f + FVector(0, 0, 22);
}

void AARPlayerCharacter::UpdateMageCharge(float Progress)
{
    if (auto* Effect = MageCharge.Get())
    {
        const float FootOffset = GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 16.f;
        Effect->SetCharge(Progress, GetActorLocation() - FVector(0, 0, FootOffset), MageVisualHand());
    }
}

void AARPlayerCharacter::ClearMageCharge()
{
    if (auto* Effect = MageCharge.Get()) Effect->Destroy();
    MageCharge.Reset();
}

void AARPlayerCharacter::FireSpell(bool bHeavy)
{
    ClearMageCharge();
    const float Cost = bHeavy ? 30.f : 8.f;
    if (Mana < Cost) { ShowNotice(TEXT("Not enough mana")); return; }
    const FRotator Aim(0, !bPreviewCharacter && Controller ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw, 0);
    SetActorRotation(Aim);
    // Projectile movement sweeps from the caster, including the space immediately in front of them.
    const FTransform SpawnTransform(Aim, GetActorLocation() + FVector(0, 0, 15));
    auto* Spell = GetWorld()->SpawnActorDeferred<AARSpell>(AARSpell::StaticClass(), SpawnTransform, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Spell) return;
    Spell->Damage = (bHeavy ? 45.f : 18.f) + TotalDamageBonus();
    Spell->BurstRadius = bHeavy ? 230.f : 0.f;
    Mana -= Cost;
    UGameplayStatics::FinishSpawningActor(Spell, SpawnTransform);
    AARMageEffect::Spawn(this, EARMageEffect::Release, bHeavy, MageVisualHand(), Aim);
    if (!bPreviewCharacter) Feedback->PlayAction(EARCombatAction::Cast);
    if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(EARFeedbackCue::Cast, GetActorLocation());
    if (bHeavy) NextSkillTime = GetWorld()->GetTimeSeconds() + 6;
}
void AARPlayerCharacter::UseSkill()
{
    auto* State = GetRun(this);
    if (!CanPlay() || IsDodging() || IsUIBlockingInput() || !State || State->Phase != EARRunPhase::InDungeon || bShopOpen || SkillRemaining() > 0) return;
    if (bPreviewCharacter)
    {
        if (SelectedClass == EARPlayerClass::Mage && Mana < 30) { ShowNotice(TEXT("Not enough mana")); return; }
        StartPreviewAction(SelectedClass == EARPlayerClass::Mage ? EARCombatAction::Cast : EARCombatAction::Whirlwind, true);
        return;
    }
    if (SelectedClass == EARPlayerClass::Mage) { FireSpell(true); return; }
    ResolveWhirlwind();
    Feedback->PlayAction(EARCombatAction::Whirlwind);
    if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(EARFeedbackCue::Swing, GetActorLocation());
}
void AARPlayerCharacter::ResolveWhirlwind()
{
    NextSkillTime = GetWorld()->GetTimeSeconds() + 5;
    for (TActorIterator<AAREnemy> It(GetWorld()); It; ++It)
    {
        if (It->Health->bDead || FVector::Dist(GetActorLocation(), It->GetActorLocation()) > 360) continue;
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ARWhirlwind), false, this);
        if (!GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation(), It->GetActorLocation(), ECC_Visibility, Query) || Hit.GetActor() == *It)
            UGameplayStatics::ApplyDamage(*It, 45 + TotalDamageBonus(), GetController(), this, nullptr);
    }
    const FTransform EffectTransform(FVector(GetActorLocation().X, GetActorLocation().Y, 8));
    auto* Effect = GetWorld()->SpawnActorDeferred<AARBlastZone>(AARBlastZone::StaticClass(), EffectTransform, this);
    if (Effect)
    {
        Effect->Radius = 360; Effect->Delay = .3f; Effect->bHurtsPlayer = false;
        UGameplayStatics::FinishSpawningActor(Effect, EffectTransform);
    }
    ShowNotice(TEXT("Whirlwind!"));
}

AARSpell::AARSpell()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
    RootComponent = Collision;
    Collision->InitSphereRadius(16);
    Collision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Collision->SetCollisionObjectType(ECC_WorldDynamic);
    Collision->SetCollisionResponseToAllChannels(ECR_Block);
    Collision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
    Collision->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(RootComponent);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Mesh->SetStaticMesh(Sphere.Object);
    Mesh->SetRelativeScale3D(FVector(.53f, .20f, .20f));
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> CoreMaterial(
        TEXT("/Game/AshenRift/Materials/M_ARImpact.M_ARImpact"));
    Mesh->SetMaterial(0, CoreMaterial.Object);

    Trail = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("ArcaneTrail"));
    Trail->SetupAttachment(RootComponent);
    Trail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Trail->SetCanEverAffectNavigation(false);
    Trail->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> TrailMaterial(
        TEXT("/Game/AshenRift/Materials/M_ARMageVFX.M_ARMageVFX"));
    Trail->SetMaterial(0, TrailMaterial.Object);
    Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
    Movement->UpdatedComponent = Collision;
    Movement->InitialSpeed = 1300;
    Movement->MaxSpeed = 1300;
    Movement->ProjectileGravityScale = 0;
    Movement->bRotationFollowsVelocity = true;
    Movement->Velocity = FVector(1, 0, 0);
    Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
    Glow->SetupAttachment(RootComponent);
    Glow->SetCastShadows(false);
    Glow->SetAttenuationRadius(220);
    InitialLifeSpan = 2.5f;
}
void AARSpell::BeginPlay()
{
    Super::BeginPlay();
    Collision->IgnoreActorWhenMoving(GetOwner(), true);
    // A quick basic + burst combo must not collide at their shared spawn point.
    for (TActorIterator<AARSpell> It(GetWorld()); It; ++It)
        if (*It != this && It->GetOwner() == GetOwner())
        { Collision->IgnoreActorWhenMoving(*It, true); It->Collision->IgnoreActorWhenMoving(this, true); }
    Collision->OnComponentHit.AddDynamic(this, &AARSpell::Hit);
    const bool bHeavy = BurstRadius > 0.f;
    if (bHeavy)
    {
        Collision->SetSphereRadius(26);
        Mesh->SetRelativeScale3D(FVector(.73f, .32f, .32f));
    }
    const FLinearColor Color = AARMageEffect::Tint(bHeavy);
    if (auto* Core = Mesh->CreateDynamicMaterialInstance(0)) Core->SetVectorParameterValue(TEXT("Color"), Color * 2.1f);
    Glow->SetLightColor(Color);
    Glow->SetIntensity(bHeavy ? 960.f : 550.f);
    LaunchPoint = GetActorLocation();
    AARMageEffect::DrawTrail(*Trail, bHeavy, 0.f, 0.f);
}

void AARSpell::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    TrailAge += DeltaSeconds;
    AARMageEffect::DrawTrail(*Trail, BurstRadius > 0.f, FVector::Dist(LaunchPoint, GetActorLocation()), TrailAge);
}
void AARSpell::Hit(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, FVector, const FHitResult& Result)
{
    if (bResolved || Other == GetOwner()) return;
    bResolved = true;
    auto* Player = Cast<AARPlayerCharacter>(GetOwner());
    const auto* State = GetRun(this);
    if (Player && Player->CanPlay() && State && State->Phase == EARRunPhase::InDungeon)
    {
        const bool bHeavy = BurstRadius > 0.f;
        const FVector Impact = Result.ImpactPoint + Result.ImpactNormal * 2.f;
        float FloorOffset = 0.f;
        if (bHeavy)
        {
            FCollisionQueryParams FloorQuery(SCENE_QUERY_STAT(ARMageImpactFloor), false, this);
            FloorQuery.AddIgnoredActor(Player);
            if (Other) FloorQuery.AddIgnoredActor(Other);
            FHitResult Floor;
            if (GetWorld()->LineTraceSingleByChannel(Floor, Impact + FVector(0, 0, 25),
                Impact - FVector(0, 0, 260), ECC_Visibility, FloorQuery))
                FloorOffset = Floor.ImpactPoint.Z - Impact.Z + 15.f;
        }
        AARMageEffect::Spawn(this, EARMageEffect::Impact, bHeavy, Impact, GetActorRotation(),
            BurstRadius, FloorOffset);
        if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(BurstRadius > 0 ? EARFeedbackCue::Blast : EARFeedbackCue::Hit, Result.ImpactPoint);
        // Other enemies do not shield a burst; only world geometry blocks it.
        FCollisionQueryParams CoverQuery(SCENE_QUERY_STAT(ARSpellBurst), false, this);
        CoverQuery.AddIgnoredActor(Player);
        for (TActorIterator<AAREnemy> CoverIt(GetWorld()); CoverIt; ++CoverIt) CoverQuery.AddIgnoredActor(*CoverIt);
        for (TActorIterator<AAREnemy> It(GetWorld()); It; ++It)
        {
            if (It->Health->bDead) continue;
            const bool bDirect = *It == Other;
            if (!bDirect && (BurstRadius <= 0 || FVector::Dist(It->GetActorLocation(), Result.ImpactPoint) > BurstRadius)) continue;
            FHitResult CoverHit;
            if (bDirect || !GetWorld()->LineTraceSingleByChannel(CoverHit, Result.ImpactPoint + Result.ImpactNormal * 3, It->GetActorLocation(), ECC_Visibility, CoverQuery))
                UGameplayStatics::ApplyDamage(*It, Damage, Player->GetController(), this, nullptr);
        }
        Player->ShowNotice(TEXT("Arcane impact"));
    }
    Destroy();
}

AARBlastZone::AARBlastZone()
{
    PrimaryActorTick.bCanEverTick = true;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    RootComponent = Mesh;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    Mesh->SetStaticMesh(Cylinder.Object);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void AARBlastZone::BeginPlay()
{
    Super::BeginPlay();
    ResolveAt = GetWorld()->GetTimeSeconds() + Delay;
    SetActorScale3D(FVector(Radius / 50, Radius / 50, .025f));
    Mesh->SetVisibility(bShowDefaultWarning);
    const TCHAR* Path = bHurtsPlayer ? TEXT("/Game/AshenRift/Materials/M_Threat.M_Threat") : TEXT("/Game/AshenRift/Materials/M_Gold.M_Gold");
    if (auto* Material = LoadObject<UMaterialInterface>(nullptr, Path)) Mesh->SetMaterial(0, Material);
}
void AARBlastZone::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* State = GetRun(this);
    const auto* Enemy = Cast<AAREnemy>(GetOwner());
    if (!State || !IsValid(GetOwner()) || GetOwner()->IsActorBeingDestroyed() ||
        (Enemy && Enemy->Health->bDead) || State->Phase != EARRunPhase::InDungeon)
    { Destroy(); return; }
    if (GetWorld()->GetTimeSeconds() >= ResolveAt) ResolveImpact();
}

void AARBlastZone::ResolveImpact()
{
    if (bResolved) return;
    bResolved = true;
    AARImpactEffect::Spawn(this, GetActorLocation() + FVector(0, 0, 20), 0, bHurtsPlayer ? FLinearColor(1, .16f, .04f) : FLinearColor(1, .7f, .1f));
    if (bHurtsPlayer) if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(EARFeedbackCue::Blast, GetActorLocation());
    auto* Player = Cast<AARPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    if (bHurtsPlayer && Player && Player->CanPlay() && FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) <= Radius && FMath::Abs(Player->GetActorLocation().Z - GetActorLocation().Z) < 180)
    {
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ARBlastSight), false, this);
        Query.AddIgnoredActor(GetOwner());
        if (!GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + FVector(0, 0, 80), Player->GetActorLocation(), ECC_Visibility, Query) || Hit.GetActor() == Player)
            UGameplayStatics::ApplyDamage(Player, Damage, nullptr, GetOwner(), nullptr);
    }
    Destroy();
}

namespace
{
    const FLinearColor SlamWarning(1.f, .065f, .028f);
    const FLinearColor SweepWarning(1.f, .38f, .025f);
    const FLinearColor PunchWarning(.55f, .19f, 1.f);

    FVector WardenWarningFloor(const ACharacter& Center, const AActor* Boss, const AActor* Player)
    {
        const FVector Feet = Center.GetActorLocation() - FVector(0.f, 0.f,
            Center.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ARWardenWarningOrigin), false, Boss);
        Query.AddIgnoredActor(Player);
        FHitResult Hit;
        if (Center.GetWorld()->LineTraceSingleByChannel(Hit, Feet + FVector(0.f, 0.f, 48.f),
            Feet - FVector(0.f, 0.f, 270.f), ECC_Visibility, Query) && Hit.ImpactNormal.Z > .55f)
            return FVector(Feet.X, Feet.Y, Hit.ImpactPoint.Z);
        return Feet;
    }
}

AARBoss::AARBoss()
{
    Health->MaxHealth = 360;
    Damage = 18;
    GoldReward = 70;
    RuneReward = 2;
    DetectRange = 1400;
    GetCharacterMovement()->MaxWalkSpeed = 145;
    SetActorScale3D(FVector(1.5f));
    Telegraph = CreateDefaultSubobject<UARWardenTelegraph>(TEXT("Telegraph"));
    Telegraph->SetupAttachment(RootComponent);
}

float AARBoss::TakeDamage(float Amount, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer)
{
    auto* Player = EventInstigator ? Cast<AARPlayerCharacter>(EventInstigator->GetPawn()) : nullptr;
    const float Before = Health->CurrentHealth;
    const float Applied = Super::TakeDamage(Amount, Event, EventInstigator, Causer);
    if (IsValid(Player) && !Health->bDead && Health->CurrentHealth < Before && ProvokedPlayer.Get() != Player)
    {
        ProvokedPlayer = Player;
        NextPathAt = 0.f;
    }
    return Applied;
}

void AARBoss::StartAttack(EARWardenAttack Move, AARPlayerCharacter* Player, float Now)
{
    const bool bSlam = Move == EARWardenAttack::Slam;
    const bool bPunch = Move == EARWardenAttack::Punch;
    const auto* BlastDefaults = GetDefault<AARBlastZone>();
    const float Windup = bSlam ? BlastDefaults->Delay : .65f;
    const FLinearColor Color = bSlam ? SlamWarning : bPunch ? PunchWarning : SweepWarning;
    const auto Action = bSlam ? EARCombatAction::BossArea : bPunch ? EARCombatAction::BossElbow : EARCombatAction::BossMelee;
    const auto Cue = bSlam ? EARFeedbackCue::WardenSlam : bPunch ? EARFeedbackCue::WardenPunch : EARFeedbackCue::WardenSweep;
    Footprint.Center = WardenWarningFloor(bSlam ? *static_cast<ACharacter*>(Player) : *this, this, Player);
    Footprint.Forward = GetActorForwardVector().GetSafeNormal2D();
    Footprint.Radius = bSlam ? BlastDefaults->Radius : bPunch ? 220.f : 250.f;
    Footprint.HalfAngle = bSlam ? 180.f : bPunch ? 28.f : 75.f;
    if (bSlam)
    {
        const FTransform Transform(Footprint.Center + FVector(0, 0, 2.f));
        auto* Zone = GetWorld()->SpawnActorDeferred<AARBlastZone>(AARBlastZone::StaticClass(), Transform, this);
        if (!Zone) return;
        // The circle and the damage share this location, radius and deadline.
        Footprint.Center = Transform.GetLocation();
        Zone->Damage = SlamDamage;
        Zone->Radius = Footprint.Radius;
        Zone->Delay = Windup;
        Zone->bShowDefaultWarning = !Telegraph->Show(Footprint, Color, Player);
        UGameplayStatics::FinishSpawningActor(Zone, Transform);
        // The Warden resolves this blast on the same tick that ends its warning.
        Zone->SetActorTickEnabled(false);
        Blast = Zone;
        NextCastAt = Now + 4.5f;
    }
    else
    {
        Telegraph->Show(Footprint, Color, Player);
        NextAttackAt = Now + 1.6f;
        bNextPunch = !bNextPunch;
    }

    Attack = Move;
    bCasting = bSlam;
    bWindingAttack = !bSlam;
    WindupStartedAt = Now;
    ImpactAt = Now + Windup;
    GetCharacterMovement()->StopMovementImmediately();
    Feedback->PlayAction(Action, Windup);
    if (auto* Audio = UARFeedbackSubsystem::Get(this))
        Audio->PlayCue(Cue, GetActorLocation());
    Player->ShowNotice(bSlam ? TEXT("WARDEN SLAM - leave the red circle!") :
        bPunch ? TEXT("WARDEN PUNCH - sidestep the purple lane!") : TEXT("WARDEN SWEEP - leave the gold fan!"));
}

void AARBoss::CancelAttack()
{
    if (Blast.IsValid()) Blast->Destroy();
    Blast.Reset();
    Telegraph->Hide();
    Attack = EARWardenAttack::None;
    bCasting = bWindingAttack = false;
}

void AARBoss::ResolveMelee(AARPlayerCharacter* Player)
{
    const bool bPunch = Attack == EARWardenAttack::Punch;
    const FVector Contact = Footprint.Center + Footprint.Forward * (Footprint.Radius * .7f) + FVector(0, 0, 12.f);
    AARImpactEffect::Spawn(this, Contact, 0.f, bPunch ? PunchWarning : SweepWarning);
    if (Footprint.Contains2D(Player->GetActorLocation()) &&
        FMath::Abs(Player->GetActorLocation().Z - GetActorLocation().Z) < 150.f && ClearSight(Player))
        UGameplayStatics::ApplyDamage(Player, Damage, GetController(), this, nullptr);
}

void AARBoss::Tick(float DeltaSeconds)
{
    // The Warden owns its attack cadence independently of ordinary enemies.
    ACharacter::Tick(DeltaSeconds);
    auto* Player = Cast<AARPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    const auto* State = GetRun(this);
    const bool bDungeon = State && State->Phase == EARRunPhase::InDungeon;
    if (Health->bDead || !Player || !Player->CanPlay() || (bCasting && !bDungeon))
    {
        CancelAttack();
        GetCharacterMovement()->StopMovementImmediately();
        return;
    }
    const float Now = GetWorld()->GetTimeSeconds();
    if (Attack != EARWardenAttack::None)
    {
        if (Now < ImpactAt)
        {
            Telegraph->SetProgress((Now - WindupStartedAt) / (ImpactAt - WindupStartedAt));
            return;
        }
        if (bCasting)
        {
            if (auto* Zone = Blast.Get()) Zone->ResolveImpact();
        }
        else ResolveMelee(Player);
        Feedback->FinishWardenWindup();
        CancelAttack();
        return;
    }

    if (ProvokedPlayer.Get() != Player && !CanPursue(Player)) return;
    if (!ClearSight(Player)) { Pursue(Player, true); return; }
    const FVector Offset = Player->GetActorLocation() - GetActorLocation();
    SetActorRotation(FRotator(0, Offset.Rotation().Yaw, 0));
    const float Distance = Offset.Size();
    const bool bInSlamRange = bDungeon && Distance <= 1050.f;
    if (bInSlamRange)
        if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->RefreshWardenEncounter(*this, Now);
    if (bInSlamRange && Now >= NextCastAt) StartAttack(EARWardenAttack::Slam, Player, Now);
    else if (Distance > 210.f) Pursue(Player, true);
    else if (Now >= NextAttackAt) StartAttack(bNextPunch ? EARWardenAttack::Punch : EARWardenAttack::Sweep, Player, Now);
}

void AARBoss::Died()
{
    CancelAttack();
    if (auto* State = GetRun(this)) { State->bBossDefeated = true; State->OnChanged.Broadcast(); }
    Super::Died();
}

void AARBoss::EndPlay(const EEndPlayReason::Type Reason)
{
    CancelAttack();
    Super::EndPlay(Reason);
}

AARShop::AARShop()
{
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    RootComponent = Mesh;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Mesh->SetStaticMesh(Cube.Object);
    Mesh->SetRelativeScale3D(FVector(2.4f, 1.2f, 1.1f));
}
bool AARShop::CanTrade(AARPlayerCharacter* Player) const
{
    const auto* State = GetRun(this);
    if (!Player || !Player->CanPlay() || !State || State->Phase != EARRunPhase::InDungeon || FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) > 280) return false;
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ARShopSight), false, this);
    if (const auto* Counter = CounterCollision.Get()) Query.AddIgnoredComponent(Counter);
    return !GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + FVector(0, 0, 120), Player->GetActorLocation(), ECC_Visibility, Query) || Hit.GetActor() == Player;
}
bool AARShop::Purchase(AARPlayerCharacter* Player, int32 Offer)
{
    if (bProcessing || !CanTrade(Player) || !Player->bShopOpen || Player->ActiveShop != this) return false;
    TGuardValue<bool> Guard(bProcessing, true);
    auto* State = GetRun(this);
    bool bSuccess = false;
    if (Offer == 1 && PotionsSold < 5) { bSuccess = State->BuyPotion(Player->Inventory); if (bSuccess) ++PotionsSold; }
    if (Offer == 2 && UpgradesSold < 3) { bSuccess = State->BuyPower(Player); if (bSuccess) ++UpgradesSold; }
    Player->ShowNotice(bSuccess ? TEXT("Purchase complete") : TEXT("Cannot buy: check gold, stock or inventory space"));
    return bSuccess;
}
void AARShop::ResetStock() { PotionsSold = UpgradesSold = 0; }
void AARShop::SetCounterCollision(UPrimitiveComponent* Collision) { CounterCollision = Collision; }
