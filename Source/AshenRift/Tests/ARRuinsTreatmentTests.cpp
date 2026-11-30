#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "UnrealClient.h"
#include "../ARBranchWing.h"
#include "../ARGameWidget.h"
#include "../ARHealthComponent.h"
#include "../ARInventoryComponent.h"
#include "../ARProfile.h"
#include "../ARPrototype.h"
#include "../ARRuinsTreatment.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARRuinsTreatmentTest, "AshenRift.Integration.RuinsTreatment",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
    constexpr int32 SideRoom = static_cast<int32>(EARBranchRoom::SideRoom);
    const FVector Stand(0.f, 0.f, 105.f);

    enum class EStep { Town, Arrive, Preview, Purchase, Result };

    class FTreatmentRun : public IAutomationLatentCommand
    {
    public:
        explicit FTreatmentRun(FAutomationTestBase& InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() > Deadline)
            {
                Test.AddError(FString::Printf(TEXT("Infirmary test timed out at step %d"), static_cast<int32>(Step)));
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
            if (!Player || !State || !State->Profile || !Mode || !HUD || !HUD->GameUI ||
                !State->GetProfileSlot().StartsWith(TEXT("AshenRift_Automation_"))) return false;
            auto* UI = HUD->GameUI;
            const float Now = World->GetTimeSeconds();

            switch (Step)
            {
            case EStep::Town:
                if (!Mode->IsExpeditionTown() || !Player->IsAtCamp()) return false;
                State->Profile->bCompletedFirstRuinsGuide = true;
                if (!Test.TestTrue(TEXT("Depart at the same tier for both classes"),
                    State->SelectExpeditionTier(1) &&
                    Player->SelectClass(bMage ? EARPlayerClass::Mage : EARPlayerClass::Warrior) &&
                    Mode->DepartTown(Player, AARPrototypeGameMode::RandomRuinsDeparture))) return true;
                Step = EStep::Arrive;
                break;

            case EStep::Arrive:
            {
                if (!World->GetMapName().EndsWith(TEXT("Map_RandomRuins")) || !Player->CanPlay() || Now < 1.25f)
                    return false;
                for (TActorIterator<AARExpeditionBranchWing> It(World); It; ++It)
                    if (It->IsBuilt() && It->bStandalone) Wing = *It;
                if (!Test.TestTrue(TEXT("The seed has a fresh, optional infirmary treatment"),
                    Wing.IsValid() && IsValid(Wing->RuinsTreatment()) && !Wing->RuinsTreatment()->IsUsed() &&
                    !Wing->RuinsAltar() && !Wing->WasSideRewardClaimed())) return true;
                Treatment = Wing->RuinsTreatment();
                for (TActorIterator<AAREnemy> It(World); It; ++It) It->SetActorTickEnabled(false);
                if (!CheckFurniture(*World, *Player, *PC)) return true;
                Position = Treatment->GetActorLocation() + FVector(-145, 0, 105);
                Player->ToggleBranchMap();
                if (!Test.TestTrue(TEXT("Map announces the price and healing cap"),
                    UI->LabelText(TEXT("RuinsTreatmentStatus")).Contains(TEXT("12 本局金币 · 最多恢复 40 生命")) &&
                    UI->LabelText(TEXT("RuinsTreatmentStatus")).Contains(TEXT("满血")) &&
                    UI->ExecuteAction(TEXT("Close")))) return true;
                const auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
                    World, Wing->Goal(SideRoom) + Stand, Position, Player);
                if (!Test.TestTrue(TEXT("The medicine table is reachable from the free chest"),
                    Path && Path->IsValid() && !Path->IsPartial())) return true;

                ExpectedGold = bMage ? 20 : 0;
                const int32 InitialGold = bMage ? 32 : 11;
                State->AddCurrency(InitialGold, 3);
                Place(*Player, *PC, Position);
                Player->Interact();
                if (!Test.TestTrue(TEXT("A full-health player keeps their coins and does not consume the offer"),
                    State->RunGold == InitialGold && State->GoldSpent == 0 && !Treatment->IsUsed() &&
                    Player->Notice.Contains(TEXT("生命已满")))) return true;
                Player->Health->ReceiveDamage(bMage ? 15.f : 60.f);
                if (!bMage)
                {
                    const float WoundedHealth = Player->Health->CurrentHealth;
                    Player->Interact();
                    if (!Test.TestTrue(TEXT("Insufficient coins do not trigger healing or spending"), State->RunGold == 11 &&
                        State->GoldSpent == 0 && !Treatment->IsUsed() && Player->Health->CurrentHealth == WoundedHealth))
                        return true;
                    Player->ToggleBranchMap();
                    if (!Test.TestTrue(TEXT("The map shows when treatment is unaffordable"),
                        UI->LabelText(TEXT("RuinsTreatmentStatus")).Contains(TEXT("金币不足")) &&
                        UI->ExecuteAction(TEXT("Close")))) return true;
                    State->AddCurrency(1, 0);
                }
                Place(*Player, *PC, Position + FVector(0, 0, 400));
                Player->Interact();
                if (!Test.TestTrue(TEXT("The treatment cannot be used from another floor"), !Treatment->IsUsed())) return true;
                Place(*Player, *PC, Position);
                Player->ShowNotice(FString());
                CaptureAt = Now + .8f;
                Step = EStep::Preview;
                break;
            }

            case EStep::Preview:
                if (Now < CaptureAt) return false;
                UI->Refresh();
                if (!Test.TestTrue(TEXT("HUD previews the actual useful healing before purchase"),
                    UI->LabelText(TEXT("HudContext")).Contains(bMage ? TEXT("恢复 15.0 生命") : TEXT("恢复 40.0 生命"))))
                    return true;
                Player->ToggleBranchMap();
                if (!Test.TestTrue(TEXT("The route map previews the useful healing and the carried runes"),
                    UI->LabelText(TEXT("RuinsTreatmentStatus")).Contains(bMage ? TEXT("可恢复 15.0") : TEXT("可恢复 40.0")) &&
                    UI->LabelText(TEXT("RouteStatus")).Contains(TEXT("符文 3")) &&
                    UI->ExecuteAction(TEXT("Close")))) return true;
                if (!bMage && FParse::Param(FCommandLine::Get(), TEXT("ARCaptureTreatment")))
                    FScreenshotRequest::RequestScreenshot(
                        FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("RuinsTreatment026.png")), true, false);
                Step = EStep::Purchase;
                break;

            case EStep::Purchase:
            {
                if (FScreenshotRequest::IsScreenshotRequested()) return false;
                const int32 BeforePotions = Player->Inventory->Count(TEXT("Potion"));
                Player->Interact();
                if (!Test.TestTrue(TEXT("Treatment spends 12 coins once and clamps healing to missing health"),
                    Treatment->IsUsed() && State->RunGold == ExpectedGold && State->GoldSpent == 12 &&
                    FMath::IsNearlyEqual(Player->Health->CurrentHealth, Player->Health->MaxHealth - (bMage ? 0.f : 20.f)) &&
                    Player->Inventory->Count(TEXT("Potion")) == BeforePotions)) return true;
                Player->Health->ReceiveDamage(5.f);
                const float Health = Player->Health->CurrentHealth;
                Player->Interact();
                if (!Test.TestTrue(TEXT("A second use cannot charge or heal"), State->RunGold == ExpectedGold &&
                    State->GoldSpent == 12 && Player->Health->CurrentHealth == Health)) return true;
                Player->ToggleBranchMap();
                if (!Test.TestTrue(TEXT("The route map marks the treatment as used"),
                    UI->LabelText(TEXT("RuinsTreatmentStatus")).Contains(TEXT("本局已使用")) &&
                    UI->ExecuteAction(TEXT("Close")))) return true;
                Place(*Player, *PC, Wing->Goal(SideRoom) + Stand);
                Player->Interact();
                if (!Test.TestTrue(TEXT("The two free potions are a separate reward"),
                    Wing->WasSideRewardClaimed() && Player->Inventory->Count(TEXT("Potion")) == BeforePotions + 2)) return true;
                ExpectedStash = State->Profile->Stash.FindRef(TEXT("Potion")) + BeforePotions + 2;
                ExpectedBank = State->Profile->BankGold + ExpectedGold;
                Place(*Player, *PC, Wing->Goal(static_cast<int32>(EARBranchRoom::Exit)) + Stand);
                Player->Interact();
                if (!Test.TestTrue(TEXT("A survivor can freely start blue extraction"), State->Phase == EARRunPhase::Extracting))
                    return true;
                Step = EStep::Result;
                break;
            }

            case EStep::Result:
            {
                if (State->Phase != EARRunPhase::Result) return false;
                const auto* Saved = Cast<UARProfile>(UGameplayStatics::LoadGameFromSlot(State->GetProfileSlot(), 0));
                if (!Test.TestTrue(TEXT("Settlement records the cost and banks only the remaining coins and potions"),
                    State->Summary.bSuccess && State->Summary.SpentGold == 12 && State->Summary.BankedGold == ExpectedGold &&
                    State->Profile->BankGold == ExpectedBank && Saved && Saved->BankGold == ExpectedBank &&
                    Saved->Stash.FindRef(TEXT("Potion")) == ExpectedStash))
                    return true;
                if (bMage)
                {
                    UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
                    UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot() + TEXT("_Backup"), 0);
                    return true;
                }
                bMage = true;
                Wing.Reset();
                Treatment.Reset();
                Player->ReturnOrRetry();
                Step = EStep::Town;
                break;
            }
            }
            return false;
        }

    private:
        bool CheckFurniture(UWorld& World, AARPlayerCharacter& Player, APlayerController& PC)
        {
            const auto* Table = Treatment->FindComponentByClass<UStaticMeshComponent>();
            if (!Test.TestTrue(TEXT("The infirmary has a medicine-table mesh"), Table && Table->GetStaticMesh()))
                return false;
            const FBox Bounds = Table->GetStaticMesh()->GetBoundingBox().TransformBy(Table->GetComponentTransform());
            const FVector Center = Treatment->GetActorLocation() + Stand;
            const FVector Approach(Bounds.Max.X + 150.f, Center.Y, Center.Z);
            Place(Player, PC, Approach);
            FHitResult Hit;
            Player.GetCharacterMovement()->SafeMoveUpdatedComponent(Center - Approach, Player.GetActorQuat(), true, Hit);
            if (!Test.TestTrue(TEXT("Moving through the desk stops the player at a usable treatment distance"),
                Hit.bBlockingHit && Hit.GetActor() == Treatment.Get() &&
                Player.GetActorLocation().X > Bounds.Max.X && Treatment->IsNearby(&Player))) return false;

            Place(Player, PC, Approach);
            PC.SetControlRotation(FRotator::ZeroRotator);
            Player.CameraBoom->TickComponent(0.f, LEVELTICK_All, &Player.CameraBoom->PrimaryComponentTick);
            if (!Test.TestTrue(TEXT("The live shoulder camera retracts in front of the medicine table"),
                Player.CameraBoom->IsCollisionFixApplied() && Player.FollowCamera->GetComponentLocation().X > Bounds.Max.X))
                return false;

            const FVector RoomCenter = Wing->Center(SideRoom);
            int32 Checked = 0;
            for (TActorIterator<AActor> It(&World); It; ++It)
            {
                if (!It->ActorHasTag(TEXT("BranchModule")) || !It->GetActorLocation().Equals(RoomCenter)) continue;
                TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(*It);
                for (auto* Visual : Meshes)
                {
                    const auto* Mesh = Visual->GetStaticMesh();
                    if (!Mesh) continue;
                    const FName Name = Mesh->GetFName();
                    if (Name != TEXT("SM_bed_decorated") && Name != TEXT("SM_shelf_large") && Name != TEXT("SM_keg_decorated"))
                        continue;
                    FTransform Transform;
                    if (!Visual->GetInstanceTransform(0, Transform, true)) continue;
                    const FBox VisualBounds = Mesh->GetBoundingBox().TransformBy(Transform);
                    const FVector At(VisualBounds.GetCenter().X, VisualBounds.GetCenter().Y, VisualBounds.Max.Z);
                    const bool bCameraBlocked = World.LineTraceSingleByChannel(Hit, At + FVector(0, 0, 30),
                        At - FVector(0, 0, 10), ECC_Camera, FCollisionQueryParams(SCENE_QUERY_STAT(InfirmaryFurniture), false, &Player));
                    if (!Test.TestTrue(*FString::Printf(TEXT("%s stops the camera and player"), *Name.ToString()),
                        bCameraBlocked && Hit.GetActor() == *It && Cast<UBoxComponent>(Hit.GetComponent()) &&
                        Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)) return false;
                    ++Checked;
                }
            }
            return Test.TestEqual(TEXT("Both beds, the shelf and the keg have checked colliders"), Checked, 4);
        }

        static void Place(AARPlayerCharacter& Player, APlayerController& PC, FVector Location)
        {
            Player.GetCharacterMovement()->StopMovementImmediately();
            Player.SetActorLocationAndRotation(Location, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
            Player.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            PC.SetControlRotation(FRotator(-28.f, 0.f, 0.f));
        }

        FAutomationTestBase& Test;
        TWeakObjectPtr<AARExpeditionBranchWing> Wing;
        TWeakObjectPtr<AARRuinsTreatment> Treatment;
        EStep Step = EStep::Town;
        const double Deadline = FPlatformTime::Seconds() + 75.;
        FVector Position = FVector::ZeroVector;
        float CaptureAt = 0.f;
        int32 ExpectedGold = 0;
        int32 ExpectedBank = 0;
        int32 ExpectedStash = 0;
        bool bMage = false;
    };
}

bool FARRuinsTreatmentTest::RunTest(const FString&)
{
    int32 Seed = 0;
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")) ||
        !FParse::Value(FCommandLine::Get(), TEXT("ARExpeditionSeed="), Seed) || Seed != 9)
    {
        AddError(TEXT("Use Map_Hub -game -ARTestProfile -ARExpeditionSeed=9."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FTreatmentRun(*this));
    return true;
}
#endif
