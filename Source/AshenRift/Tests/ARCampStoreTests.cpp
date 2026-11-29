#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/PlatformFileManager.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"
#include "../ARBranchWing.h"
#include "../AREquipmentComponent.h"
#include "../ARGameWidget.h"
#include "../ARHealthComponent.h"
#include "../ARInventoryComponent.h"
#include "../ARProfile.h"
#include "../ARProfileStorage.h"
#include "../ARPrototype.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARCampStoreTest, "AshenRift.Integration.TownSupplyShop",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
    enum class EStep { EmptyCamp, Earn, BankGold, Buy, Capture, EquipWarrior, Extract, EquipMage, LoseLoadout };

    class FTestCampStore : public IAutomationLatentCommand
    {
    public:
        explicit FTestCampStore(FAutomationTestBase& InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() > Deadline)
            {
                Test.AddError(FString::Printf(TEXT("Camp store test timed out at step %d"), int32(Step)));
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
            if (!Player || !HUD || !HUD->GameUI || !Mode || !State || !State->Profile ||
                !State->GetProfileSlot().StartsWith(TEXT("AshenRift_Automation_"))) return false;
            auto* UI = HUD->GameUI;
            const float Now = World->GetTimeSeconds();
            if (FScreenshotRequest::IsScreenshotRequested()) return false;

            switch (Step)
            {
            case EStep::EmptyCamp:
                if (!Mode->IsExpeditionTown() || !Player->IsAtCamp()) return false;
                OpenCamp(*Player, *UI);
                if (!Test.TestTrue(TEXT("An empty bank shows the potion cost and blocks purchases"),
                    UI->LabelText(TEXT("CampOffer4")).Contains(TEXT("需 8 金币")) &&
                    UI->FindAction(TEXT("CampPurchase"), 4) && !UI->FindAction(TEXT("CampPurchase"), 4)->GetIsEnabled() &&
                    !State->BuyCampSupply(TEXT("Potion"), Player))) return true;
                State->Profile->bCompletedFirstRuinsGuide = true;
                if (!Depart(*State, *UI)) return true;
                Step = EStep::Earn;
                break;

            case EStep::Earn:
                if (!Player->CanPlay() || !IsRuins(*World) || Now < 1.f) return false;
                if (!Test.TestTrue(TEXT("The in-dungeon wallet cannot fund a town purchase"),
                    State->AddCurrency(140, 2) && State->RunGold == 140 &&
                    !State->BuyCampSupply(TEXT("Potion"), Player))) return true;
                if (!StartBlueExit(*World, *Player, *State)) return true;
                Step = EStep::BankGold;
                break;

            case EStep::BankGold:
                if (State->Phase != EARRunPhase::Result) return false;
                if (!Test.TestTrue(TEXT("The blue exit banks currency for a later expedition"),
                    State->Summary.bSuccess && State->Profile->BankGold == 140 && State->Profile->BankRunes == 2)) return true;
                Player->ReturnOrRetry();
                Step = EStep::Buy;
                break;

            case EStep::Buy:
            {
                if (!Mode->IsExpeditionTown() || !Player->IsAtCamp()) return false;
                OpenCamp(*Player, *UI);
                const FVector Camp = Player->GetActorLocation();
                Place(*Player, Camp + FVector(1000, 0, 0));
                if (!Test.TestFalse(TEXT("Purchases require being in camp"), State->BuyCampSupply(TEXT("Potion"), Player))) return true;
                Place(*Player, Camp);
                if (!Test.TestTrue(TEXT("The warrior sees only their weapon and the Warden charm stays off the menu"),
                    !UI->FindAction(TEXT("CampPurchase"), 3) && !State->BuyCampSupply(TEXT("RunicCharm"), Player) &&
                    !State->BuyCampSupply(TEXT("OakStaff"), Player) &&
                    UI->LabelText(TEXT("CampOffer1")) == TEXT("职业不符"))) return true;

#if PLATFORM_WINDOWS
                {
                    const FString Path = FPaths::ProjectSavedDir() / TEXT("SaveGames") / (State->GetProfileSlot() + TEXT(".sav"));
                    auto& Files = FPlatformFileManager::Get().GetPlatformFile();
                    const TUniquePtr<IFileHandle> Locked(Files.OpenRead(*Path));
                    if (!Test.TestTrue(TEXT("Lock just the isolated test profile"), Locked.IsValid())) return true;
                    if (!Test.TestFalse(TEXT("A blocked save prevents a successful purchase"),
                        UI->ExecuteAction(TEXT("CampPurchase"), 4))) return true;
                    if (!Test.TestTrue(TEXT("A failed purchase leaves cash and stock intact in memory and on disk"),
                        State->Profile->BankGold == 140 && State->Profile->Stash.FindRef(TEXT("Potion")) == 0 &&
                        MatchesSave(*State))) return true;
                    if (!Test.TestTrue(TEXT("The panel explains the failed purchase and retry"),
                        UI->LabelText(TEXT("ModalNotice")).Contains(TEXT("保存失败")))) return true;
                }
#endif
                if (!Test.TestTrue(TEXT("The purchase retries cleanly and deposits one bottle without preparing it"),
                    UI->ExecuteAction(TEXT("CampPurchase"), 4) && State->Profile->BankGold == 132 &&
                    State->Profile->Stash.FindRef(TEXT("Potion")) == 1 && State->PreparedLoadout.Num() == 0 &&
                    State->LastError.IsEmpty() && MatchesSave(*State))) return true;
                if (!Test.TestTrue(TEXT("The plus button marks only the gear the player wants to bring"),
                    UI->ExecuteAction(TEXT("PreparePlus"), 4) &&
                    UI->LabelText(TEXT("Stash4")).Contains(TEXT("库存 1 / 携带 1")))) return true;
                CaptureAt = Now + .16f;
                Step = EStep::Capture;
                break;
            }

            case EStep::Capture:
                if (bCapture && !bCaptured)
                {
                    if (Now < CaptureAt) return false;
                    bCaptured = true;
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("CampStore033.png"), true, false);
                    return false;
                }
                Step = EStep::EquipWarrior;
                break;

            case EStep::EquipWarrior:
                for (int32 Index = 0; Index < 4; ++Index)
                    if (!Test.TestTrue(TEXT("Each click buys one bottle"), UI->ExecuteAction(TEXT("CampPurchase"), 4))) return true;
                if (!Test.TestTrue(TEXT("Five bottles or owned gear disable that supply"),
                    State->Profile->Stash.FindRef(TEXT("Potion")) == 5 && !UI->FindAction(TEXT("CampPurchase"), 4)->GetIsEnabled() &&
                    !State->BuyCampSupply(TEXT("Potion"), Player) && UI->ExecuteAction(TEXT("CampPurchase"), 0) &&
                    !UI->FindAction(TEXT("CampPurchase"), 0)->GetIsEnabled() && !State->BuyCampSupply(TEXT("IronSword"), Player)))
                    return true;
                if (!Test.TestTrue(TEXT("Both class weapons and armor spend the expected permanent gold"),
                    UI->ExecuteAction(TEXT("CampPurchase"), 2) && UI->ExecuteAction(TEXT("Mage")) &&
                    UI->ExecuteAction(TEXT("CampPurchase"), 1) && UI->ExecuteAction(TEXT("Warrior")) &&
                    State->Profile->BankGold == 5 && State->Profile->BankRunes == 2 && MatchesSave(*State) &&
                    UI->ExecuteAction(TEXT("PreparePlus"), 0) && Depart(*State, *UI))) return true;
                Step = EStep::Extract;
                break;

            case EStep::Extract:
                if (!Player->CanPlay() || !IsRuins(*World) || Now < 1.f) return false;
                if (!Test.TestTrue(TEXT("The purchased sword auto-equips and the planned bottle is transferred"),
                    Player->Equipment->Weapon == TEXT("IronSword") && Player->Inventory->Count(TEXT("Potion")) == 1 &&
                    State->Profile->Stash.FindRef(TEXT("IronSword")) == 0 && State->Profile->Stash.FindRef(TEXT("Potion")) == 4 &&
                    State->Profile->Stash.FindRef(TEXT("LeatherArmor")) == 1 && MatchesSave(*State))) return true;
                Player->Health->ReceiveDamage(35.f);
                Player->UsePotion();
                if (!Test.TestTrue(TEXT("The bought potion works through normal use in the expedition"),
                    Player->Inventory->Count(TEXT("Potion")) == 0 && Player->Health->CurrentHealth > 65.f)) return true;
                if (!StartBlueExit(*World, *Player, *State)) return true;
                Step = EStep::EquipMage;
                break;

            case EStep::EquipMage:
                if (State->Phase == EARRunPhase::Result)
                {
                    if (!Test.TestTrue(TEXT("Extraction returns the sword and leaves the consumed bottle spent"),
                        State->Summary.bSuccess && State->Profile->Stash.FindRef(TEXT("IronSword")) == 1 &&
                        State->Profile->Stash.FindRef(TEXT("Potion")) == 4 && State->Profile->BankGold == 5 &&
                        MatchesSave(*State))) return true;
                    Player->ReturnOrRetry();
                    return false;
                }
                if (!Mode->IsExpeditionTown() || !Player->IsAtCamp()) return false;
                OpenCamp(*Player, *UI);
                if (!Test.TestTrue(TEXT("A fresh potion quote explains insufficient bank gold"),
                    !UI->FindAction(TEXT("CampPurchase"), 4)->GetIsEnabled() &&
                    UI->LabelText(TEXT("CampOffer4")).Contains(TEXT("需 8 金币")))) return true;
                if (!Test.TestTrue(TEXT("The mage can prepare the purchased staff and one remaining potion"),
                    UI->ExecuteAction(TEXT("Mage")) && UI->ExecuteAction(TEXT("PreparePlus"), 1) &&
                    UI->ExecuteAction(TEXT("PreparePlus"), 4) && Depart(*State, *UI))) return true;
                Step = EStep::LoseLoadout;
                break;

            case EStep::LoseLoadout:
                if (!Player->CanPlay() || !IsRuins(*World) || Now < 1.f) return false;
                if (!Test.TestTrue(TEXT("The mage actually enters with the purchased weapon"),
                    Player->Equipment->Weapon == TEXT("OakStaff") && Player->Inventory->Count(TEXT("Potion")) == 1 &&
                    State->AddCurrency(9, 0))) return true;
                Player->Health->ReceiveDamage(5000.f);
                Test.TestTrue(TEXT("Death loses only carried items and preserves the remaining bank and stash"),
                    State->Phase == EARRunPhase::Result && !State->Summary.bSuccess && State->Summary.LostGold == 9 &&
                    Player->Inventory->Items.Num() == 0 && State->Profile->BankGold == 5 && State->Profile->BankRunes == 2 &&
                    State->Profile->Stash.FindRef(TEXT("OakStaff")) == 0 &&
                    State->Profile->Stash.FindRef(TEXT("Potion")) == 3 &&
                    State->Profile->Stash.FindRef(TEXT("IronSword")) == 1 &&
                    State->Profile->Stash.FindRef(TEXT("LeatherArmor")) == 1 && MatchesSave(*State));
                UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
                UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot() + TEXT("_Backup"), 0);
                return true;
            }
            return false;
        }

    private:
        static void Place(AARPlayerCharacter& Player, FVector Location)
        {
            Player.GetCharacterMovement()->StopMovementImmediately();
            Player.SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
        }

        static void OpenCamp(AARPlayerCharacter& Player, UARGameWidget& UI)
        {
            if (!Player.bCampOpen) Player.ToggleCamp();
            UI.Refresh();
        }

        bool Depart(UARRunGameInstance& State, UARGameWidget& UI) const
        {
            return Test.TestTrue(TEXT("Use the normal Random Ruins departure button"),
                UI.ExecuteAction(TEXT("SelectTier"), 1) && State.SelectedExpeditionTier() == 1 &&
                UI.ExecuteAction(TEXT("DeployRuins")));
        }

        static bool IsRuins(const UWorld& World) { return World.GetMapName().EndsWith(TEXT("Map_RandomRuins")); }

        bool StartBlueExit(UWorld& World, AARPlayerCharacter& Player, UARRunGameInstance& State) const
        {
            for (TActorIterator<AARExpeditionBranchWing> It(&World); It; ++It)
                if (It->bStandalone && It->IsBuilt())
                {
                    Place(Player, It->Goal(static_cast<int32>(EARBranchRoom::Exit)) + FVector(0, 0, 105));
                    Player.Interact();
                    return Test.TestTrue(TEXT("Start a real blue extraction channel"), State.Phase == EARRunPhase::Extracting);
                }
            Test.AddError(TEXT("Random Ruins did not provide a blue exit."));
            return false;
        }

        static bool MatchesSave(const UARRunGameInstance& State)
        {
            bool bFound = false, bBackup = false;
            const auto* Saved = ARProfileStorage::Load(State.GetProfileSlot(), bFound, bBackup);
            return bFound && !bBackup && Saved && Saved->SaveVersion == 1 &&
                Saved->BankGold == State.Profile->BankGold && Saved->BankRunes == State.Profile->BankRunes &&
                Saved->Stash.OrderIndependentCompareEqual(State.Profile->Stash);
        }

        FAutomationTestBase& Test;
        EStep Step = EStep::EmptyCamp;
        const double Deadline = FPlatformTime::Seconds() + 65.;
        const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("ARCaptureCampStore"));
        float CaptureAt = 0.f;
        bool bCaptured = false;
    };
}

bool FARCampStoreTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")))
    {
        AddError(TEXT("Use Map_Hub -game -ARTestProfile -ARExpeditionSeed=9."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FTestCampStore(*this));
    return true;
}
#endif
