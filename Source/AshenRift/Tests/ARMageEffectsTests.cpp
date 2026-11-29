#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"
#include "../ARBranchWing.h"
#include "../ARHealthComponent.h"
#include "../ARMageEffects.h"
#include "../ARProfile.h"
#include "../ARProgression.h"
#include "../ARPrototype.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARMageEffectsTest, "AshenRift.Integration.MageEffects",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
    enum class EStep { Town, Setup, ReleaseBasic, ObserveBolt, BasicHit, BurstCharge, BurstFlight, BurstFraming, BurstHit, Finish };

    class FTestMageEffects : public IAutomationLatentCommand
    {
    public:
        explicit FTestMageEffects(FAutomationTestBase& InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() > Timeout)
            {
                Test.AddError(FString::Printf(TEXT("Mage effects test timed out at step %d"), static_cast<int32>(Step)));
                return true;
            }
            UWorld* World = nullptr;
            for (const auto& Context : GEngine->GetWorldContexts())
                if (Context.WorldType == EWorldType::Game) World = Context.World();
            auto* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
            auto* Player = PC ? Cast<AARPlayerCharacter>(PC->GetPawn()) : nullptr;
            auto* State = World ? World->GetGameInstance<UARRunGameInstance>() : nullptr;
            auto* Mode = World ? World->GetAuthGameMode<AARPrototypeGameMode>() : nullptr;
            if (!Player || !Mode || !State || !State->Profile ||
                !State->GetProfileSlot().StartsWith(TEXT("AshenRift_Automation_"))) return false;
            const float Now = World->GetTimeSeconds();
            if (Now < WaitUntil || FScreenshotRequest::IsScreenshotRequested()) return false;

            switch (Step)
            {
            case EStep::Town:
                if (!Mode->IsExpeditionTown() || !Player->IsAtCamp()) return false;
                State->Profile->bCompletedFirstRuinsGuide = true;
                if (!Test.TestTrue(TEXT("Start a real Ruins run as the mage"), Player->SelectClass(EARPlayerClass::Mage) &&
                    Mode->DepartTown(Player, AARPrototypeGameMode::RandomRuinsDeparture))) return true;
                Step = EStep::Setup;
                break;

            case EStep::Setup:
            {
                if (!World->GetMapName().EndsWith(TEXT("Map_RandomRuins")) || !Player->CanPlay() || Now < 1.1f) return false;
                for (TActorIterator<AARExpeditionBranchWing> It(World); It; ++It)
                    if (It->bStandalone && It->IsBuilt()) Room = It->Center(static_cast<int32>(EARBranchRoom::Junction));
                Mode->ClearRunActors();
                Player->GetCharacterMovement()->StopMovementImmediately();
                Player->SetActorLocationAndRotation(Room + FVector(-440, 0, 105), FRotator::ZeroRotator,
                    false, nullptr, ETeleportType::TeleportPhysics);
                PC->SetControlRotation(FRotator::ZeroRotator);

                for (const FVector& Offset : {FVector(500, 0, 110), FVector(465, 154, 110)})
                {
                    auto* Enemy = World->SpawnActor<AAREnemy>(Mode->EnemyClass.Get(), Room + Offset, FRotator(0, 180, 0));
                    if (!Test.TestNotNull(TEXT("Spawn the reference enemies"), Enemy)) return true;
                    Enemy->SetActorTickEnabled(false);
                    Enemy->Health->MaxHealth = 100;
                    Enemy->Health->ResetHealth();
                    Targets.Add(Enemy);
                }
                if (bCapture)
                {
                    Camera = World->SpawnActor<ACameraActor>();
                    Camera->GetCameraComponent()->SetFieldOfView(59.f);
                    PositionCamera(*PC, Room + FVector(-55, 0, 116), FVector(-220, -930, 520));
                }
                Player->UseSkill();
                if (!Test.TestTrue(TEXT("A staff windup creates a charge effect before firing"),
                    FindEffect(World, EARMageEffect::Charge) && !FindSpell(World))) return true;
                Player->Health->ReceiveDamage(1.f);
                if (!Test.TestTrue(TEXT("A hit cancels the charge and spends no mana"),
                    !FindEffect(World, EARMageEffect::Charge) && FMath::IsNearlyEqual(Player->Mana, 100.f))) return true;
                Player->ShowNotice(FString());
                WaitUntil = Now + .55f;
                Step = EStep::ReleaseBasic;
                break;
            }

            case EStep::ReleaseBasic:
                if (!Test.TestTrue(TEXT("The interrupted cast never launches later"), !FindSpell(World))) return true;
                Player->Attack();
                Step = EStep::ObserveBolt;
                break;

            case EStep::ObserveBolt:
            {
                auto* Spell = FindSpell(World);
                if (!Spell || Spell->GetActorLocation().X < Room.X - 100.f) return false;
                auto* Mesh = Spell->FindComponentByClass<UProceduralMeshComponent>();
                const auto* Section = Mesh ? Mesh->GetProcMeshSection(0) : nullptr;
                if (!Test.TestTrue(TEXT("Bolt visuals are present while its original 16 cm collision is used"),
                    Section && Section->ProcIndexBuffer.Num() > 0 &&
                    Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
                    FMath::IsNearlyEqual(Spell->Collision->GetScaledSphereRadius(), 16.f))) return true;
                Capture(TEXT("Mage028_Bolt.png"));
                Step = EStep::BasicHit;
                break;
            }

            case EStep::BasicHit:
                if (!FindEffect(World, EARMageEffect::Impact) || FindSpell(World)) return false;
                if (!Test.TestTrue(TEXT("The basic spell damages only the first enemy"),
                    Targets[0]->Health->CurrentHealth == 82.f && Targets[1]->Health->CurrentHealth == 100.f)) return true;
                Player->ShowNotice(FString());
                if (bCapture) PositionCamera(*PC, Room + FVector(-390, 0, 97), FVector(270, -515, 350));
                Player->UseSkill();
                WaitUntil = Now + .24f;
                Step = EStep::BurstCharge;
                break;

            case EStep::BurstCharge:
                if (!Test.TestTrue(TEXT("Burst uses a pre-release charge"), FindEffect(World, EARMageEffect::Charge) && !FindSpell(World)))
                    return true;
                Capture(TEXT("Mage028_Charge.png"));
                Step = EStep::BurstFlight;
                break;

            case EStep::BurstFlight:
            {
                if (bCapture && !bFlightCamera)
                {
                    bFlightCamera = true;
                    PositionCamera(*PC, Room + FVector(-55, 0, 116), FVector(-220, -930, 520));
                }
                auto* Spell = FindSpell(World);
                if (Spell && Spell->GetActorLocation().X > Room.X - 125.f)
                {
                    if (!Test.TestTrue(TEXT("The enhanced projectile preserves its area and 26 cm collision"),
                        Spell->BurstRadius == 230.f && FMath::IsNearlyEqual(Spell->Collision->GetScaledSphereRadius(), 26.f)))
                        return true;
                    Capture(TEXT("Mage028_BurstFlight.png"));
                    Step = EStep::BurstFraming;
                }
                break;
            }

            case EStep::BurstFraming:
                if (bCapture) PositionCamera(*PC, Room + FVector(423, 60, 82), FVector(-490, -720, 660));
                Step = EStep::BurstHit;
                break;

            case EStep::BurstHit:
                if (FindSpell(World)) return false;
                if (!Test.TestTrue(TEXT("Burst applies the original 45 damage to both targets"),
                    FindEffect(World, EARMageEffect::Impact) && Targets[0]->Health->CurrentHealth == 37.f &&
                    Targets[1]->Health->CurrentHealth == 55.f)) return true;
                WaitUntil = Now + .18f;
                Step = EStep::Finish;
                break;

            case EStep::Finish:
                if (!bImpactCapture)
                {
                    bImpactCapture = true;
                    Capture(TEXT("Mage028_Burst.png"));
                    WaitUntil = Now + .6f;
                    return false;
                }
                Test.TestFalse(TEXT("Transient spell visuals expire"),
                    bool(TActorIterator<AARMageEffect>(World)));
                UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
                return true;
            }
            return false;
        }

    private:
        static AARMageEffect* FindEffect(UWorld* World, EARMageEffect Kind)
        {
            for (TActorIterator<AARMageEffect> It(World); It; ++It)
                if (!It->IsActorBeingDestroyed() && It->Kind() == Kind) return *It;
            return nullptr;
        }

        static AARSpell* FindSpell(UWorld* World)
        {
            for (TActorIterator<AARSpell> It(World); It; ++It)
                if (!It->IsActorBeingDestroyed()) return *It;
            return nullptr;
        }

        void PositionCamera(APlayerController& PC, FVector Focus, FVector Offset)
        {
            Camera->SetActorLocationAndRotation(Focus + Offset, (-Offset).Rotation());
            PC.SetViewTarget(Camera.Get());
        }

        void Capture(const TCHAR* File) const
        {
            if (bCapture)
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / File, false, false);
        }

        FAutomationTestBase& Test;
        EStep Step = EStep::Town;
        TArray<TWeakObjectPtr<AAREnemy>> Targets;
        TWeakObjectPtr<ACameraActor> Camera;
        FVector Room = FVector::ZeroVector;
        const double Timeout = FPlatformTime::Seconds() + 60.;
        float WaitUntil = 0.f;
        const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("ARCaptureMageVFX"));
        bool bImpactCapture = false;
        bool bFlightCamera = false;
    };
}

bool FARMageEffectsTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")))
    {
        AddError(TEXT("Use Map_Hub -game -ARTestProfile -ARExpeditionSeed=9."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FTestMageEffects(*this));
    return true;
}
#endif
