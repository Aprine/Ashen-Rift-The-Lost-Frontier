#include "ARRuinsTreatment.h"

#include "ARCombatFeedback.h"
#include "ARHealthComponent.h"
#include "ARPrototype.h"
#include "ARRunGameInstance.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

AARRuinsTreatment::AARRuinsTreatment()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("TreatmentStation"));
    auto* Table = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MedicineTable"));
    Table->SetupAttachment(RootComponent);
    Table->SetRelativeRotation(FRotator(0, 0, 90));
    Table->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Table->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT(
        "/Game/Environments/KayKitDungeon/Meshes/Props/SM_table_medium_tablecloth_decorated_B.SM_table_medium_tablecloth_decorated_B"));
    Table->SetStaticMesh(Mesh.Object);

    auto* TableCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("MedicineTableCollision"));
    TableCollision->SetupAttachment(RootComponent);
    TableCollision->SetGenerateOverlapEvents(false);
    if (const auto* TableMesh = Table->GetStaticMesh())
    {
        const FBox Bounds = TableMesh->GetBoundingBox().TransformBy(Table->GetRelativeTransform());
        TableCollision->SetRelativeLocation(Bounds.GetCenter());
        TableCollision->SetBoxExtent(Bounds.GetExtent());
        TableCollision->SetCollisionProfileName(TEXT("BlockAll"));
    }
    else TableCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("SuppliesLight"));
    Glow->SetupAttachment(RootComponent);
    Glow->SetRelativeLocation(FVector(0, 0, 150));
    Glow->SetAttenuationRadius(340.f);
    Glow->SetIntensity(380.f);
    Glow->SetLightColor(FLinearColor(.3f, 1.f, .72f));
    Glow->SetCastShadows(false);
}

bool AARRuinsTreatment::IsNearby(const AARPlayerCharacter* Player) const
{
    if (!IsValid(Player) || !Player->CanPlay()) return false;
    const FVector Offset = Player->GetActorLocation() - GetActorLocation();
    const float Feet = Offset.Z - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    return FMath::Abs(Feet) <= 150.f && Offset.SizeSquared2D() <= FMath::Square(185.f);
}

float AARRuinsTreatment::RestorableHealth(const AARPlayerCharacter& Player)
{
    return FMath::Clamp(Player.Health->MaxHealth - Player.Health->CurrentHealth, 0.f,
        UARRunGameInstance::TreatmentHealth);
}

FString AARRuinsTreatment::MapStatus(const AARPlayerCharacter* Player) const
{
    if (bUsed) return TEXT("药房治疗 · 本局已使用");
    FString Status = FString::Printf(TEXT("药房治疗 · %d 本局金币 · 最多恢复 %.0f 生命 · 限一次"),
        UARRunGameInstance::TreatmentPrice, UARRunGameInstance::TreatmentHealth);
    if (!Player) return Status;
    const float Health = RestorableHealth(*Player);
    const auto* State = GetWorld()->GetGameInstance<UARRunGameInstance>();
    if (Health <= 0.f) Status += TEXT(" · 满血");
    else if (State && State->RunGold < UARRunGameInstance::TreatmentPrice) Status += TEXT(" · 金币不足");
    else Status += FString::Printf(TEXT(" · 可恢复 %.1f"), Health);
    return Status;
}

FString AARRuinsTreatment::Prompt(const AARPlayerCharacter* Player) const
{
    if (bUsed) return MapStatus();
    if (Player->Health->CurrentHealth >= Player->Health->MaxHealth)
        return TEXT("药房治疗 · 当前生命已满");
    const auto* State = GetWorld()->GetGameInstance<UARRunGameInstance>();
    if (!State || State->RunGold < UARRunGameInstance::TreatmentPrice)
        return FString::Printf(TEXT("药房治疗 · 需要 %d 本局金币"), UARRunGameInstance::TreatmentPrice);
    const float Restorable = RestorableHealth(*Player);
    return FString::Printf(TEXT("[E] 药房治疗 · 花费 %d 金币 · 恢复 %.1f 生命"),
        UARRunGameInstance::TreatmentPrice, Restorable);
}

bool AARRuinsTreatment::Treat(AARPlayerCharacter* Player)
{
    auto* State = GetWorld()->GetGameInstance<UARRunGameInstance>();
    if (!IsNearby(Player) || !State || State->Phase != EARRunPhase::InDungeon) return false;
    if (bUsed)
    {
        Player->ShowNotice(Prompt(Player));
        return false;
    }

    // Keep the offer locked while health and currency notify UI listeners.
    bUsed = true;
    const float Restored = State->BuyFieldTreatment(Player);
    bUsed = Restored > 0.f;
    if (!bUsed)
    {
        Player->ShowNotice(Prompt(Player));
        return false;
    }

    Glow->SetVisibility(false);
    if (auto* Audio = UARFeedbackSubsystem::Get(this)) Audio->PlayCue(EARFeedbackCue::Heal, Player->GetActorLocation());
    Player->ShowNotice(FString::Printf(TEXT("药房治疗 · 已恢复 %.1f 生命 · 花费 %d 金币"),
        Restored, UARRunGameInstance::TreatmentPrice));
    return true;
}
