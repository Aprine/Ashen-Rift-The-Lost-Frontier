#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "../ARBranchWing.h"
#include "../ARHealthComponent.h"
#include "../ARProfile.h"
#include "../ARProgression.h"
#include "../ARPrototype.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARRegressionEdgeTest, "AshenRift.Integration.RegressionEdges",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
    void PlacePlayer(AARPlayerCharacter& Player, APlayerController& PC, FVector Location)
    {
        Player.GetCharacterMovement()->StopMovementImmediately();
        Player.SetActorLocationAndRotation(Location, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
        Player.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        PC.SetControlRotation(FRotator::ZeroRotator);
    }

    AActor* AddSolidBox(UWorld& World, FVector Center, FVector Extent)
    {
        auto* Actor = World.SpawnActor<AActor>();
        auto* Box = NewObject<UBoxComponent>(Actor);
        Actor->SetRootComponent(Box);
        Actor->AddInstanceComponent(Box);
        Box->SetWorldLocation(Center);
        Box->SetBoxExtent(Extent);
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->RegisterComponent();
        return Actor;
    }

    enum class EStage
    {
        Depart, FindBoss, WaitForSlam, CheckSlam, CastFromCover, BurstFromCover,
        AttackInOpen, CheckOpenAttack, TryUpperFloor, BeginAtPortal, LeaveViaUpperFloor,
        CheckCancelled, CheckSuccessful
    };

    class FARRegressionEdgesCommand : public IAutomationLatentCommand
    {
    public:
        explicit FARRegressionEdgesCommand(FAutomationTestBase& InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() > Timeout)
            {
                Test.AddError(FString::Printf(TEXT("Regression edge test timed out at stage %d (tier %d)"),
                    static_cast<int32>(Stage), Tier));
                return true;
            }
            UWorld* World = nullptr;
            for (const auto& Context : GEngine->GetWorldContexts())
                if (Context.WorldType == EWorldType::Game) World = Context.World();
            auto* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
            auto* Player = PC ? Cast<AARPlayerCharacter>(PC->GetPawn()) : nullptr;
            auto* Mode = World ? World->GetAuthGameMode<AARPrototypeGameMode>() : nullptr;
            auto* State = World ? World->GetGameInstance<UARRunGameInstance>() : nullptr;
            if (!Player || !Mode || !State || !State->Profile ||
                !State->GetProfileSlot().StartsWith(TEXT("AshenRift_Automation_"))) return false;
            const float Now = World->GetTimeSeconds();
            if (Now < WaitUntil) return false;

            switch (Stage)
            {
            case EStage::Depart:
                if (!Mode->IsExpeditionTown() || !Player->IsAtCamp()) return false;
                State->Profile->HighestExpeditionTier = 3;
                if (!Test.TestTrue(TEXT("Depart as a mage at the selected tier"), State->SelectExpeditionTier(Tier) &&
                    Player->SelectClass(EARPlayerClass::Mage) &&
                    Mode->DepartTown(Player, AARPrototypeGameMode::RandomRuinsDeparture))) return true;
                Stage = EStage::FindBoss;
                break;

            case EStage::FindBoss:
                if (!World->GetMapName().EndsWith(TEXT("Map_RandomRuins")) || Now < 1.f || !Player->CanPlay()) return false;
                for (TActorIterator<AARExpeditionBranchWing> It(World); It; ++It)
                    if (It->bStandalone && It->IsBuilt()) Wing = *It;
                for (TActorIterator<AAREnemy> It(World); It; ++It)
                    if (auto* Warden = Cast<AARBoss>(*It)) Boss = Warden;
                    else It->SetActorTickEnabled(false);
                if (!Test.TestTrue(TEXT("Find the real Ruins Boss"), Wing.IsValid() && Boss.IsValid() &&
                    State->ExpeditionTier == Tier)) return true;
                PlacePlayer(*Player, *PC, Wing->Center(static_cast<int32>(EARBranchRoom::Boss)) + FVector(-700, 0, 106));
                HealthBefore = Player->Health->CurrentHealth;
                Stage = EStage::WaitForSlam;
                break;

            case EStage::WaitForSlam:
                if (!Boss.IsValid() || !Boss->bCasting) return false;
                WaitUntil = Boss->WarningImpactAt() + .15f;
                Stage = EStage::CheckSlam;
                break;

            case EStage::CheckSlam:
            {
                const float ExpectedDamage = Tier == 1 ? 25.f : 29.f;
                Test.TestTrue(FString::Printf(TEXT("Tier %d slam removes %.0f health"), Tier, ExpectedDamage),
                    FMath::IsNearlyEqual(HealthBefore - Player->Health->CurrentHealth, ExpectedDamage, .1f));
                if (Tier == 1)
                {
                    Tier = 3;
                    Boss.Reset();
                    Wing.Reset();
                    Player->Health->ReceiveDamage(5000.f);
                    Player->ReturnOrRetry();
                    WaitUntil = 0.f;
                    Stage = EStage::Depart;
                    break;
                }
                WaitUntil = Now + .4f;
                Stage = EStage::CastFromCover;
                break;
            }

            case EStage::CastFromCover:
            {
                Mode->ClearRunActors();
                const FVector Origin = Wing->Center(static_cast<int32>(EARBranchRoom::Entry)) + FVector(0, 0, 106);
                PlacePlayer(*Player, *PC, Origin);
                Wall = AddSolidBox(*World, Origin + FVector(55, 0, 0), FVector(5, 140, 130));
                Target = World->SpawnActor<AAREnemy>(AAREnemy::StaticClass(), Origin + FVector(275, 0, 0), FRotator::ZeroRotator);
                FHitResult Sight;
                if (!Test.TestTrue(TEXT("A ten-centimetre solid wall stands between the mage and the target"),
                    Target.IsValid() && World->LineTraceSingleByChannel(Sight, Origin, Target->GetActorLocation(),
                        ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(ARRegressionWall), false, Player)) &&
                    Sight.GetActor() == Wall.Get())) return true;
                Target->SetActorTickEnabled(false);
                HealthBefore = Target->Health->CurrentHealth;
                Player->Attack();
                WaitUntil = Now + 1.1f;
                Stage = EStage::BurstFromCover;
                break;
            }

            case EStage::BurstFromCover:
                Test.TestEqual(TEXT("A basic bolt cannot hit through the wall"), Target->Health->CurrentHealth, HealthBefore);
                Player->UseSkill();
                WaitUntil = Now + 1.1f;
                Stage = EStage::AttackInOpen;
                break;

            case EStage::AttackInOpen:
                Test.TestEqual(TEXT("Arcane Burst cannot hit through the wall"), Target->Health->CurrentHealth, HealthBefore);
                Wall->Destroy();
                Player->Attack();
                WaitUntil = Now + 1.1f;
                Stage = EStage::CheckOpenAttack;
                break;

            case EStage::CheckOpenAttack:
                Test.TestTrue(TEXT("A basic bolt hits when the path is clear"), Target->Health->CurrentHealth < HealthBefore);
                Target->Destroy();
                for (TActorIterator<AARPortal> It(World); It; ++It)
                    if (!It->IsDeep()) Portal = *It;
                if (!Test.TestTrue(TEXT("Find the real blue portal"), Portal.IsValid())) return true;
                PortalLocation = Portal->GetActorLocation();
                AddSolidBox(*World, PortalLocation + FVector(0, 0, 285), FVector(125, 125, 12));
                PlacePlayer(*Player, *PC, PortalLocation + FVector(0, 0, 398));
                WaitUntil = Now + .2f;
                Stage = EStage::TryUpperFloor;
                break;

            case EStage::TryUpperFloor:
                Player->Interact();
                if (!Test.TestTrue(TEXT("The upper floor cannot start a channel"), State->Phase == EARRunPhase::InDungeon)) return true;
                PlacePlayer(*Player, *PC, PortalLocation + FVector(0, 0, 106));
                WaitUntil = Now + .2f;
                Stage = EStage::BeginAtPortal;
                break;

            case EStage::BeginAtPortal:
                Player->Interact();
                if (!Test.TestTrue(TEXT("The portal starts a channel on its own floor"), State->Phase == EARRunPhase::Extracting)) return true;
                Stage = EStage::LeaveViaUpperFloor;
                break;

            case EStage::LeaveViaUpperFloor:
                PlacePlayer(*Player, *PC, PortalLocation + FVector(0, 0, 398));
                WaitUntil = Now + .2f;
                Stage = EStage::CheckCancelled;
                break;

            case EStage::CheckCancelled:
                if (!Test.TestTrue(TEXT("Leaving vertically cancels the channel"), State->Phase == EARRunPhase::InDungeon)) return true;
                PlacePlayer(*Player, *PC, PortalLocation + FVector(0, 0, 106));
                Player->Interact();
                WaitUntil = Now + 3.3f;
                Stage = EStage::CheckSuccessful;
                break;

            case EStage::CheckSuccessful:
                Test.TestTrue(TEXT("Staying on the same floor successfully extracts"),
                    State->Phase == EARRunPhase::Result && State->Summary.bSuccess);
                UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
                return true;
            }
            return false;
        }

    private:
        FAutomationTestBase& Test;
        const double Timeout = FPlatformTime::Seconds() + 75.;
        EStage Stage = EStage::Depart;
        int32 Tier = 1;
        TWeakObjectPtr<AARExpeditionBranchWing> Wing;
        TWeakObjectPtr<AARBoss> Boss;
        TWeakObjectPtr<AAREnemy> Target;
        TWeakObjectPtr<AActor> Wall;
        TWeakObjectPtr<AARPortal> Portal;
        FVector PortalLocation = FVector::ZeroVector;
        float HealthBefore = 0.f;
        float WaitUntil = 0.f;
    };
}

bool FARRegressionEdgeTest::RunTest(const FString&)
{
    int32 Seed = 0;
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")) ||
        !FParse::Value(FCommandLine::Get(), TEXT("ARExpeditionSeed="), Seed) || Seed != 9)
    {
        AddError(TEXT("Use Map_Hub -game -ARTestProfile -ARExpeditionSeed=9."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FARRegressionEdgesCommand(*this));
    return true;
}
#endif
