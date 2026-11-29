#include "ARRuinsAltar.h"

#include "ARBranchWing.h"
#include "ARCombatFeedback.h"
#include "ARHealthComponent.h"
#include "ARPrototype.h"
#include "ARRunGameInstance.h"
#include "ARSpellMesh.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float ChargeSeconds = 2.f;
    constexpr float FinalCueSeconds = .5f;
    constexpr float PulseSeconds = .42f;
    constexpr float InteractionRadius = 180.f;
    constexpr float PromptRadius = AARRuinsAltar::PulseRadius + 145.f;
    const FLinearColor Ember(1.f, .025f, .015f);
    const FLinearColor HotEmber(1.f, .29f, .05f);
    const FLinearColor Soot(.10f, .012f, .024f);
    using ARSpellMesh::Alpha;
    using ARSpellMesh::FMesh;
}

constexpr float AARRuinsAltar::PulseRadius;

AARRuinsAltar::AARRuinsAltar()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Altar"));

    Plate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plate"));
    Plate->SetupAttachment(RootComponent);
    Plate->SetRelativeLocation(FVector(0, 0, 22));
    Plate->SetRelativeScale3D(FVector(1.55f, 1.55f, .12f));
    Plate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Plate->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Stone(TEXT("/Game/AshenRift/Materials/M_Gold.M_Gold"));
    Plate->SetStaticMesh(Cylinder.Object);
    Plate->SetMaterial(0, Stone.Object);

    Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
    Glow->SetupAttachment(RootComponent);
    Glow->SetRelativeLocation(FVector(0, 0, 80));
    Glow->SetAttenuationRadius(400.f);
    Glow->SetIntensity(500.f);
    Glow->SetLightColor(HotEmber);
    Glow->SetCastShadows(false);

    Warning = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("EmberPattern"));
    ARSpellMesh::Configure(*Warning, RootComponent);
    Warning->SetVisibility(false);
}

void AARRuinsAltar::Configure(AARBranchCache* InChest, int32 Tier)
{
    Chest = InChest;
    BonusRunes = FMath::Clamp(Tier, 1, UARRunGameInstance::MaxExpeditionTier);
    Damage = 16.f + 4.f * BonusRunes;
}

bool AARRuinsAltar::HasClaimedBaseReward() const
{
    const auto* Cache = Chest.Get();
    return Cache && Cache->IsClaimed();
}

bool AARRuinsAltar::IsWithin(const AARPlayerCharacter* Player, float Radius) const
{
    if (!IsValid(Player) || !Player->CanPlay()) return false;
    const FVector Offset = Player->GetActorLocation() - GetActorLocation();
    const float FootHeight = Offset.Z - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    return FMath::Abs(FootHeight) <= 150.f && Offset.SizeSquared2D() <= FMath::Square(Radius);
}

bool AARRuinsAltar::IsNearby(const AARPlayerCharacter* Player) const
{
    return IsWithin(Player, InteractionRadius);
}

bool AARRuinsAltar::ShowsPrompt(const AARPlayerCharacter* Player) const
{
    return IsWithin(Player, IsCharging() ? PromptRadius : InteractionRadius);
}

float AARRuinsAltar::SecondsRemaining() const
{
    return FMath::Max(0.f, ChargingUntil - GetWorld()->GetTimeSeconds());
}

FString AARRuinsAltar::Prompt(const AARPlayerCharacter* Player) const
{
    if (bSpent) return TEXT("余烬机关 · 奖励已领取");
    if (IsCharging())
        return FString::Printf(TEXT("余烬冲击 %.1f 秒 · %s"), SecondsRemaining(),
            IsWithin(Player, PulseRadius) ? TEXT("圈内 · 留圈可领奖 · [Shift] 闪避") : TEXT("圈外安全 · 留在圈外可避开冲击"));
    if (!HasClaimedBaseReward()) return TEXT("余烬机关 · 先领取符文库宝箱");
    return FString::Printf(TEXT("[E] 启动余烬机关 · %.0f 秒后冲击 %.0f 点 · 奖励 %d 枚符文"),
        ChargeSeconds, Damage, BonusRunes);
}

FString AARRuinsAltar::MapStatus() const
{
    if (bSpent) return TEXT("余烬机关 · 奖励已领取");
    return FString::Printf(TEXT("可选余烬机关 · 额外 %d 枚符文 · %.0f 点冲击"),
        BonusRunes, Damage);
}

bool AARRuinsAltar::Activate(AARPlayerCharacter* Player)
{
    const auto* State = GetWorld()->GetGameInstance<UARRunGameInstance>();
    if (!IsNearby(Player) || !State || State->Phase != EARRunPhase::InDungeon) return false;
    if (bSpent || IsCharging() || !HasClaimedBaseReward())
    {
        Player->ShowNotice(Prompt(Player));
        return false;
    }

    if (!Warning->GetMaterial(0))
    {
        Player->ShowNotice(TEXT("无法显示冲击范围，机关暂不可用"));
        return false;
    }
    FCollisionQueryParams FloorQuery(SCENE_QUERY_STAT(AREmberWarningFloor), false, this);
    FloorQuery.AddIgnoredActor(Player);
    FHitResult Floor;
    const FVector Origin = GetActorLocation();
    // The modular room has a single walkable plane under its raised decorative tiles.
    FloorOffset = 14.f;
    if (GetWorld()->LineTraceSingleByChannel(Floor, Origin + FVector(0, 0, 70), Origin - FVector(0, 0, 70),
        ECC_Visibility, FloorQuery) && Floor.ImpactNormal.Z > .65f)
        FloorOffset += Floor.ImpactPoint.Z - Origin.Z;
    Activator = Player;
    ChargingUntil = GetWorld()->GetTimeSeconds() + ChargeSeconds;
    PulseEndsAt = 0.f;
    bFinalCuePlayed = false;
    DrawCharge(0.f);
    Warning->SetVisibility(true);
    Glow->SetVisibility(true);
    SetActorTickEnabled(true);
    if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(EARFeedbackCue::Charge, GetActorLocation());
    return true;
}

void AARRuinsAltar::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* State = GetWorld()->GetGameInstance<UARRunGameInstance>();
    if (!State || State->Phase != EARRunPhase::InDungeon ||
        (IsCharging() && (!Activator.IsValid() || !Activator->CanPlay())))
    {
        FinishCharge();
        HideWarning();
        return;
    }
    if (!IsCharging())
    {
        const float PulseLeft = PulseEndsAt - GetWorld()->GetTimeSeconds();
        if (PulseLeft > 0.f)
            DrawPulse(1.f - PulseLeft / PulseSeconds);
        else
            HideWarning();
        return;
    }
    const float TimeLeft = SecondsRemaining();
    if (TimeLeft > 0.f)
    {
        if (TimeLeft <= FinalCueSeconds && !bFinalCuePlayed)
        {
            bFinalCuePlayed = true;
            if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(EARFeedbackCue::Click, GetActorLocation());
        }
        DrawCharge(1.f - TimeLeft / ChargeSeconds);
        return;
    }
    Resolve();
}

void AARRuinsAltar::FinishCharge()
{
    ChargingUntil = 0.f;
    Activator.Reset();
}

void AARRuinsAltar::HideWarning()
{
    PulseEndsAt = 0.f;
    Warning->SetVisibility(false);
    Glow->SetIntensity(500.f);
    Glow->SetVisibility(!bSpent);
    SetActorTickEnabled(false);
}

void AARRuinsAltar::DrawCharge(float Progress)
{
    const FVector Floor(0, 0, FloorOffset);
    const FVector X = FVector::ForwardVector, Y = FVector::RightVector;
    const float Urgency = FMath::Clamp((Progress - .75f) * 4.f, 0.f, 1.f);
    FMesh Pattern;
    Pattern.Arc(Floor, X, Y, PulseRadius, 16.f, 0.f, 360.f, Alpha(Soot, .95f));
    Pattern.Arc(Floor + FVector(0, 0, .6f), X, Y, PulseRadius - 3.f, 7.f, 0.f, 360.f,
        Alpha(FMath::Lerp(Ember, HotEmber, Urgency * .45f), .88f + Urgency * .12f));
    for (int32 Index = 0; Index < 12; ++Index)
    {
        const FVector Along = X.RotateAngleAxis(30.f * Index, FVector::UpVector);
        const FVector Across = FVector::CrossProduct(FVector::UpVector, Along);
        const FVector Mark = Floor + Along * (PulseRadius - 19.f);
        const FVector Tip = Mark - Along * (12.f + Urgency * 8.f);
        Pattern.Quad(Mark - Across * 12.f, Mark + Across * 12.f, Tip, Tip,
            Alpha(Ember, .90f), Alpha(HotEmber, .90f));
    }
    Pattern.Arc(Floor, X, Y, 111.f, 11.f, 0.f, 360.f, Alpha(Soot, .84f));
    if (Progress > 0.f)
        Pattern.Arc(Floor + FVector(0, 0, .6f), X, Y, 109.f, 7.f, 0.f, Progress * 360.f,
            Alpha(HotEmber, .98f));
    Pattern.Draw(*Warning);
    Glow->SetIntensity(FMath::Lerp(500.f, 920.f, Progress));
}

void AARRuinsAltar::DrawPulse(float Progress)
{
    const FVector Floor(0, 0, FloorOffset);
    const FVector X = FVector::ForwardVector, Y = FVector::RightVector;
    const float Radius = FMath::Lerp(92.f, PulseRadius, 1.f - FMath::Square(1.f - Progress));
    const float Fade = 1.f - Progress;
    FMesh Pattern;
    Pattern.Arc(Floor, X, Y, PulseRadius, 12.f, 0.f, 360.f, Alpha(Soot, .74f * Fade));
    Pattern.Arc(Floor + FVector(0, 0, .8f), X, Y, Radius, 20.f, 0.f, 360.f, Alpha(Ember, Fade));
    Pattern.Arc(Floor + FVector(0, 0, 1.2f), X, Y, Radius - 2.f, 5.f, 0.f, 360.f, Alpha(HotEmber, Fade));
    for (int32 Index = 0; Index < 12; ++Index)
    {
        const FVector Along = X.RotateAngleAxis(15.f + 30.f * Index, FVector::UpVector);
        const FVector Side = FVector::CrossProduct(FVector::UpVector, Along);
        const float Height = 26.f + (56.f + 13.f * (Index % 3)) * Progress;
        const FVector Tip = Floor + Along * (Radius - 18.f) + FVector::UpVector * Height;
        Pattern.Streak(Tip, Tip - Along * 25.f - FVector::UpVector * 22.f, Side, 3.5f, Alpha(HotEmber, Fade), 0.f);
    }
    Pattern.Draw(*Warning);
    Glow->SetIntensity(1450.f * Fade * Fade + (bSpent ? 0.f : 500.f));
}

void AARRuinsAltar::Resolve()
{
    auto* Player = Activator.Get();
    FinishCharge();
    PulseEndsAt = GetWorld()->GetTimeSeconds() + PulseSeconds;
    DrawPulse(0.f);
    AARImpactEffect::Spawn(this, GetActorLocation() + FVector(0, 0, 35), 0, HotEmber);
    if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(EARFeedbackCue::Blast, GetActorLocation());
    if (!IsWithin(Player, PulseRadius))
    {
        if (IsValid(Player) && Player->CanPlay()) Player->ShowNotice(TEXT("已避开余烬冲击 · 可重新启动机关"));
        return;
    }

    // Lock activation while damage or currency events notify their listeners.
    bSpent = true;
    Player->Health->ReceiveDamage(Damage);
    auto* State = GetWorld()->GetGameInstance<UARRunGameInstance>();
    bSpent = Player->CanPlay() && State->AddCurrency(0, BonusRunes);
    if (bSpent)
    {
        Player->ShowNotice(FString::Printf(TEXT("余烬机关 · 获得 %d 枚符文 · 撤离后入库"), BonusRunes));
    }
}
