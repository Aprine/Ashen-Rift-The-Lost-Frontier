#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "../ARGameWidget.h"
#include "../ARHealthComponent.h"
#include "../ARInventoryComponent.h"
#include "../ARProfile.h"
#include "../ARProfileStorage.h"
#include "../ARPrototype.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARSaveSlotsTest, "AshenRift.Integration.SaveSlots",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
    enum class EStep { Legacy, PlayTime, SecondSlot, Confirmation, DeleteAndReuse };

    FString ProfilePath(const FString& Slot)
    {
        return FPaths::ProjectSavedDir() / TEXT("SaveGames") / (Slot + TEXT(".sav"));
    }

    class FTestSaveSlots : public IAutomationLatentCommand
    {
    public:
        explicit FTestSaveSlots(FAutomationTestBase& InTest) : Test(InTest) {}

        ~FTestSaveSlots()
        {
            if (Root.IsEmpty()) return;
            IFileManager& Files = IFileManager::Get();
            for (const FString& Slot : { Root, Root + TEXT("_Slot2"), Root + TEXT("_Slot3") })
            {
                Files.Delete(*ProfilePath(Slot), false, true);
                Files.Delete(*ProfilePath(Slot + TEXT("_Backup")), false, true);
                Files.Delete(*(ProfilePath(Slot) + TEXT(".deleted")), false, true);
            }
        }

        bool Update() override
        {
            if (FPlatformTime::Seconds() > Deadline)
            {
                Test.AddError(FString::Printf(TEXT("Save slots fixture timed out at step %d"), int32(Step)));
                return true;
            }
            UWorld* World = nullptr;
            for (const auto& Context : GEngine->GetWorldContexts())
                if (Context.WorldType == EWorldType::Game) World = Context.World();
            auto* Controller = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
            auto* Player = Controller ? Cast<AARPlayerCharacter>(Controller->GetPawn()) : nullptr;
            auto* HUD = Controller ? Cast<AARPrototypeHUD>(Controller->GetHUD()) : nullptr;
            auto* State = World ? World->GetGameInstance<UARRunGameInstance>() : nullptr;
            if (!Player || !HUD || !HUD->GameUI || !State || !State->UsesSaveSlotPicker() ||
                !State->GetProfileSlot().StartsWith(TEXT("AshenRift_Automation_")) || !Player->IsAtCamp() ||
                FScreenshotRequest::IsScreenshotRequested()) return false;
            auto& UI = *HUD->GameUI;
            switch (Step)
            {
            case EStep::Legacy:
            {
                Root = State->GetProfileSlot();
                auto* Legacy = NewObject<UARProfile>();
                Legacy->BankGold = 56;
                Legacy->BankRunes = 3;
                Legacy->HighestExpeditionTier = 2;
                Legacy->Stash.Add(TEXT("LeatherArmor"), 1);
                Legacy->TalentRanks.Add(TEXT("Vitality"), 1);
                if (!Test.TestTrue(TEXT("A legacy save in the original slot opens the three-slot screen"),
                    ARProfileStorage::Write(Root, Legacy) && UI.CurrentScreen() == EARUIScreen::MainMenu &&
                    UI.ExecuteAction(TEXT("Start")) && UI.CurrentScreen() == EARUIScreen::SaveSlots)) return true;
                if (!Test.TestTrue(TEXT("Legacy details, file timestamp, and empty choices display independently"),
                    State->SaveSlotInfo(1).bReadable && !State->SaveSlotInfo(1).bHasPlayTime &&
                    State->SaveSlotInfo(1).LastSavedUtc != FDateTime::MinValue() &&
                    !State->SaveSlotInfo(2).bExists && !State->SaveSlotInfo(3).bExists &&
                    UI.FindAction(TEXT("AskDeleteSave"), 1) && !UI.FindAction(TEXT("AskDeleteSave"), 2))) return true;
                if (!Test.TestTrue(TEXT("The camp reloads legacy talents, tier and stash"),
                    UI.ExecuteAction(TEXT("OpenSaveSlot"), 1) && UI.CurrentScreen() == EARUIScreen::Camp &&
                    State->Profile->BankGold == 56 && State->Profile->BankRunes == 3 &&
                    State->SelectedExpeditionTier() == 2 && Player->Health->MaxHealth == 110.f &&
                    UI.ExecuteAction(TEXT("PreparePlus"), 2) && State->PreparedLoadout.Num() == 1)) return true;
                WaitUntil = FPlatformTime::Seconds() + 1.30;
                Step = EStep::PlayTime;
                break;
            }
            case EStep::PlayTime:
            {
                if (FPlatformTime::Seconds() < WaitUntil) return false;
                if (!Test.TestTrue(TEXT("Returning to title checkpoints play time and save date"),
                    UI.ExecuteAction(TEXT("ReturnToTitle")) && UI.ExecuteAction(TEXT("Start")) &&
                    State->SaveSlotInfo(1).bHasPlayTime && State->SaveSlotInfo(1).PlaySeconds >= 1 &&
                    State->SaveSlotInfo(1).LastSavedUtc > FDateTime::MinValue())) return true;
                if (bCapture)
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("SaveSlots036.png"), true, false);
                Step = EStep::SecondSlot;
                break;
            }
            case EStep::SecondSlot:
            {
                if (!Test.TestTrue(TEXT("Opening an empty slot creates only that profile and clears transient loadout"),
                    UI.ExecuteAction(TEXT("OpenSaveSlot"), 2) && State->ActiveSaveSlot() == 2 &&
                    State->GetProfileSlot() == Root + TEXT("_Slot2") && State->Profile->BankGold == 0 &&
                    State->TalentRank(TEXT("Vitality")) == 0 && State->PreparedLoadout.Num() == 0 &&
                    Player->Health->MaxHealth == 100.f && State->SaveSlotInfo(2).bHasPlayTime)) return true;
                if (!Test.TestTrue(TEXT("Only the selected save receives the loot and unlock, and death loses held items"),
                    State->BeginExpedition(19, Player->Inventory, 1) && !State->DeleteSaveSlot(1) &&
                    State->AddCurrency(26, 2) && Player->Inventory->TryAdd(TEXT("Potion"), 1) &&
                    State->BeginExtraction() && State->SettleRun(true, Player->Inventory) && State->ReturnToHub() &&
                    State->BeginRun(23, Player->Inventory) && State->AddCurrency(275, 0) &&
                    Player->Inventory->TryAdd(TEXT("IronSword"), 1) && State->SettleRun(false, Player->Inventory) &&
                    State->Summary.LostGold == 275 && State->ReturnToHub() &&
                    State->Profile->Stash.FindRef(TEXT("Potion")) == 1 &&
                    State->Profile->Stash.FindRef(TEXT("IronSword")) == 0 &&
                    State->SaveSlotInfo(2).BankGold == 26 && State->SaveSlotInfo(2).HighestTier == 2 &&
                    State->SaveSlotInfo(1).BankGold == 56)) return true;
                Player->ResetForHub();
                const TArray<uint8> TruncatedSave = {0, 0, 0, 0};
                if (!Test.TestTrue(TEXT("A damaged primary falls back only to the backup of the same slot"),
                    FFileHelper::SaveArrayToFile(TruncatedSave, *ProfilePath(State->GetProfileSlot())) &&
                    State->SaveSlotInfo(2).bRecoveredBackup && State->SaveSlotInfo(1).bReadable &&
                    !State->SaveSlotInfo(1).bRecoveredBackup)) return true;
                if (!Test.TestTrue(TEXT("Delete opens a confirmation and cancellation keeps the slot"),
                    UI.OpenMainMenu() && UI.ExecuteAction(TEXT("Start")) && UI.ExecuteAction(TEXT("AskDeleteSave"), 2) &&
                    UI.CurrentScreen() == EARUIScreen::ConfirmDeleteSave && UI.ExecuteAction(TEXT("SaveBack")) &&
                    State->SaveSlotInfo(2).bExists && UI.CurrentScreen() == EARUIScreen::SaveSlots)) return true;
                Step = EStep::Confirmation;
                break;
            }
            case EStep::Confirmation:
                if (!Test.TestTrue(TEXT("Deletion of occupied slot requires explicit confirmation"),
                    UI.ExecuteAction(TEXT("AskDeleteSave"), 2) && UI.FindAction(TEXT("ConfirmDeleteSave")))) return true;
                if (bCapture)
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("DeleteSave036.png"), true, false);
                Step = EStep::DeleteAndReuse;
                break;
            case EStep::DeleteAndReuse:
            {
                const FString Second = Root + TEXT("_Slot2");
                const FString Third = Root + TEXT("_Slot3");
                const TArray<uint8> Corrupt = {0, 0, 0, 0};
                TArray<uint8> OldBackup;
                const FString Backup = ProfilePath(Second + TEXT("_Backup"));
                if (!Test.TestTrue(TEXT("Deletion removes the primary and prevents stale backups from reappearing"),
                    FFileHelper::LoadFileToArray(OldBackup, *Backup) && UI.ExecuteAction(TEXT("ConfirmDeleteSave")) &&
                    UI.CurrentScreen() == EARUIScreen::SaveSlots && !IFileManager::Get().FileExists(*ProfilePath(Second)) &&
                    !IFileManager::Get().FileExists(*Backup) && !State->SaveSlotInfo(2).bExists &&
                    FFileHelper::SaveArrayToFile(OldBackup, *Backup) && !State->SaveSlotInfo(2).bExists)) return true;
                if (!Test.TestTrue(TEXT("Reusing a deleted slot cannot inherit a backup from its prior occupant"),
                    UI.ExecuteAction(TEXT("OpenSaveSlot"), 2) && State->Profile->BankGold == 0 &&
                    State->Profile->Stash.Num() == 0 && !IFileManager::Get().FileExists(*Backup))) return true;
                if (!Test.TestTrue(TEXT("A malformed third slot is preserved until deliberately deleted"),
                    FFileHelper::SaveArrayToFile(Corrupt, *ProfilePath(Third)) &&
                    UI.ExecuteAction(TEXT("ReturnToTitle")) && UI.ExecuteAction(TEXT("Start")) &&
                    State->SaveSlotInfo(3).bExists && !State->SaveSlotInfo(3).bReadable &&
                    !UI.ExecuteAction(TEXT("OpenSaveSlot"), 3) && State->ActiveSaveSlot() == 2 &&
                    UI.ExecuteAction(TEXT("AskDeleteSave"), 3) && UI.ExecuteAction(TEXT("ConfirmDeleteSave")) &&
                    UI.ExecuteAction(TEXT("OpenSaveSlot"), 3) && State->SaveSlotInfo(3).bReadable &&
                    State->ActiveSaveSlot() == 3 && State->SaveSlotInfo(1).BankGold == 56)) return true;
                State->SetPlayClockRunning(false);
                State->DeleteSaveSlot(3);
                return true;
            }
            }
            return false;
        }

    private:
        FAutomationTestBase& Test;
        EStep Step = EStep::Legacy;
        FString Root;
        const double Deadline = FPlatformTime::Seconds() + 55.;
        double WaitUntil = 0.;
        const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("ARCaptureSaveSlots"));
    };
}

bool FARSaveSlotsTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARSaveSlotsTest")))
    {
        AddError(TEXT("Run with Map_Hub -game -ARTestProfile -ARSaveSlotsTest."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FTestSaveSlots(*this));
    return true;
}
#endif
