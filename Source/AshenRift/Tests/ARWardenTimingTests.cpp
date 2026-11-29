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
#include "UnrealClient.h"
#include "../ARBranchWing.h"
#include "../ARCombatFeedback.h"
#include "../ARGameWidget.h"
#include "../ARHealthComponent.h"
#include "../ARProfile.h"
#include "../ARProgression.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARWardenTimingTest, "AshenRift.Integration.WardenTiming",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
    enum class EStep { Town, Arena, Setup, Windup, Check };
    enum class EProbe { InsideRim, OutsideRim, OutsideSide, EarlyDodge, TimedDodge };

    const EARWardenAttack Moves[] = {EARWardenAttack::Slam, EARWardenAttack::Sweep, EARWardenAttack::Punch};
    const TCHAR* MoveNames[] = {TEXT("Slam"), TEXT("Sweep"), TEXT("Punch")};
    const TCHAR* ProbeNames[] = {TEXT("InsideRim"), TEXT("OutsideRim"), TEXT("OutsideSide"), TEXT("EarlyDodge"), TEXT("TimedDodge")};

    class FTestWardenTiming : public IAutomationLatentCommand
    {
    public:
        explicit FTestWardenTiming(FAutomationTestBase& InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() > Deadline)
            {
                Test.AddError(FString::Printf(TEXT("Warden timing case timed out: %s, stage %d"), *CaseName(), int32(Step)));
                return true;
            }
            UWorld* World = nullptr;
            for (const auto& Context : GEngine->GetWorldContexts())
                if (Context.WorldType == EWorldType::Game) World = Context.World();
            auto* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
            auto* Player = PC ? Cast<AARPlayerCharacter>(PC->GetPawn()) : nullptr;
            auto* Mode = World ? World->GetAuthGameMode<AARPrototypeGameMode>() : nullptr;
            auto* State = World ? World->GetGameInstance<UARRunGameInstance>() : nullptr;
            auto* HUD = PC ? Cast<AARPrototypeHUD>(PC->GetHUD()) : nullptr;
            if (!Player || !Mode || !State || !State->Profile || !HUD || !HUD->GameUI ||
                !State->GetProfileSlot().StartsWith(TEXT("AshenRift_Automation_"))) return false;
            if (FScreenshotRequest::IsScreenshotRequested()) return false;

            const float Now = World->GetTimeSeconds();
            const bool bSlam = Moves[MoveIndex] == EARWardenAttack::Slam;
            switch (Step)
            {
            case EStep::Town:
                if (!Mode->IsExpeditionTown() || !Player->IsAtCamp()) return false;
                State->Profile->bCompletedFirstRuinsGuide = true;
                if (!Test.TestTrue(TEXT("Depart for Random Ruins with the selected class"),
                    Player->SelectClass(bMage ? EARPlayerClass::Mage : EARPlayerClass::Warrior) &&
                    Mode->DepartTown(Player, AARPrototypeGameMode::RandomRuinsDeparture))) return true;
                Step = EStep::Arena;
                break;

            case EStep::Arena:
            {
                if (!World->GetMapName().EndsWith(TEXT("Map_RandomRuins")) || !Player->CanPlay() || Now < 1.f) return false;
                AARExpeditionBranchWing* Wing = nullptr;
                for (TActorIterator<AARExpeditionBranchWing> It(World); It; ++It)
                    if (It->bStandalone && It->IsBuilt()) Wing = *It;
                if (!Test.TestNotNull(TEXT("Use the real Random Ruins Boss arena"), Wing)) return true;
                Arena = Wing->Center(static_cast<int32>(EARBranchRoom::Boss));
                Mode->ClearRunActors();
                Step = EStep::Setup;
                break;
            }

            case EStep::Setup:
                if (Player->DodgeCooldownRemaining() > 0.f) return false;
                Mode->ClearRunActors();
                Player->Health->ResetHealth();
                Place(*Player, Arena + FVector(-172, 0, 105));
                Boss = Cast<AARBoss>(Mode->SpawnExpeditionEnemy(Mode->BossClass, Arena + FVector(0, 0, 150),
                    Player->GetActorLocation(), NAME_None, 1));
                if (!Test.TestNotNull(TEXT("Spawn the normal tier-one Warden"), Boss.Get())) return true;
                Step = EStep::Windup;
                break;

            case EStep::Windup:
            {
                if (Boss->WindingAttack() != Moves[MoveIndex]) return false;
                Player->Health->ResetHealth();
                HealthBefore = Player->Health->CurrentHealth;
                Shape = Boss->WarningFootprint();
                ImpactAt = Boss->WarningImpactAt();
                if (!Test.TestTrue(CaseName() + TEXT(" shows its damage radius and both angular edges"),
                    MatchesWarningMesh(*Boss, bSlam))) return true;
                const bool bOutside = Probe == EProbe::OutsideRim || Probe == EProbe::OutsideSide;
                const bool bDodge = Probe == EProbe::EarlyDodge || Probe == EProbe::TimedDodge;
                const float Radius = bDodge ? (bSlam ? 2.f : 163.f) :
                    Probe == EProbe::OutsideSide ? 170.f : Shape.Radius + (bOutside ? 3.f : -3.f);
                const FVector Direction = Probe == EProbe::OutsideSide ?
                    Shape.Forward.RotateAngleAxis((Shape.HalfAngle + 2.f) * (bMage ? -1.f : 1.f), FVector::UpVector) :
                    (bSlam ? -FVector::ForwardVector : Shape.Forward);
                Target = Shape.Center + Direction * Radius;
                Target.Z = Arena.Z + 105.f;
                Place(*Player, Target);
                if (!Test.TestTrue(CaseName() + TEXT(" agrees with the live ground-boundary hint"),
                    Shape.Contains2D(Player->GetActorLocation()) == !bOutside &&
                    HUD->GameUI->LabelText(TEXT("HudBoss")).Contains(TEXT("秒")) &&
                    HUD->GameUI->LabelText(TEXT("HudBoss")).Contains(TEXT("地面标记外")) == bOutside)) return true;
                DodgeLead = 0.f;
                bCaptured = false;
                if (ShouldCapture())
                {
                    for (TActorIterator<AARImpactEffect> It(World); It; ++It) It->Destroy();
                    Frame(*PC, *World);
                }
                Step = EStep::Check;
                break;
            }

            case EStep::Check:
            {
                if (Boss->WindingAttack() == Moves[MoveIndex])
                {
                    if (!Test.TestEqual(CaseName() + TEXT(" cannot damage during the warning"),
                        Player->Health->CurrentHealth, HealthBefore)) return true;
                    // Keep the dodge probes in the hit area to measure immunity separately from travel.
                    Place(*Player, Target);
                    const float Left = ImpactAt - Now;
                    const float RequestedLead = Probe == EProbe::TimedDodge ? .15f : .23f;
                    if (!bCaptured && ShouldCapture() && Left <= (bSlam ? .58f : .30f))
                    {
                        bCaptured = true;
                        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() /
                            FString::Printf(TEXT("Warden031_%s.png"), MoveNames[MoveIndex]), true, false);
                    }
                    if (DodgeLead == 0.f && Left > 0.f && Left <= RequestedLead &&
                        (Probe == EProbe::TimedDodge || Probe == EProbe::EarlyDodge))
                    {
                        Player->Dodge();
                        DodgeLead = Left;
                        if (!Test.TestTrue(CaseName() + TEXT(" starts with the requested dodge lead"),
                            Player->IsDodging() && Left >= RequestedLead - .021f)) return true;
                    }
                    return false;
                }

                const bool bDamage = Probe == EProbe::InsideRim || Probe == EProbe::EarlyDodge;
                const float Damage = bSlam ? Boss->SlamDamage : Boss->Damage;
                bool bBlastRemaining = false;
                for (TActorIterator<AARBlastZone> It(World); It; ++It)
                    if (It->GetOwner() == Boss.Get() && !It->IsActorBeingDestroyed()) bBlastRemaining = true;
                if (!Test.TestTrue(CaseName() + TEXT(" clears and settles on the impact update"),
                    Now >= ImpactAt && Now - ImpactAt < .021f && !Boss->Telegraph->IsVisible() && !bBlastRemaining &&
                    !HUD->GameUI->LabelText(TEXT("HudBoss")).Contains(TEXT("秒")))) return true;
                if ((Probe == EProbe::EarlyDodge || Probe == EProbe::TimedDodge) &&
                    !Test.TestTrue(CaseName() + TEXT(" stays in the actual attack area when it hits"),
                        DodgeLead > 0.f && Shape.Contains2D(Player->GetActorLocation()))) return true;
                if (!Test.TestEqual(CaseName() + TEXT(" applies the expected damage at impact"),
                    HealthBefore - Player->Health->CurrentHealth, bDamage ? Damage : 0.f)) return true;
                Test.AddInfo(FString::Printf(TEXT("Warden031 %s: lead=%.3f damage=%.0f"), *CaseName(),
                    DodgeLead, HealthBefore - Player->Health->CurrentHealth));
                Boss->Destroy();
                if (AdvanceCase()) return false;
                if (bMage)
                {
                    UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
                    return true;
                }
                Player->Health->SetDamageImmunity(0.f);
                Player->Health->ReceiveDamage(5000.f);
                Player->ReturnOrRetry();
                bMage = true;
                Step = EStep::Town;
                break;
            }
            }
            return false;
        }

    private:
        FString CaseName() const
        {
            return FString::Printf(TEXT("%s/%s/%s"), bMage ? TEXT("Mage") : TEXT("Warrior"),
                MoveNames[MoveIndex], ProbeNames[static_cast<int32>(Probe)]);
        }

        bool AdvanceCase()
        {
            Step = EStep::Setup;
            if (Probe != EProbe::TimedDodge)
            {
                Probe = static_cast<EProbe>(static_cast<int32>(Probe) + 1);
                if (MoveIndex == 0 && Probe == EProbe::OutsideSide) Probe = EProbe::EarlyDodge;
                return true;
            }
            Probe = EProbe::InsideRim;
            MoveIndex = (MoveIndex + 1) % UE_ARRAY_COUNT(Moves);
            return MoveIndex != 0;
        }

        static void Place(AARPlayerCharacter& Player, FVector Position)
        {
            Player.GetCharacterMovement()->StopMovementImmediately();
            Player.SetActorLocationAndRotation(Position, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
            Player.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Player.ConsumeMovementInputVector();
        }

        bool MatchesWarningMesh(AARBoss& Warden, bool bSlam) const
        {
            const auto* Mesh = Warden.Telegraph->GetProcMeshSection(0);
            if (!Mesh || !Warden.Telegraph->IsVisible() || !Warden.Telegraph->GetComponentLocation().Equals(Shape.Center, .1f))
                return false;
            float Furthest = 0.f, Left = 0.f, Right = 0.f;
            for (const auto& Vertex : Mesh->ProcVertexBuffer)
            {
                const FVector Offset = Vertex.Position.GetSafeNormal2D();
                const float Angle = FMath::RadiansToDegrees(FMath::Atan2(
                    FVector::CrossProduct(Shape.Forward, Offset).Z, FVector::DotProduct(Shape.Forward, Offset)));
                Left = FMath::Min(Left, Angle);
                Right = FMath::Max(Right, Angle);
                Furthest = FMath::Max(Furthest, Vertex.Position.Size2D());
            }
            return FMath::IsNearlyEqual(Furthest, Shape.Radius, .05f) &&
                (bSlam || (FMath::IsNearlyEqual(-Left, Shape.HalfAngle, .05f) &&
                    FMath::IsNearlyEqual(Right, Shape.HalfAngle, .05f)));
        }

        bool ShouldCapture() const
        {
            const auto CaptureProbe = Moves[MoveIndex] == EARWardenAttack::Sweep ? EProbe::OutsideRim : EProbe::TimedDodge;
            return bCapture && Probe == CaptureProbe && bMage == (MoveIndex != 0);
        }

        void Frame(APlayerController& PC, UWorld& World)
        {
            auto* Camera = World.SpawnActor<ACameraActor>();
            if (!Camera) return;
            const FVector Focus = Shape.Center + Shape.Forward * (MoveIndex == 0 ? -28.f : 77.f) + FVector(0, 0, 15.f);
            const FVector Offset(190, -920, 850);
            Camera->GetCameraComponent()->SetFieldOfView(60.f);
            Camera->SetActorLocationAndRotation(Focus + Offset, (-Offset).Rotation());
            PC.SetViewTarget(Camera);
        }

        FAutomationTestBase& Test;
        EStep Step = EStep::Town;
        EProbe Probe = EProbe::InsideRim;
        const double Deadline = FPlatformTime::Seconds() + 110.;
        const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("ARCaptureWardenTiming"));
        bool bMage = false;
        bool bCaptured = false;
        int32 MoveIndex = 0;
        float ImpactAt = 0.f;
        float HealthBefore = 0.f;
        float DodgeLead = 0.f;
        FVector Arena = FVector::ZeroVector;
        FVector Target = FVector::ZeroVector;
        FARWardenFootprint Shape;
        TWeakObjectPtr<AARBoss> Boss;
    };
}

bool FARWardenTimingTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")))
    {
        AddError(TEXT("Use Map_Hub -game -ARTestProfile -ARExpeditionSeed=9 -UseFixedTimeStep -FPS=60."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FTestWardenTiming(*this));
    return true;
}
#endif
