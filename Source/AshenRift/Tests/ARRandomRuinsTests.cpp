#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "UnrealClient.h"
#include "../ARBranchWing.h"
#include "../AREnemyVariants.h"
#include "../ARExpeditionSite.h"
#include "../ARGameWidget.h"
#include "../ARHealthComponent.h"
#include "../ARInventoryComponent.h"
#include "../ARProfile.h"
#include "../ARProgression.h"
#include "../ARPrototype.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARRandomRuinsTest, "AshenRift.Integration.RandomRuins",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
constexpr int32 Room(EARBranchRoom Value) { return static_cast<int32>(Value); }

class FARRandomRuinsCommand : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    int32 Stage = 0;
    int32 Seed;
    int32 RetreatStep = 0;
    int32 BankedGold = 0;
    int32 BankedRunes = 0;
    int32 SideRunes = 0;
    int32 BankedPotions = 0;
    float CaptureAt = 0;
    float DeepStarted = 0;
    bool bCaptured = false;
    TArray<FVector> Retreat;
    const double Deadline = FPlatformTime::Seconds() + 95;

    bool DefeatEncounter(UWorld* World, const AARExpeditionBranchWing* Wing, EARBranchRoom Encounter)
    {
        for (TActorIterator<AAREnemy> It(World); It; ++It)
        {
            if (Wing->RoomAt(It->GetActorLocation()) != Room(Encounter)) continue;
            It->Health->ReceiveDamage(5000);
            return true;
        }
        return false;
    }

    bool CheckGuardHall(UWorld* World, const AARExpeditionBranchWing* Wing)
    {
        const FVector Center = Wing->Center(Room(EARBranchRoom::Guard));
        for (TActorIterator<AActor> It(World); It; ++It)
        {
            if (!It->ActorHasTag(TEXT("BranchModule")) || !It->GetActorLocation().Equals(Center)) continue;
            TArray<UInstancedStaticMeshComponent*> Batches;
            It->GetComponents(Batches);
            int32 Columns = 0, Barricades = 0;
            for (const auto* Batch : Batches)
            {
                const FString Mesh = GetNameSafe(Batch->GetStaticMesh());
                if (Mesh == TEXT("SM_pillar_decorated")) Columns += Batch->GetInstanceCount();
                if (Mesh == TEXT("SM_wall_half_endcap")) Barricades += Batch->GetInstanceCount();
            }
            const auto Layout = Wing->Plan().GuardLayout;
            return Test.TestTrue(TEXT("The spawned hall contains the cover selected by the seed"),
                Columns == (Layout == EARRuinsGuardLayout::Columns ? 3 : Layout == EARRuinsGuardLayout::Open ? 1 : 0) &&
                Barricades == (Layout == EARRuinsGuardLayout::Barricades ? 2 : 0));
        }
        Test.AddError(TEXT("Missing Guard room shell"));
        return false;
    }

    bool ClaimSideRoom(UWorld* World, AARExpeditionBranchWing* Wing, AARPlayerCharacter* Player,
        UARGameWidget* UI, UARRunGameInstance* State)
    {
        const int32 Side = Room(EARBranchRoom::SideRoom);
        const bool bRunes = Wing->Plan().SideRoom == EARRuinsSideRoom::Reliquary;
        SideRunes = bRunes ? AARBranchCache::RewardAmount : 0;
        const int32 SidePotions = bRunes ? 0 : AARBranchCache::RewardAmount;
        const int32 Before = Player->Inventory->Count(TEXT("Potion"));
        const int32 RunesBefore = State->RunRunes;
        BankedPotions = State->Profile->Stash.FindRef(TEXT("Potion")) + Before + SidePotions;
        Player->SetActorLocation(Wing->Goal(Side) + FVector(0, 0, 105));
        if (!Test.TestTrue(TEXT("The side room only spawns a guard in the reliquary"),
            Wing->RoomAt(Player->GetActorLocation()) == Side && Wing->LivingEnemies(Side) == (bRunes ? 1 : 0))) return false;
        if (bRunes)
        {
            Player->Interact();
            if (!Test.TestTrue(TEXT("The runes remain locked while their guard lives"), !Wing->WasSideRewardClaimed() &&
                State->RunRunes == RunesBefore && DefeatEncounter(World, Wing, EARBranchRoom::SideRoom))) return false;
        }
        Player->Interact();
        Player->Interact();
        if (!Test.TestTrue(TEXT("The side room grants its reward once"), Wing->WasSideRewardClaimed() &&
            State->RunRunes == RunesBefore + SideRunes && Player->Inventory->Count(TEXT("Potion")) == Before + SidePotions))
            return false;
        Player->ToggleBranchMap();
        UI->Refresh();
        return Test.TestTrue(TEXT("The route map displays the claimed reward"),
            UI->LabelText(TEXT("RuinsSideRoomStatus")).Contains(TEXT("已领取")) &&
            UI->ExecuteAction(TEXT("Close")));
    }

    bool CheckNavigation(UWorld* World, AARPlayerCharacter* Player, AARExpeditionBranchWing* Wing)
    {
        const FVector Stand(0, 0, 105);
        const FVector Exit = Wing->Goal(Room(EARBranchRoom::Exit)) + Stand;
        for (int32 Index = 0; Index < Wing->Plan().Cells.Num(); ++Index)
        {
            const auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
                World, Wing->Center(Index) + FVector(205, 120, 105), Exit, Player);
            if (!Path || !Path->IsValid() || Path->IsPartial())
            {
                Test.AddError(FString::Printf(TEXT("Room %d has no complete path to extraction"), Index));
                return false;
            }
        }
        const FVector Boss = Wing->Center(Room(EARBranchRoom::Boss));
        for (const EARBranchRoom Neighbor : { EARBranchRoom::Elite, EARBranchRoom::DeepExit })
        {
            const FVector To = Wing->Center(Room(Neighbor));
            const FVector Direction = (To - Boss).GetSafeNormal2D();
            const FVector Door = (Boss + To) * .5f + Stand;
            FHitResult Hit;
            const bool bBlocked = World->SweepSingleByChannel(Hit, Door - Direction * 140, Door + Direction * 140,
                FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(42, 96),
                FCollisionQueryParams(SCENE_QUERY_STAT(ARRuinsBossDoor), false, Player));
            if (!Test.TestFalse(TEXT("A player-size capsule can cross both boss room doorways"), bBlocked)) return false;
        }
        return true;
    }

public:
    FARRandomRuinsCommand(FAutomationTestBase& InTest, int32 InSeed) : Test(InTest), Seed(InSeed) {}
    bool Update() override
    {
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Random Ruins timed out at stage %d"), Stage));
            return true;
        }
        UWorld* World = nullptr;
        for (const auto& Context : GEngine->GetWorldContexts())
            if (Context.WorldType == EWorldType::Game) World = Context.World();
        auto* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
        auto* Player = PC ? Cast<AARPlayerCharacter>(PC->GetPawn()) : nullptr;
        auto* HUD = PC ? Cast<AARPrototypeHUD>(PC->GetHUD()) : nullptr;
        auto* UI = HUD ? HUD->GameUI : nullptr;
        auto* Mode = World ? World->GetAuthGameMode<AARPrototypeGameMode>() : nullptr;
        auto* State = World ? World->GetGameInstance<UARRunGameInstance>() : nullptr;
        if (!Player || !UI || !Mode || !State || !State->Profile ||
            !State->GetProfileSlot().StartsWith(TEXT("AshenRift_Automation_"))) return false;
        AARExpeditionBranchWing* Wing = nullptr;
        for (TActorIterator<AARExpeditionBranchWing> It(World); It; ++It)
            if (It->bStandalone) Wing = *It;
        const bool bInRuins = World->GetMapName().EndsWith(TEXT("Map_RandomRuins")) &&
            Wing && Wing->IsBuilt() && State->Phase == EARRunPhase::InDungeon && World->GetTimeSeconds() > 1.f;
        const auto* Deep = Wing ? Wing->DeepExtractionPortal() : nullptr;
        const FVector Stand(0, 0, 105);
        switch (Stage)
        {
        case 0:
            if (!Mode->IsExpeditionTown()) return false;
            State->Profile->Stash.Add(TEXT("IronSword"), 1);
            Player->ToggleCamp();
            UI->Refresh();
            if (!Test.TestTrue(TEXT("The town offers a separate Ruins button and prepares equipment"),
                UI->FindAction(TEXT("DeployRuins")) && State->AdjustLoadout(TEXT("IronSword"), 1, Player))) return true;
            if (!Test.TestTrue(TEXT("The new button queues Ruins travel before debiting gear"),
                UI->ExecuteAction(TEXT("DeployRuins")) && State->PendingExpeditionTier == 1 &&
                State->Profile->Stash.FindRef(TEXT("IronSword")) == 1)) return true;
            Stage = 1;
            return false;
        case 1:
        {
            if (!bInRuins) return false;
            int32 Modules = 0, Portals = 0, Bosses = 0;
            const AARRangedEnemy* EntranceHexer = nullptr;
            for (TActorIterator<AActor> It(World); It; ++It)
            {
                if (It->ActorHasTag(TEXT("BranchModule"))) ++Modules;
                if (Cast<AARPortal>(*It)) ++Portals;
                if (Cast<AARBoss>(*It)) ++Bosses;
                if (const auto* Hexer = Cast<AARRangedEnemy>(*It))
                    if (Wing->RoomAt(Hexer->GetActorLocation()) == Room(EARBranchRoom::Guard)) EntranceHexer = Hexer;
            }
            if (!Test.TestTrue(TEXT("Independent map starts in a generated entry room with one boss and two exits"),
                Modules == Room(EARBranchRoom::Count) && Portals == 2 && Bosses == 1 &&
                IsValid(Deep) && Deep->IsSealed() && Deep->BonusRunes() == 2 &&
                Wing->RoomAt(Player->GetActorLocation()) == Room(EARBranchRoom::Entry) &&
                Wing->LivingEnemies(Room(EARBranchRoom::Boss)) == 1 && State->Seed == Seed &&
                State->ExpeditionTier == 1 && Player->Inventory->Count(TEXT("IronSword")) == 1 &&
                State->Profile->Stash.FindRef(TEXT("IronSword")) == 0)) return true;
            if (!Test.TestTrue(TEXT("Only the entrance Hexer funds early progression with one rune"),
                EntranceHexer && EntranceHexer->RuneReward == 1)) return true;
            if (!CheckGuardHall(World, Wing) || !CheckNavigation(World, Player, Wing)) return true;
            const FVector Entry = Player->GetActorLocation();
            Player->SetActorLocation(Deep->GetActorLocation() + Stand);
            Player->Interact();
            if (!Test.TestTrue(TEXT("A living elite blocks the gold portal and explains how to open it"),
                State->Phase == EARRunPhase::InDungeon && UI->LabelText(TEXT("HudContext")).Contains(TEXT("击败精英")))) return true;
            Player->SetActorLocation(Entry);
            Player->ToggleBranchMap();
            if (!Test.TestTrue(TEXT("M shows a trackable boss and gold portal with its sealed reward preview"),
                UI->CurrentScreen() == EARUIScreen::BranchMap && UI->FindAction(TEXT("TrackBranchRoom"), Room(EARBranchRoom::Boss)) &&
                UI->LabelText(TEXT("BranchEnemies")).Contains(TEXT("首领 1")) &&
                UI->LabelText(TEXT("BossRouteStatus")).Contains(TEXT("守望者可绕行")) &&
                UI->LabelText(TEXT("BossRouteStatus")).Contains(TEXT("符文护符")) &&
                UI->FindAction(TEXT("TrackBranchRoom"), Room(EARBranchRoom::DeepExit)) &&
                UI->LabelText(TEXT("DeepExitStatus")).Contains(TEXT("额外 2 枚符文")))) return true;
            const int32 Side = Room(EARBranchRoom::SideRoom);
            const bool bRunes = Wing->Plan().SideRoom == EARRuinsSideRoom::Reliquary;
            if (!Test.TestTrue(TEXT("The side room is trackable and telegraphs its reward and threat"),
                UI->FindAction(TEXT("TrackBranchRoom"), Side) &&
                UI->LabelText(TEXT("RuinsSideRoomStatus")).Contains(bRunes ? TEXT("2 枚符文  ·  有守卫") : TEXT("2 瓶治疗药水  ·  可领取"))))
                return true;
            CaptureAt = World->GetTimeSeconds() + .36f;
            Stage = 2;
            return false;
        }
        case 2:
        {
            if (FScreenshotRequest::IsScreenshotRequested()) return false;
            if (!bCaptured && FParse::Param(FCommandLine::Get(), TEXT("ARCaptureRuins")))
            {
                if (World->GetTimeSeconds() < CaptureAt) return false;
                bCaptured = true;
                const FString File = FString::Printf(TEXT("RuinsRoute_Seed%d.png"), Seed);
                FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(), File), true, false);
                return false;
            }
            const int32 Side = Room(EARBranchRoom::SideRoom);
            if (!Test.TestTrue(TEXT("Selecting the side room tracks its chest on the HUD"),
                UI->ExecuteAction(TEXT("TrackBranchRoom"), Side) &&
                UI->LabelText(TEXT("HudRoute")).Contains(Wing->Name(Side)))) return true;
            Player->ToggleBranchMap();
            if (!Test.TestTrue(TEXT("Tracking extraction closes the map and supplies walking guidance"),
                UI->ExecuteAction(TEXT("TrackBranchRoom"), Room(EARBranchRoom::DeepExit)) &&
                UI->LabelText(TEXT("HudRoute")).Contains(TEXT("深层撤离")))) return true;
            if (!Test.TestTrue(TEXT("The real elite defeat unseals the deep portal"),
                DefeatEncounter(World, Wing, EARBranchRoom::Elite) && !Deep->IsSealed())) return true;
            Player->SetActorLocation(Deep->GetActorLocation() + Stand);
            Player->Interact();
            if (!Test.TestTrue(TEXT("The gold portal channels for five seconds with no upfront reward"),
                State->Phase == EARRunPhase::Extracting && Player->ExtractionRemaining() > 4.9f && State->RunRunes == 0)) return true;
            Player->SetActorLocation(Wing->Goal(Room(EARBranchRoom::Exit)) + Stand);
            Stage = 3;
            return false;
        }
        case 3:
        {
            if (State->Phase == EARRunPhase::Extracting) return false;
            if (!Test.TestTrue(TEXT("Leaving the gold portal cancels the channel without awarding runes"),
                State->Phase == EARRunPhase::InDungeon && State->RunRunes == 0)) return true;
            Player->SetActorLocation(Deep->GetActorLocation() + Stand);
            Player->Interact();
            if (!Test.TestTrue(TEXT("The gold portal can start a new channel after leaving"),
                State->Phase == EARRunPhase::Extracting)) return true;
            Player->Health->ReceiveDamage(1);
            if (!Test.TestTrue(TEXT("Damage interrupts the gold portal without paying a bonus"),
                State->Phase == EARRunPhase::InDungeon && State->RunRunes == 0)) return true;
            Player->SetActorLocation(Wing->Goal(Room(EARBranchRoom::Exit)) + Stand);
            Player->Interact();
            const float BlueSeconds = Player->ExtractionRemaining();
            const int32 LivingBosses = Wing->LivingEnemies(Room(EARBranchRoom::Boss));
            if (!Test.TestTrue(FString::Printf(TEXT("The portal works while the optional boss is still alive (phase %d, %.7f seconds, %d bosses)"),
                static_cast<int32>(State->Phase), BlueSeconds, LivingBosses),
                State->Phase == EARRunPhase::Extracting && FMath::IsNearlyEqual(BlueSeconds, 3.f, .01f) &&
                LivingBosses == 1)) return true;
            Stage = 4;
            return false;
        }
        case 4:
            if (State->Phase != EARRunPhase::Result) return false;
            if (!Test.TestTrue(TEXT("Early extraction stores the carried item and unlocks tier two without a boss kill"),
                State->Summary.bSuccess && !State->Summary.bBossDefeated && State->Summary.ExtractionBonusRunes == 0 &&
                !State->Summary.bFirstRuinsGuideCompleted && !State->Profile->bCompletedFirstRuinsGuide &&
                State->Profile->BankRunes == 0 && State->HighestExpeditionTier() == 2 &&
                State->Profile->Stash.FindRef(TEXT("IronSword")) == 1)) return true;
            Player->ReturnOrRetry();
            Stage = 5;
            return false;
        case 5:
            if (!Mode->IsExpeditionTown()) return false;
            Player->ToggleCamp(); UI->Refresh();
            if (!Test.TestTrue(TEXT("The town previews the actual tier-two Ruins stats and portal reward"),
                UI->LabelText(TEXT("RuinsDifficulty")).Contains(TEXT("生命 +15%")) &&
                UI->LabelText(TEXT("RuinsDifficulty")).Contains(TEXT("伤害 +8%")) &&
                UI->LabelText(TEXT("RuinsDifficulty")).Contains(TEXT("额外 3")))) return true;
            if (!Test.TestTrue(TEXT("The next Ruins departure defaults to the newly unlocked tier"),
                State->SelectedExpeditionTier() == 2 && UI->ExecuteAction(TEXT("DeployRuins")))) return true;
            Stage = 6;
            return false;
        case 6:
        {
            if (!bInRuins) return false;
            AARBoss* Boss = nullptr;
            for (TActorIterator<AARBoss> It(World); It; ++It) Boss = *It;
            if (!Test.TestTrue(TEXT("Boss is in the end room and inherits tier two scaling"),
                Boss && Wing->RoomAt(Boss->GetActorLocation()) == Room(EARBranchRoom::Boss) &&
                Boss->DropItemID == Wing->BossReward() && State->ExpeditionTier == 2 && Deep->BonusRunes() == 3 &&
                FMath::IsNearlyEqual(Boss->Health->MaxHealth, Boss->GetClass()->GetDefaultObject<AARBoss>()->Health->MaxHealth * 1.15f) &&
                FMath::IsNearlyEqual(Boss->Damage, Boss->GetClass()->GetDefaultObject<AARBoss>()->Damage * 1.08f))) return true;
            const FVector RescueStart = Wing->Center(Room(EARBranchRoom::Boss)) + Stand;
            Boss->Health->ReceiveDamage(5000);
            if (!Test.TestTrue(TEXT("The real boss death records the victory and clears the map threat"),
                State->bBossDefeated && Wing->LivingEnemies(Room(EARBranchRoom::Boss)) == 0)) return true;
            for (TActorIterator<AAREnemy> It(World); It; ++It) It->Destroy();
            Player->SetActorLocation(RescueStart);
            Player->ToggleBranchMap();
            if (!Test.TestTrue(TEXT("The route map updates after the Warden falls"),
                UI->LabelText(TEXT("BossRouteStatus")).Contains(TEXT("守望者已击败")) &&
                UI->ExecuteAction(TEXT("Close")))) return true;
            for (TActorIterator<AARLoot> It(World); It; ++It)
                if (Wing->RoomAt(It->GetActorLocation()) == Room(EARBranchRoom::Boss)) It->TryCollect(Player);
            if (!Test.TestTrue(TEXT("Boss loot is real inventory and run currency"),
                Player->Inventory->Count(Wing->BossReward()) == 1 && State->RunGold > 0 && State->RunRunes > 0)) return true;
            BankedGold = State->RunGold;
            BankedRunes = State->RunRunes;
            const auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
                World, Player->GetActorLocation(), Wing->Goal(Room(EARBranchRoom::Exit)) + Stand, Player);
            if (!Test.TestTrue(TEXT("The boss room has a walkable retreat path"), Path && Path->IsValid() && !Path->IsPartial())) return true;
            Retreat = Path->PathPoints;
            Player->GetCharacterMovement()->MaxWalkSpeed = 1050;
            Stage = 7;
            return false;
        }
        case 7:
            while (Retreat.IsValidIndex(RetreatStep) && FVector::DistSquared2D(Player->GetActorLocation(), Retreat[RetreatStep]) < FMath::Square(72.f))
                ++RetreatStep;
            if (Retreat.IsValidIndex(RetreatStep))
            {
                Player->AddMovementInput((Retreat[RetreatStep] - Player->GetActorLocation()).GetSafeNormal2D());
                return false;
            }
            Player->Interact();
            if (!Test.TestTrue(TEXT("The player walks back from the boss room and begins extraction"),
                State->Phase == EARRunPhase::Extracting)) return true;
            Stage = 8;
            return false;
        case 8:
            if (State->Phase != EARRunPhase::Result) return false;
            if (!Test.TestTrue(TEXT("Boss loot and tier three are banked once"),
                State->Summary.bSuccess && State->Summary.bBossDefeated && State->Profile->BankGold == BankedGold &&
                State->Profile->BankRunes == BankedRunes && State->HighestExpeditionTier() == 3 &&
                State->Profile->Stash.FindRef(AARExpeditionBranchWing::BossReward()) == 1)) return true;
            Player->ReturnOrRetry();
            Stage = 9;
            return false;
        case 9:
            if (!Mode->IsExpeditionTown()) return false;
            Player->ToggleCamp(); UI->Refresh();
            if (!Test.TestTrue(TEXT("The Ruins can be entered again at tier three"),
                UI->ExecuteAction(TEXT("DeployRuins")) && State->PendingExpeditionTier == 3)) return true;
            Stage = 10;
            return false;
        case 10:
            if (!bInRuins) return false;
            if (!Test.TestTrue(TEXT("Elite death alone unseals the tier-three portal and its four-rune bonus"),
                DefeatEncounter(World, Wing, EARBranchRoom::Elite) && !Deep->IsSealed() && Deep->BonusRunes() == 4 &&
                DefeatEncounter(World, Wing, EARBranchRoom::DeepExit))) return true;
            if (!ClaimSideRoom(World, Wing, Player, UI, State)) return true;
            Player->SetActorLocation(Deep->GetActorLocation() + Stand);
            Player->Interact();
            if (!Test.TestTrue(TEXT("The deep exit works while the boss is alive"),
                State->Phase == EARRunPhase::Extracting && State->RunRunes == SideRunes &&
                Wing->LivingEnemies(Room(EARBranchRoom::Boss)) == 1)) return true;
            DeepStarted = World->GetTimeSeconds();
            Stage = 11;
            return false;
        case 11:
        {
            if (State->Phase != EARRunPhase::Result) return false;
            BankedRunes += 4 + SideRunes;
            const auto* Saved = Cast<UARProfile>(UGameplayStatics::LoadGameFromSlot(State->GetProfileSlot(), 0));
            if (!Test.TestTrue(TEXT("The completed five-second gold channel saves collected and bonus runes exactly once"),
                World->GetTimeSeconds() - DeepStarted >= 4.99f && State->Summary.bSuccess && !State->Summary.bBossDefeated &&
                State->Summary.ExtractionBonusRunes == 4 && State->Summary.EarnedRunes == SideRunes &&
                UI->LabelText(TEXT("ResultBank")).Contains(TEXT("深层奖励 +4")) && Saved && Saved->BankRunes == BankedRunes &&
                Saved->Stash.FindRef(TEXT("Potion")) == BankedPotions &&
                State->Profile->BankRunes == BankedRunes && !State->SettleRun(true, Player->Inventory))) return true;
            Player->ReturnOrRetry();
            Stage = 12;
            return false;
        }
        case 12:
            if (!Mode->IsExpeditionTown()) return false;
            Player->ToggleCamp(); UI->Refresh();
            if (!Test.TestTrue(TEXT("The returning player can depart again at tier three"),
                UI->ExecuteAction(TEXT("DeployRuins")) && State->PendingExpeditionTier == 3)) return true;
            Stage = 13;
            return false;
        case 13:
            if (!bInRuins) return false;
            if (!Test.TestTrue(TEXT("The gold portal is sealed each run and reopens when its elite falls"),
                Deep->IsSealed() && DefeatEncounter(World, Wing, EARBranchRoom::Elite) && !Deep->IsSealed())) return true;
            State->AddCurrency(75, 2);
            Player->SetActorLocation(Deep->GetActorLocation() + Stand);
            Player->Interact();
            if (!Test.TestTrue(TEXT("The fatal hit occurs during the deep channel"), State->Phase == EARRunPhase::Extracting)) return true;
            Player->Health->ReceiveDamage(5000);
            if (!Test.TestTrue(TEXT("Death loses the current Ruins rewards and preserves the bank and tier"),
                State->ExpeditionTier == 3 && State->Phase == EARRunPhase::Result && !State->Summary.bSuccess && State->Summary.LostGold == 75 &&
                State->Summary.ExtractionBonusRunes == 0 && State->Profile->BankGold == BankedGold && State->Profile->BankRunes == BankedRunes &&
                State->HighestExpeditionTier() == 3)) return true;
            Player->ReturnOrRetry();
            Stage = 14;
            return false;
        case 14:
            if (!Mode->IsExpeditionTown()) return false;
            Test.TestTrue(TEXT("The death result returns to the town start"), State->Phase == EARRunPhase::Hub && Player->IsAtCamp());
            UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
            return true;
        }
        return true;
    }
};
}

bool FARRandomRuinsTest::RunTest(const FString& Parameters)
{
    int32 Seed = 0;
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")) ||
        !FParse::Value(FCommandLine::Get(), TEXT("ARExpeditionSeed="), Seed))
    { AddError(TEXT("Use -ARTestProfile and -ARExpeditionSeed=9.")); return false; }
    TSet<EARRuinsSideRoom> Branches;
    TSet<EARRuinsGuardLayout> HallLayouts;
    for (int32 Sample = 0; Sample < 128; ++Sample)
    {
        const auto Plan = FARBranchPlan::Generate(Sample, true);
        const auto Repeated = FARBranchPlan::Generate(Sample, true);
        TSet<FIntPoint> Cells;
        for (const FIntPoint& Cell : Plan.Cells) Cells.Add(Cell);
        int32 BossDoors = 0, DeepDoors = 0, SideDoors = 0;
        const int32 Side = Room(EARBranchRoom::SideRoom);
        for (const FIntPoint& Edge : Plan.Edges)
        {
            if (Edge.X == Room(EARBranchRoom::Boss) || Edge.Y == Room(EARBranchRoom::Boss)) ++BossDoors;
            if (Edge.X == Room(EARBranchRoom::DeepExit) || Edge.Y == Room(EARBranchRoom::DeepExit)) ++DeepDoors;
            if (Edge.X == Side || Edge.Y == Side) ++SideDoors;
            const FIntPoint Delta = Plan.Cells[Edge.X] - Plan.Cells[Edge.Y];
            if (!TestTrue(TEXT("Every doorway connects adjacent rooms"), FMath::Abs(Delta.X) + FMath::Abs(Delta.Y) == 1))
                return false;
        }
        const FIntPoint BossOffset = Plan.Cells[Room(EARBranchRoom::Boss)] - Plan.Cells[Room(EARBranchRoom::Elite)];
        const FIntPoint ExitOffset = Plan.Cells[Room(EARBranchRoom::DeepExit)] - Plan.Cells[Room(EARBranchRoom::Boss)];
        const int32 Parent = Room(Plan.SideRoom == EARRuinsSideRoom::Infirmary ? EARBranchRoom::Supplies : EARBranchRoom::Cache);
        Branches.Add(Plan.SideRoom);
        HallLayouts.Add(Plan.GuardLayout);
        if (!TestTrue(TEXT("Every seed reproduces ten unique rooms, the boss route and a single side-room entrance"),
            Cells.Num() == Room(EARBranchRoom::Count) && BossDoors == 2 && DeepDoors == 1 &&
            FMath::Abs(BossOffset.X) + FMath::Abs(BossOffset.Y) == 1 && FMath::Abs(ExitOffset.X) + FMath::Abs(ExitOffset.Y) == 1 &&
            Plan.Connects(Room(EARBranchRoom::Elite), Room(EARBranchRoom::Boss)) &&
            Plan.Connects(Room(EARBranchRoom::Boss), Room(EARBranchRoom::DeepExit)) &&
            SideDoors == 1 && Plan.Connects(Parent, Side) &&
            FMath::Abs(Plan.Cells[Side].X) <= 2 && FMath::Abs(Plan.Cells[Side].Y) <= 2 &&
            Plan.Cells == Repeated.Cells && Plan.Edges == Repeated.Edges &&
            Plan.SideRoom == Repeated.SideRoom && Plan.GuardLayout == Repeated.GuardLayout)) return false;
    }
    if (!TestTrue(TEXT("Seeds include both side rooms and all three guard hall layouts"),
        Branches.Num() == 2 && HallLayouts.Num() == 3)) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FARRandomRuinsCommand(*this, Seed));
    return true;
}
#endif
