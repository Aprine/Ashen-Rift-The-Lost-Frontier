#if WITH_DEV_AUTOMATION_TESTS
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "../ARGameWidget.h"
#include "../ARHealthComponent.h"
#include "../ARProfile.h"
#include "../ARProgression.h"
#include "../ARPrototype.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARDungeonSightTest, "AshenRift.Integration.DungeonSight",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
    class FCheckDungeonSight : public IAutomationLatentCommand
    {
    public:
        explicit FCheckDungeonSight(FAutomationTestBase& InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() > Deadline)
            {
                Test.AddError(FString::Printf(TEXT("Dungeon sight test timed out at step %d"), Step));
                return true;
            }
            UWorld* World = nullptr;
            for (const auto& Context : GEngine->GetWorldContexts())
                if (Context.WorldType == EWorldType::Game) World = Context.World();
            auto* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
            auto* Player = PC ? Cast<AARPlayerCharacter>(PC->GetPawn()) : nullptr;
            auto* HUD = PC ? Cast<AARPrototypeHUD>(PC->GetHUD()) : nullptr;
            auto* State = World ? World->GetGameInstance<UARRunGameInstance>() : nullptr;
            auto* Mode = World ? World->GetAuthGameMode<AARPrototypeGameMode>() : nullptr;
            if (!Player || !HUD || !HUD->GameUI || !State || !State->Profile || !Mode) return false;
            auto& UI = *HUD->GameUI;

            if (Step == 0)
            {
                if (!Mode->IsExpeditionTown() || !Player->IsAtCamp()) return false;
                if (!Test.TestTrue(TEXT("Run uses an isolated save"),
                    State->GetProfileSlot().StartsWith(TEXT("AshenRift_Automation_")))) return true;
                State->Profile->HighestExpeditionTier = 3;
                if (!Test.TestTrue(TEXT("Depart as a Mage at tier three"),
                    State->SelectExpeditionTier(3) && Player->SelectClass(EARPlayerClass::Mage) &&
                    Mode->DepartTown(Player, INDEX_NONE))) return true;
                ++Step;
                return false;
            }

            if (Step == 1)
            {
                if (State->Phase != EARRunPhase::InDungeon || World->GetTimeSeconds() < 1.25f) return false;
                if (!Test.TestTrue(TEXT("Seed 7869 draws Dungeon 2"),
                    World->GetMapName().EndsWith(TEXT("Map_Dungeon2")) && State->Seed == 7869 && State->ExpeditionTier == 3))
                    return true;
                for (TActorIterator<AAREnemy> It(World); It; ++It)
                {
                    if (auto* Found = Cast<AARBoss>(*It)) Boss = Found;
                    else
                    {
                        It->SetActorTickEnabled(false);
                        It->SetActorEnableCollision(false);
                    }
                }
                if (!Test.TestTrue(TEXT("The authored Warden and open door colliders are present"),
                    Boss.IsValid() && CheckDoors(*World, *Player))) return true;

                FVector From;
                if (!FindCastingPoint(*World, *Player, From))
                {
                    // The same alert rule must work from beyond detection even in a compact authored map.
                    Boss->DetectRange = 600.f;
                    if (!Test.TestTrue(TEXT("The arena has a clear shot with a complete path outside detection range"),
                        FindCastingPoint(*World, *Player, From))) return true;
                }
                const FVector To = Boss->GetActorLocation();
                const FRotator Aim = (To - From).GetSafeNormal2D().Rotation();
                Player->GetCharacterMovement()->StopMovementImmediately();
                Player->SetActorLocationAndRotation(From, Aim, false, nullptr, ETeleportType::TeleportPhysics);
                PC->SetControlRotation(Aim);
                const FVector Eye = From + FVector(0, 0, 55);
                auto* Camera = World->SpawnActor<ACameraActor>(Eye, (To - Eye).Rotation());
                const FVector Side = FVector::CrossProduct(FVector::UpVector, Aim.Vector());
                auto* Guard = World->SpawnActor<AAREnemy>(To + Side * 150, FRotator::ZeroRotator);
                if (!Test.TestTrue(TEXT("Can inspect both kinds of health bars"), Camera && Guard)) return true;
                Guard->SetActorTickEnabled(false);
                PC->SetViewTarget(Camera);
                PC->PlayerCameraManager->UpdateCamera(0.f);
                UI.Refresh();
                if (!Test.TestTrue(TEXT("Visible guard and Warden are eligible for health bars"),
                    UI.IsEnemyVisible(*Guard) && UI.LabelText(TEXT("HudBoss")).Contains(TEXT("灰烬守望者")))) return true;
                Camera->AddActorWorldRotation(FRotator(0, 180, 0));
                PC->PlayerCameraManager->UpdateCamera(0.f);
                UI.Refresh();
                if (!Test.TestTrue(TEXT("Turning away hides both health bars"),
                    !UI.IsEnemyVisible(*Guard) && UI.LabelText(TEXT("HudBoss")).IsEmpty())) return true;
                Camera->SetActorRotation((To - Eye).Rotation());
                PC->PlayerCameraManager->UpdateCamera(0.f);

                Cover = World->SpawnActor<AStaticMeshActor>(FMath::Lerp(From, To, .5f), Aim);
                auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
                if (!Test.TestTrue(TEXT("Can place a blocking door panel"), Cover.IsValid() && Cube)) return true;
                auto* Panel = Cover->GetStaticMeshComponent();
                Panel->SetMobility(EComponentMobility::Movable);
                Panel->SetStaticMesh(Cube);
                Panel->SetCollisionProfileName(TEXT("BlockAll"));
                Panel->SetCanEverAffectNavigation(false);
                Cover->SetActorScale3D(FVector(.4f, 4.f, 4.f));
                UI.Refresh();
                if (!Test.TestTrue(TEXT("A door panel hides both the projected guard and the Warden HUD"),
                    !UI.IsEnemyVisible(*Guard) && UI.LabelText(TEXT("HudBoss")).IsEmpty())) return true;
                Guard->Destroy();
                PC->SetViewTarget(Player);
                Camera->Destroy();
                InitialHealth = Boss->Health->CurrentHealth;
                Player->Attack();
                ReadyAt = World->GetTimeSeconds() + 2.2f;
                ++Step;
                return false;
            }

            if (!Boss.IsValid()) { Test.AddError(TEXT("The Warden disappeared during the check")); return true; }
            if (Step == 2)
            {
                bObservedBlockedCast |= Player->Mana < 99.9f;
                if (World->GetTimeSeconds() < ReadyAt) return false;
                if (!Test.TestTrue(TEXT("The Mage fires but a solid panel protects the Warden"),
                    bObservedBlockedCast && Boss->Health->CurrentHealth == InitialHealth &&
                    FVector::Dist2D(Player->GetActorLocation(), Boss->GetActorLocation()) > Boss->DetectRange))
                    return true;
                Cover->Destroy();
                InitialBossLocation = Boss->GetActorLocation();
                Player->Attack();
                ReadyAt = World->GetTimeSeconds() + 4.5f;
                ++Step;
                return false;
            }
            if (Step != 3) return false;
            if (Boss->Health->CurrentHealth < InitialHealth && Boss->NavigationPointCount > 1 &&
                FVector::Dist2D(Boss->GetActorLocation(), InitialBossLocation) > 35.f)
            {
                UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
                return true;
            }
            if (World->GetTimeSeconds() < ReadyAt) return false;
            Test.AddError(FString::Printf(TEXT("Expected an unobstructed Mage hit and pursuit. Health %.1f, nav points %d"),
                Boss->Health->CurrentHealth, Boss->NavigationPointCount));
            return true;
        }

    private:
        bool CheckDoors(UWorld& World, const AARPlayerCharacter& Player)
        {
            int32 Count = 0;
            for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
                if (It->ActorHasTag(TEXT("OpenDungeonDoorCollision"))) ++Count;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(ARDungeonDoorTest), false, &Player);
            FHitResult Hit;
            const bool bLeafBlocks = World.LineTraceSingleByChannel(Hit,
                FVector(-180, -1030, 135), FVector(-180, -899, 135), ECC_Visibility, Query);
            const bool bParkedBesideFrame = bLeafBlocks && Hit.GetActor()->ActorHasTag(TEXT("OpenDungeonDoorCollision")) &&
                Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block &&
                Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Camera) == ECR_Block &&
                Hit.GetComponent()->GetCollisionResponseToChannel(ECC_WorldDynamic) == ECR_Block;
            const bool bOpeningBlocked = World.SweepSingleByChannel(Hit, FVector(60, -1060, 105), FVector(60, -685, 105),
                FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(42, 96), Query);
            return Test.TestTrue(TEXT("Both upright leaves have collision and the main arch stays walkable"),
                Count == 2 && bParkedBesideFrame && !bOpeningBlocked);
        }

        bool FindCastingPoint(UWorld& World, const AARPlayerCharacter& Player, FVector& Result)
        {
            const auto* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
            if (!Navigation) return false;
            const FVector Target = Boss->GetActorLocation();
            const float Height = Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(ARWardenApproachTest), false, &Player);
            for (float Radius : {Boss->DetectRange + 120.f, Boss->DetectRange + 250.f})
                for (int32 Angle = 90; Angle < 450; Angle += 5)
                {
                    FNavLocation Point;
                    const FVector Candidate = Target + FRotator(0, Angle, 0).Vector() * Radius;
                    if (!Navigation->ProjectPointToNavigation(Candidate, Point, FVector(40, 40, 350))) continue;
                    const FVector From = Point.Location + FVector(0, 0, Height);
                    if (FVector::Dist2D(Target, From) <= Boss->DetectRange + 60.f) continue;
                    const FVector Cast = From + FVector(0, 0, 15);
                    const FVector End(Target.X, Target.Y, Cast.Z);
                    FHitResult Hit;
                    if (!World.SweepSingleByChannel(Hit, Cast, End, FQuat::Identity, ECC_WorldDynamic,
                        FCollisionShape::MakeSphere(16), Query) || Hit.GetActor() != Boss.Get()) continue;
                    auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(&World, Target, From, Boss.Get());
                    if (!Path || !Path->IsValid() || Path->IsPartial()) continue;
                    Result = From;
                    return true;
                }
            return false;
        }

        FAutomationTestBase& Test;
        TWeakObjectPtr<AARBoss> Boss;
        TWeakObjectPtr<AStaticMeshActor> Cover;
        FVector InitialBossLocation = FVector::ZeroVector;
        float InitialHealth = 0.f;
        float ReadyAt = 0.f;
        int32 Step = 0;
        bool bObservedBlockedCast = false;
        const double Deadline = FPlatformTime::Seconds() + 55.;
    };
}

bool FARDungeonSightTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCheckDungeonSight(*this));
    return true;
}
#endif
