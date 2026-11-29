#include "ARRuinsAltar.h"

#include "ARBranchWing.h"
#include "ARCombatFeedback.h"
#include "ARHealthComponent.h"
#include "ARPrototype.h"
#include "ARRunGameInstance.h"
#include "ARWardenTelegraph.h"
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
    constexpr float InteractionRadius = 180.f;
    const FLinearColor PulseColor(1.f, .29f, .07f);
}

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
    Glow->SetLightColor(PulseColor);
    Glow->SetCastShadows(false);

    Warning = CreateDefaultSubobject<UARWardenTelegraph>(TEXT("PulseWarning"));
    Warning->SetupAttachment(RootComponent);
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
    return IsNearby(Player) || (IsCharging() && IsWithin(Player, PulseRadius));
}

float AARRuinsAltar::SecondsRemaining() const
{
    return FMath::Max(0.f, ChargingUntil - GetWorld()->GetTimeSeconds());
}

FString AARRuinsAltar::Prompt() const
{
    if (bSpent) return TEXT("余烬机关 · 奖励已领取");
    if (IsCharging())
        return FString::Printf(TEXT("冲击 %.1f 秒 · 冲击时留在圈内且存活可领奖 · 可闪避"), SecondsRemaining());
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
        Player->ShowNotice(Prompt());
        return false;
    }

    FARWardenFootprint Footprint;
    Footprint.Center = GetActorLocation();
    Footprint.Radius = PulseRadius;
    if (!Warning->Show(Footprint, PulseColor, Player))
    {
        Player->ShowNotice(TEXT("无法显示冲击范围，机关暂不可用"));
        return false;
    }
    Activator = Player;
    ChargingUntil = GetWorld()->GetTimeSeconds() + ChargeSeconds;
    SetActorTickEnabled(true);
    if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(EARFeedbackCue::Charge, GetActorLocation());
    return true;
}

void AARRuinsAltar::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* State = GetWorld()->GetGameInstance<UARRunGameInstance>();
    if (!Activator.IsValid() || !State || State->Phase != EARRunPhase::InDungeon)
    {
        FinishCharge();
        return;
    }
    const float TimeLeft = SecondsRemaining();
    if (TimeLeft > 0.f)
    {
        Warning->SetProgress(1.f - TimeLeft / ChargeSeconds);
        return;
    }
    Resolve();
}

void AARRuinsAltar::FinishCharge()
{
    Warning->Hide();
    ChargingUntil = 0.f;
    Activator.Reset();
    SetActorTickEnabled(false);
}

void AARRuinsAltar::Resolve()
{
    auto* Player = Activator.Get();
    FinishCharge();
    AARImpactEffect::Spawn(this, GetActorLocation() + FVector(0, 0, 35), 0, PulseColor);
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
        Glow->SetVisibility(false);
        Player->ShowNotice(FString::Printf(TEXT("余烬机关 · 获得 %d 枚符文 · 撤离后入库"), BonusRunes));
    }
}
