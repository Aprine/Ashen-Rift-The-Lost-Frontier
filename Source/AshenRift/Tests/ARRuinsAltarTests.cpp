#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"
#include "../ARBranchWing.h"
#include "../AREnemyVariants.h"
#include "../ARGameWidget.h"
#include "../ARHealthComponent.h"
#include "../ARProfile.h"
#include "../ARPrototype.h"
#include "../ARRuinsAltar.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARRuinsAltarTest, "AshenRift.Integration.RuinsAltar",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
    enum class EAltarStep { Town, Enter, Approach, Warn, Overlap, Miss, Impact, CoolOff, Charge, Edge, Dodge, Resolve, Result };

    class FARTestAltar : public IAutomationLatentCommand
    {
    public:
        explicit FARTestAltar(FAutomationTestBase& InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() > Deadline)
            {
                Test.AddError(FString::Printf(TEXT("Altar case timed out in tier %d, step %d"), Tier, int32(Step)));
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
            if (FScreenshotRequest::IsScreenshotRequested()) return false;

            switch (Step)
            {
            case EAltarStep::Town:
                if (!Mode->IsExpeditionTown() || !Player->IsAtCamp()) return false;
                State->Profile->HighestExpeditionTier = UARRunGameInstance::MaxExpeditionTier;
                State->Profile->bCompletedFirstRuinsGuide = true;
                if (!Test.TestTrue(TEXT("Depart with the case's selected class and tier"),
                    State->SelectExpeditionTier(Tier) &&
                    Player->SelectClass(Tier == 2 ? EARPlayerClass::Mage : EARPlayerClass::Warrior) &&
                    Mode->DepartTown(Player, AARPrototypeGameMode::RandomRuinsDeparture))) return true;
                Step = EAltarStep::Enter;
                break;

            case EAltarStep::Enter:
            {
                if (!World->GetMapName().EndsWith(TEXT("Map_RandomRuins")) || Now < 1.f || !Player->CanPlay()) return false;
                for (TActorIterator<AARExpeditionBranchWing> It(World); It; ++It)
                    if (It->bStandalone && It->IsBuilt()) Wing = *It;
                if (!Test.TestTrue(TEXT("The reliquary spawns an unspent altar"), Wing.IsValid() &&
                    IsValid(Wing->RuinsAltar()) && !Wing->RuinsAltar()->IsSpent())) return true;
                Altar = Wing->RuinsAltar();
                const int32 Side = static_cast<int32>(EARBranchRoom::SideRoom);
                Player->ToggleBranchMap();
                if (!Test.TestTrue(TEXT("Map shows the tier's bonus before the player detours"),
                    UI->LabelText(TEXT("RuinsAltarStatus")).Contains(FString::Printf(TEXT("额外 %d 枚符文"), Tier)) &&
                    UI->ExecuteAction(TEXT("Close")))) return true;
                Place(*Player, *PC, Altar->GetActorLocation() + FVector(-120, 0, 105));
                Player->Interact();
                if (!Test.TestTrue(TEXT("The altar waits for the original reward"), !Altar->IsCharging() &&
                    Player->Notice.Contains(TEXT("先领取符文库宝箱")))) return true;
                for (TActorIterator<AAREnemy> It(World); It; ++It)
                {
                    if (Wing->RoomAt(It->GetActorLocation()) == Side) It->Health->ReceiveDamage(5000.f);
                    else It->SetActorTickEnabled(false);
                }
                Place(*Player, *PC, Wing->Goal(Side) + FVector(0, 0, 105));
                Player->Interact();
                if (!Test.TestTrue(TEXT("The base chest still awards two runes before the optional event"),
                    State->RunRunes == 2 && Wing->WasSideRewardClaimed())) return true;
                Place(*Player, *PC, Altar->GetActorLocation() + FVector(-120, 0, 105));
                WaitUntil = Now + .25f;
                Step = Tier == 1 ? EAltarStep::Approach : EAltarStep::Charge;
                break;
            }

            case EAltarStep::Approach:
                if (Now < WaitUntil) return false;
                if (bCapture)
                {
                    auto* Camera = World->SpawnActor<ACameraActor>();
                    if (!Test.TestNotNull(TEXT("Spawn the altar capture camera"), Camera)) return true;
                    const FVector ViewOffset(90, 800, 835);
                    const FVector Focus = Altar->GetActorLocation() + FVector(95, 0, 24);
                    Camera->GetCameraComponent()->SetFieldOfView(62.f);
                    Camera->SetActorLocationAndRotation(Focus + ViewOffset, (-ViewOffset).Rotation());
                    PC->SetViewTarget(Camera);
                }
                BaseHealth = Player->Health->CurrentHealth;
                Player->Interact();
                if (!Test.TestTrue(TEXT("Activation gives two seconds of warning without applying damage"),
                    Altar->IsCharging() && FMath::IsNearlyEqual(Altar->SecondsRemaining(), 2.f, .02f) &&
                    Player->Health->CurrentHealth == BaseHealth && State->RunRunes == 2 &&
                    UI->LabelText(TEXT("HudContext")).Contains(TEXT("圈内")))) return true;
                if (!Test.TestTrue(TEXT("The warning's outer vertices match the damage radius"),
                    Altar->FindComponentByClass<UProceduralMeshComponent>()->IsVisible() &&
                    FMath::IsNearlyEqual(VisualRadius(), AARRuinsAltar::PulseRadius, .05f))) return true;
                Step = EAltarStep::Warn;
                break;

            case EAltarStep::Warn:
                if (Altar->SecondsRemaining() > .8f) return false;
                Hexer = World->SpawnActor<AARRangedEnemy>(AARRangedEnemy::StaticClass(),
                    Altar->GetActorLocation() + FVector(450, 135, 106), FRotator(0, 180, 0));
                if (!Test.TestNotNull(TEXT("Spawn a Hexer to check simultaneous warnings"), Hexer.Get())) return true;
                Step = EAltarStep::Overlap;
                break;

            case EAltarStep::Overlap:
                if (Altar->SecondsRemaining() > .48f) return false;
                if (!Test.TestTrue(TEXT("Both the altar and Hexer warn in the same frame"),
                    Altar->IsCharging() && Hexer->bWindingAttack &&
                    Hexer->FindComponentByClass<UProceduralMeshComponent>()->IsVisible() &&
                    FMath::IsNearlyEqual(VisualRadius(), AARRuinsAltar::PulseRadius, .05f))) return true;
                Capture(TEXT("Altar030_Overlap.png"));
                Hexer->SetActorTickEnabled(false);
                Step = EAltarStep::Miss;
                break;

            case EAltarStep::Miss:
                if (Hexer.IsValid())
                {
                    Hexer->Destroy();
                    Place(*Player, *PC, Altar->GetActorLocation() + FVector(AARRuinsAltar::PulseRadius + 3.f, 0, 105));
                    if (!Test.TestTrue(TEXT("Just beyond the rim the live HUD switches to the safe side"),
                        UI->LabelText(TEXT("HudContext")).Contains(TEXT("圈外安全")))) return true;
                }
                if (Altar->IsCharging()) return false;
                if (!Test.TestTrue(TEXT("Standing just beyond the rim avoids both damage and payout"), !Altar->IsSpent() &&
                    Player->Health->CurrentHealth == BaseHealth && State->RunRunes == 2)) return true;
                WaitUntil = Now + .13f;
                Step = EAltarStep::Impact;
                break;

            case EAltarStep::Impact:
                if (Now < WaitUntil) return false;
                if (!Test.TestTrue(TEXT("The visible pulse stays inside the radius after the hit resolves"),
                    Altar->FindComponentByClass<UProceduralMeshComponent>()->IsVisible() &&
                    FMath::IsNearlyEqual(VisualRadius(), AARRuinsAltar::PulseRadius, .05f))) return true;
                Capture(TEXT("Altar030_Impact.png"));
                WaitUntil = Now + .42f;
                Step = EAltarStep::CoolOff;
                break;

            case EAltarStep::CoolOff:
                if (Now < WaitUntil) return false;
                if (!Test.TestFalse(TEXT("An expired pulse leaves no visible hazard"),
                    Altar->FindComponentByClass<UProceduralMeshComponent>()->IsVisible())) return true;
                PC->SetViewTarget(Player);
                Place(*Player, *PC, Altar->GetActorLocation() + FVector(-120, 0, 105));
                WaitUntil = Now + .25f;
                Step = EAltarStep::Charge;
                break;

            case EAltarStep::Edge:
                if (Altar->SecondsRemaining() > .18f) return false;
                Place(*Player, *PC, Altar->GetActorLocation() + FVector(-AARRuinsAltar::PulseRadius + 3.f, 0, 105));
                if (!Test.TestTrue(TEXT("The live HUD still warns just inside the rim"),
                    UI->LabelText(TEXT("HudContext")).Contains(TEXT("圈内")))) return true;
                Step = EAltarStep::Resolve;
                break;

            case EAltarStep::Charge:
                if (Now < WaitUntil) return false;
                if (Tier == 3) Player->Health->ReceiveDamage(Player->Health->CurrentHealth - 15.f);
                BaseHealth = Player->Health->CurrentHealth;
                Player->Interact();
                if (!Test.TestTrue(TEXT("The altar starts its warning"), Altar->IsCharging())) return true;
                Step = Tier == 1 ? EAltarStep::Edge : Tier == 2 ? EAltarStep::Dodge : EAltarStep::Resolve;
                break;

            case EAltarStep::Dodge:
                if (Altar->SecondsRemaining() > .09f) return false;
                Player->Dodge();
                if (!Test.TestTrue(TEXT("The mage starts an ordinary ground dodge before impact"), Player->IsDodging()))
                    return true;
                Step = EAltarStep::Resolve;
                break;

            case EAltarStep::Resolve:
                if (Altar->IsCharging()) return false;
                if (Tier == 3)
                {
                    Test.TestTrue(TEXT("A lethal hit drops the run and grants no bonus or banked runes"),
                        !Altar->IsSpent() && State->Phase == EARRunPhase::Result && !State->Summary.bSuccess &&
                        State->Summary.EarnedRunes == 2 && State->Profile->BankRunes == Banked);
                    UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
                    UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot() + TEXT("_Backup"), 0);
                    return true;
                }
                if (Player->IsDodging()) return false;
                if (!Test.TestTrue(TEXT("The survivor earns the selected tier's payout once"),
                    Altar->IsSpent() && State->RunRunes == 2 + Tier && FMath::IsNearlyEqual(
                        Player->Health->CurrentHealth, BaseHealth - (Tier == 1 ? 20.f : 0.f), .1f))) return true;
                Place(*Player, *PC, Altar->GetActorLocation() + FVector(0, 0, 105));
                Player->Interact();
                if (!Test.TestTrue(TEXT("The spent altar cannot award runes again"), State->RunRunes == 2 + Tier &&
                    !Altar->IsCharging() && State->Profile->BankRunes == Banked)) return true;
                Place(*Player, *PC, Wing->Goal(static_cast<int32>(EARBranchRoom::Exit)) + FVector(0, 0, 105));
                Player->Interact();
                if (!Test.TestTrue(TEXT("A survivor can take the blue portal"), State->Phase == EARRunPhase::Extracting))
                    return true;
                Step = EAltarStep::Result;
                break;

            case EAltarStep::Result:
                if (State->Phase != EARRunPhase::Result) return false;
                Banked += 2 + Tier;
                if (!Test.TestTrue(TEXT("Only successful extraction banks the base reward and the bonus"),
                    State->Summary.bSuccess && State->Profile->BankRunes == Banked)) return true;
                ++Tier;
                Wing.Reset();
                Altar.Reset();
                Player->ReturnOrRetry();
                Step = EAltarStep::Town;
                break;
            }
            return false;
        }

    private:
        float VisualRadius() const
        {
            auto* Shape = Altar->FindComponentByClass<UProceduralMeshComponent>();
            const auto* Section = Shape->GetProcMeshSection(0);
            float Furthest = 0.f;
            if (Section)
                for (const auto& Vertex : Section->ProcVertexBuffer)
                    Furthest = FMath::Max(Furthest, Vertex.Position.SizeSquared2D());
            return FMath::Sqrt(Furthest);
        }

        void Capture(const TCHAR* File) const
        {
            if (bCapture) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / File, true, false);
        }

        static void Place(AARPlayerCharacter& Player, APlayerController& PC, FVector Position)
        {
            Player.GetCharacterMovement()->StopMovementImmediately();
            Player.SetActorLocationAndRotation(Position, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
            Player.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            PC.SetControlRotation(FRotator(-24.f, 0.f, 0.f));
        }

        FAutomationTestBase& Test;
        TWeakObjectPtr<AARExpeditionBranchWing> Wing;
        TWeakObjectPtr<AARRuinsAltar> Altar;
        TWeakObjectPtr<AARRangedEnemy> Hexer;
        EAltarStep Step = EAltarStep::Town;
        const double Deadline = FPlatformTime::Seconds() + 75.;
        float BaseHealth = 0.f;
        float WaitUntil = 0.f;
        int32 Tier = 1;
        int32 Banked = 0;
        const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("ARCaptureAltar"));
    };
}

bool FARRuinsAltarTest::RunTest(const FString&)
{
    int32 Seed = 0;
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")) ||
        !FParse::Value(FCommandLine::Get(), TEXT("ARExpeditionSeed="), Seed) || Seed != 2)
    {
        AddError(TEXT("Use Map_Hub -game -ARTestProfile -ARExpeditionSeed=2 -UseFixedTimeStep -FPS=60."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FARTestAltar(*this));
    return true;
}
#endif
