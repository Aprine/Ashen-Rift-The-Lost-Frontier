#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"
#include "../ARBranchWing.h"
#include "../AREnemyVariants.h"
#include "../ARHealthComponent.h"
#include "../ARMageEffects.h"
#include "../ARProfile.h"
#include "../ARProgression.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARHexerWarningTest, "AshenRift.Integration.HexerWarning",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
    enum class EStep { Town, Setup, Aim, CaptureCharge, Sidestep, OpposingSpells, ReturnToLane, PlaceCover, CheckCover,
        BlockedRelease, DefeatCaster };

    template <class T>
    T* FindSpellActor(UWorld& World)
    {
        for (TActorIterator<T> It(&World); It; ++It)
            if (!It->IsActorBeingDestroyed()) return *It;
        return nullptr;
    }

    class FTestHexerWarning : public IAutomationLatentCommand
    {
    public:
        explicit FTestHexerWarning(FAutomationTestBase& InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() > Timeout)
            {
                Test.AddError(FString::Printf(TEXT("Hexer warning test timed out at step %d"), static_cast<int32>(Step)));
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
                if (!Test.TestTrue(TEXT("Start the mixed-spell fixture in real Random Ruins as a Mage"),
                    Player->SelectClass(EARPlayerClass::Mage) &&
                    Mode->DepartTown(Player, AARPrototypeGameMode::RandomRuinsDeparture))) return true;
                Step = EStep::Setup;
                break;

            case EStep::Setup:
            {
                if (!World->GetMapName().EndsWith(TEXT("Map_RandomRuins")) || !Player->CanPlay() || Now < 1.1f) return false;
                for (TActorIterator<AARExpeditionBranchWing> It(World); It; ++It)
                    if (It->bStandalone && It->IsBuilt()) Room = It->Center(static_cast<int32>(EARBranchRoom::Junction));
                Mode->ClearRunActors();
                PositionPlayer(*Player, *PC, 0.f);
                Caster = World->SpawnActor<AARRangedEnemy>(AARRangedEnemy::StaticClass(),
                    Room + FVector(470, 0, 110), FRotator(0, 180, 0));
                if (!Test.TestNotNull(TEXT("Spawn Hexer"), Caster.Get())) return true;
                Warning = Caster->FindComponentByClass<UProceduralMeshComponent>();
                if (!Test.TestNotNull(TEXT("Hexer has a warning mesh"), Warning.Get())) return true;
                for (const FVector Offset : {FVector(170, 255, 110), FVector(25, 345, 110)})
                {
                    auto* Raider = World->SpawnActor<AAREnemy>(AAREnemy::StaticClass(), Room + Offset, FRotator(0, 205, 0));
                    if (!Test.TestNotNull(TEXT("Spawn the background melee enemy"), Raider)) return true;
                    Raider->SetActorTickEnabled(false);
                }
                if (bCapture)
                {
                    Camera = World->SpawnActor<ACameraActor>();
                    Camera->GetCameraComponent()->SetFieldOfView(58.f);
                    Frame(*PC, Room + FVector(-20, 0, 65), FVector(-230, -1030, 565));
                }
                Step = EStep::Aim;
                break;
            }

            case EStep::Aim:
                if (!Caster->bWindingAttack) return false;
                if (!Test.TestTrue(TEXT("A locked warning has ground arrows and no gameplay collision"),
                    Warning->IsVisible() && GroundBounds().IsValid &&
                    Warning->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
                    !FindSpellActor<AAREnemyBolt>(*World))) return true;
                FullLane = GroundBounds();
                HealthBefore = Player->Health->CurrentHealth;
                Player->UseSkill();
                WaitUntil = Now + .25f;
                Step = EStep::CaptureCharge;
                break;

            case EStep::CaptureCharge:
            {
                const auto* Charge = FindSpellActor<AARMageEffect>(*World);
                if (!Test.TestTrue(TEXT("The Hexer warning and violet player charge are visible in the same frame"),
                    Warning->IsVisible() && Charge && Charge->Kind() == EARMageEffect::Charge)) return true;
                Capture(TEXT("Hexer029_Charge.png"));
                Step = EStep::Sidestep;
                break;
            }

            case EStep::Sidestep:
                PositionPlayer(*Player, *PC, -205.f);
                WaitUntil = Now + .12f;
                Step = EStep::OpposingSpells;
                break;

            case EStep::OpposingSpells:
            {
                if (Caster->bWindingAttack)
                {
                    if (!Test.TestTrue(TEXT("Moving sideways does not retarget or move the ground arrows"),
                        GroundBounds().GetCenter().Equals(FullLane.GetCenter(), 5.f))) return true;
                    return false;
                }
                auto* Bolt = FindSpellActor<AAREnemyBolt>(*World);
                auto* Spell = FindSpellActor<AARSpell>(*World);
                if (!Bolt || !Spell || Bolt->GetActorLocation().X > Room.X + 265.f) return false;
                const auto* Trail = Bolt->FindComponentByClass<UProceduralMeshComponent>();
                if (!Test.TestTrue(TEXT("Both traveling spells coexist with a collision-free hostile trail"),
                    !Warning->IsVisible() && !Caster->AimLine->IsVisible() && Trail &&
                    Trail->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
                    FMath::IsNearlyEqual(Bolt->Collision->GetScaledSphereRadius(), 14.f) &&
                    FMath::IsNearlyEqual(Bolt->GetActorLocation().Y, Room.Y, 6.f) &&
                    Spell->GetActorLocation().Y < Room.Y - 140.f)) return true;
                Caster->SetActorTickEnabled(false);
                Capture(TEXT("Hexer029_OpposingSpells.png"));
                Step = EStep::ReturnToLane;
                break;
            }

            case EStep::ReturnToLane:
                if (FindSpellActor<AAREnemyBolt>(*World)) return false;
                if (!Test.TestEqual(TEXT("A sideways move avoids the locked bolt"), Player->Health->CurrentHealth, HealthBefore))
                    return true;
                PositionPlayer(*Player, *PC, 0.f);
                Caster->SetActorTickEnabled(true);
                Step = EStep::PlaceCover;
                break;

            case EStep::PlaceCover:
            {
                if (!Caster->bWindingAttack) return false;
                Wall = World->SpawnActor<AStaticMeshActor>(Room + FVector(0, 0, 145), FRotator::ZeroRotator);
                if (!Test.TestNotNull(TEXT("Spawn cover during the Hexer windup"), Wall.Get())) return true;
                auto* Mesh = Wall->GetStaticMeshComponent();
                Mesh->SetMobility(EComponentMobility::Movable);
                Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
                Mesh->SetCollisionProfileName(TEXT("BlockAll"));
                Mesh->SetCanEverAffectNavigation(false);
                Wall->SetActorScale3D(FVector(.38f, 2.6f, 3.f));
                WaitUntil = Now + .12f;
                Step = EStep::CheckCover;
                break;
            }

            case EStep::CheckCover:
            {
                const FBox Clipped = GroundBounds();
                if (!Test.TestTrue(TEXT("Cover clips the arrow lane on the caster's side"),
                    Caster->bWindingAttack && Clipped.IsValid && Clipped.Min.X > Room.X + 22.f &&
                    Clipped.GetSize().X < FullLane.GetSize().X * .65f)) return true;
                Step = EStep::BlockedRelease;
                break;
            }

            case EStep::BlockedRelease:
                if (Caster->bWindingAttack) return false;
                if (!Test.TestTrue(TEXT("A blocked cast clears the warning and never releases a projectile"),
                    !Warning->IsVisible() && !FindSpellActor<AAREnemyBolt>(*World))) return true;
                Wall->Destroy();
                Step = EStep::DefeatCaster;
                break;

            case EStep::DefeatCaster:
                if (!Caster->bWindingAttack) return false;
                Caster->Health->ReceiveDamage(1000.f);
                Test.TestFalse(TEXT("Death clears the warning immediately"), Warning.IsValid() && Warning->IsVisible());
                UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
                return true;
            }
            return false;
        }

    private:
        FBox GroundBounds() const
        {
            FBox Bounds(ForceInit);
            if (const auto* Section = Warning->GetProcMeshSection(0))
            {
                const auto Transform = Warning->GetComponentTransform();
                for (const FProcMeshVertex& Vertex : Section->ProcVertexBuffer)
                {
                    const FVector Position = Transform.TransformPosition(Vertex.Position);
                    if (Position.Z < Room.Z + 40.f) Bounds += Position;
                }
            }
            return Bounds;
        }

        void PositionPlayer(AARPlayerCharacter& Player, APlayerController& PC, float Y) const
        {
            Player.GetCharacterMovement()->StopMovementImmediately();
            Player.SetActorLocationAndRotation(Room + FVector(-485, Y, 105.f), FRotator::ZeroRotator, false,
                nullptr, ETeleportType::TeleportPhysics);
            PC.SetControlRotation(FRotator::ZeroRotator);
        }

        void Frame(APlayerController& PC, FVector Focus, FVector Offset) const
        {
            Camera->SetActorLocationAndRotation(Focus + Offset, (-Offset).Rotation());
            PC.SetViewTarget(Camera.Get());
        }

        void Capture(const TCHAR* File) const
        {
            if (bCapture) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / File, false, false);
        }

        FAutomationTestBase& Test;
        const double Timeout = FPlatformTime::Seconds() + 60.;
        const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("ARCaptureHexerWarning"));
        EStep Step = EStep::Town;
        TWeakObjectPtr<AARRangedEnemy> Caster;
        TWeakObjectPtr<UProceduralMeshComponent> Warning;
        TWeakObjectPtr<AStaticMeshActor> Wall;
        TWeakObjectPtr<ACameraActor> Camera;
        FVector Room = FVector::ZeroVector;
        FBox FullLane{ForceInit};
        float WaitUntil = 0.f;
        float HealthBefore = 0.f;
    };
}

bool FARHexerWarningTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")))
    {
        AddError(TEXT("Use Map_Hub -game -ARTestProfile -ARExpeditionSeed=9."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FTestHexerWarning(*this));
    return true;
}
#endif
