#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "ImageUtils.h"
#include "HAL/PlatformTime.h"
#include "HAL/FileManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"
#include "../ARBranchWing.h"
#include "../ARGameWidget.h"
#include "../ARHealthComponent.h"
#include "../ARInventoryComponent.h"
#include "../ARProfile.h"
#include "../ARPrototype.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARFirstRuinsGuideTest, "AshenRift.Integration.FirstRuinsGuide",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
constexpr int32 ExitRoom = static_cast<int32>(EARBranchRoom::Exit);
constexpr int32 ShopRoom = static_cast<int32>(EARBranchRoom::Supplies);
enum class EGuideStage { Town, Arrival, WaitForEarlyLoot, Dodge, WaitForDodge, Collect, FindExit, Portal, Interrupt, Result, ReviewCamp };

class FARFirstRuinsGuideCommand : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    EGuideStage Stage = EGuideStage::Town;
    int32 Attempt = 0;
    const double Deadline = FPlatformTime::Seconds() + 88.;
    TWeakObjectPtr<AARLoot> StarterPotion;
    TWeakObjectPtr<AARExpeditionBranchWing> Wing;
    FString LastCapture;
    float CaptureReadyAt = 0.f;
    FDelegateHandle ScreenshotHook;
    bool bScreenshotWritten = false;
    FString BlockedSlotPath;
    const bool bCaptureReturn = FParse::Param(FCommandLine::Get(), TEXT("ARCaptureFirstReturn"));

    bool Next(EGuideStage NextStage)
    {
        Stage = NextStage;
        return false;
    }

    bool Capture(UWorld* World, const TCHAR* Name)
    {
        const bool bRequested = FString(Name).StartsWith(TEXT("FirstReturn037")) ? bCaptureReturn :
            FParse::Param(FCommandLine::Get(), TEXT("ARCaptureGuide"));
        if (Attempt != 1 || !bRequested) return true;
        if (LastCapture != Name)
        {
            LastCapture = Name;
            CaptureReadyAt = World->GetTimeSeconds() + .25f;
            return false;
        }
        if (CaptureReadyAt > 0.f && World->GetTimeSeconds() >= CaptureReadyAt)
        {
            // The viewport delegate supplies opaque pixels for the scene as well as the HUD.
            const FString Path = FPaths::ProjectSavedDir() / LastCapture;
            bScreenshotWritten = false;
            ScreenshotHook = UGameViewportClient::OnScreenshotCaptured().AddLambda(
                [this, Path](int32 Width, int32 Height, const TArray<FColor>& Bitmap)
                {
                    TArray<uint8> PNG;
                    FImageUtils::CompressImageArray(Width, Height, Bitmap, PNG);
                    bScreenshotWritten = FFileHelper::SaveArrayToFile(PNG, *Path);
                });
            FScreenshotRequest::RequestScreenshot(Path, true, false);
            CaptureReadyAt = 0.f;
            return false;
        }
        if (CaptureReadyAt > 0.f || FScreenshotRequest::IsScreenshotRequested()) return false;
        if (ScreenshotHook.IsValid())
        {
            UGameViewportClient::OnScreenshotCaptured().Remove(ScreenshotHook);
            ScreenshotHook.Reset();
            Test.TestTrue(TEXT("Native viewport saved the complete HUD capture"), bScreenshotWritten);
        }
        return true;
    }

public:
    explicit FARFirstRuinsGuideCommand(FAutomationTestBase& InTest) : Test(InTest) {}
    ~FARFirstRuinsGuideCommand()
    {
        if (ScreenshotHook.IsValid()) UGameViewportClient::OnScreenshotCaptured().Remove(ScreenshotHook);
        if (!BlockedSlotPath.IsEmpty()) IFileManager::Get().DeleteDirectory(*BlockedSlotPath, false, false);
    }

    bool Update() override
    {
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Guide timed out during attempt %d, stage %d"), Attempt, int32(Stage)));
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
        const auto Step = State->FirstRuinsStep();
        const FVector Stand(0, 0, 105);

        switch (Stage)
        {
        case EGuideStage::Town:
            if (!Mode->IsExpeditionTown() || State->Phase != EARRunPhase::Hub) return false;
            if (!Test.TestTrue(TEXT("The guide is hidden while preparing in town"),
                Step == EARFirstRuinsStep::None && UI->LabelText(TEXT("HudFirstRuins")).IsEmpty())) return true;
            Player->ToggleCamp();
            UI->Refresh();
            if (!Test.TestTrue(TEXT("The ruins button only advertises the guide until it has been saved"),
                UI->LabelText(TEXT("DeployRuinsLabel")).Contains(TEXT("新手")) == (Attempt < 2) &&
                UI->ExecuteAction(TEXT("DeployRuins")))) return true;
            return Next(EGuideStage::Arrival);

        case EGuideStage::Arrival:
            if (!World->GetMapName().EndsWith(TEXT("Map_RandomRuins")) || State->Phase != EARRunPhase::InDungeon ||
                World->GetTimeSeconds() < 1.f) return false;
            if (Attempt == 2)
            {
                Test.TestTrue(TEXT("A subsequent real ruins run has no guide"),
                    Step == EARFirstRuinsStep::None && UI->LabelText(TEXT("HudFirstRuins")).IsEmpty());
                const auto* Saved = Cast<UARProfile>(UGameplayStatics::LoadGameFromSlot(State->GetProfileSlot(), 0));
                Test.TestTrue(TEXT("The second run uses the selected tier and actually withdraws the prepared potion"),
                    Saved && Saved->FirstReturn.Stage == EARFirstReturnStage::Reviewed &&
                    Saved->Stash.FindRef(TEXT("Potion")) == 2 && Saved->BankGold == 32 &&
                    State->ExpeditionTier == 2 && Player->Inventory->Count(TEXT("Potion")) == 1);
                UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
                UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot() + TEXT("_Backup"), 0);
                return true;
            }
            if (!Test.TestTrue(TEXT("The first HUD prompt explains the real dodge and starts fresh after death"),
                Step == EARFirstRuinsStep::Dodge && UI->LabelText(TEXT("HudFirstRuins")).Contains(TEXT("1/3")) &&
                UI->LabelText(TEXT("HudFirstRuins")).Contains(TEXT("WASD")) &&
                !State->Profile->bCompletedFirstRuinsGuide)) return true;
            for (TActorIterator<AARExpeditionBranchWing> It(World); It; ++It)
                if (It->bStandalone && It->IsBuilt()) Wing = *It;
            for (TActorIterator<AARLoot> It(World); It; ++It)
                if (It->ItemID == TEXT("Potion")) StarterPotion = *It;
            if (!Test.TestTrue(TEXT("The guide uses the normal generated room, supplies and exit"),
                Wing.IsValid() && StarterPotion.IsValid() && Wing->RoomAt(StarterPotion->GetActorLocation()) ==
                static_cast<int32>(EARBranchRoom::Entry))) return true;
            if (!Capture(World, TEXT("FirstRuins022_Dodge.png"))) return false;
            // These backpack changes must not stand in for a world pickup.
            Player->Inventory->TryAdd(TEXT("Potion"), 1);
            Player->Inventory->TryRemove(TEXT("Potion"), 1);
            if (Attempt == 0)
            {
                Player->SetActorLocation(StarterPotion->GetActorLocation() + FVector(0, 0, 55));
                return Next(EGuideStage::WaitForEarlyLoot);
            }
            return Next(EGuideStage::Dodge);

        case EGuideStage::WaitForEarlyLoot:
            if (Player->Inventory->Count(TEXT("Potion")) != 2) return false;
            if (!Test.TestTrue(TEXT("Picking up first records the loot and leaves dodge as the next objective"),
                Step == EARFirstRuinsStep::Dodge)) return true;
            Player->SetActorLocation(Wing->StartingLocation());
            return Next(EGuideStage::Dodge);

        case EGuideStage::Dodge:
            Player->ToggleBranchMap();
            Player->Dodge();
            if (!Test.TestTrue(TEXT("An input blocked by the map does not count"),
                UI->CurrentScreen() == EARUIScreen::BranchMap && !Player->IsDodging() && Step == EARFirstRuinsStep::Dodge)) return true;
            Player->ToggleBranchMap();
            Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Player->SetActorRotation(FRotator(0, Wing->StartingYaw(), 0));
            Player->Dodge();
            if (!Test.TestTrue(TEXT("The start of a legal dodge is not yet a completed dodge"),
                Player->IsDodging() && State->FirstRuinsStep() == EARFirstRuinsStep::Dodge)) return true;
            return Next(EGuideStage::WaitForDodge);

        case EGuideStage::WaitForDodge:
            if (Player->IsDodging()) return false;
            if (!Test.TestTrue(TEXT("Completing a dodge advances to the first action still missing"),
                Step == (Attempt == 0 ? EARFirstRuinsStep::Extract : EARFirstRuinsStep::Loot))) return true;
            return Next(Attempt == 0 ? EGuideStage::FindExit : EGuideStage::Collect);

        case EGuideStage::Collect:
            if (!Test.TestTrue(TEXT("A completed dodge reveals the proximity pickup prompt"),
                UI->LabelText(TEXT("HudFirstRuins")).Contains(TEXT("2/3")) && StarterPotion.IsValid() &&
                Player->Inventory->Count(TEXT("Potion")) == 0)) return true;
            Player->SetActorLocation(StarterPotion->GetActorLocation() + FVector(0, 0, 55));
            return Next(EGuideStage::FindExit);

        case EGuideStage::FindExit:
            if (Step != EARFirstRuinsStep::Extract || !UI->LabelText(TEXT("HudRoute")).Contains(TEXT("蓝色撤离点"))) return false;
            if (!Test.TestTrue(TEXT("An actual pickup enables the blue exit directions and the third prompt"),
                !StarterPotion.IsValid() && Player->Inventory->Count(TEXT("Potion")) == 2 &&
                UI->LabelText(TEXT("HudFirstRuins")).Contains(TEXT("3/3")))) return true;
            if (!Capture(World, TEXT("FirstRuins022_Track.png"))) return false;
            if (Attempt == 1)
            {
                Player->ToggleBranchMap();
                if (!Test.TestTrue(TEXT("Manual map tracking can replace the suggested destination"),
                    UI->ExecuteAction(TEXT("TrackBranchRoom"), ShopRoom) &&
                    UI->LabelText(TEXT("HudRoute")).Contains(TEXT("补给")))) return true;
            }
            Player->SetActorLocation(Wing->Goal(ExitRoom) + Stand);
            return Next(EGuideStage::Portal);

        case EGuideStage::Portal:
            if (Attempt == 1 && !Test.TestTrue(TEXT("Fixture adds gold and runes to exercise supply prices"),
                State->AddCurrency(40, 1))) return true;
            Player->Interact();
            if (!Test.TestTrue(TEXT("The real blue portal starts its timer without marking the guide complete"),
                State->Phase == EARRunPhase::Extracting && !State->Profile->bCompletedFirstRuinsGuide &&
                Player->ExtractionRemaining() > 2.9f && UI->LabelText(TEXT("HudFirstRuins")).Contains(TEXT("留在")))) return true;
            if (Attempt == 1)
            {
                BlockedSlotPath = FPaths::ProjectSavedDir() / TEXT("SaveGames") / (State->GetProfileSlot() + TEXT(".sav"));
                if (!Test.TestTrue(TEXT("Fixture blocks only this isolated slot during the settlement"),
                    IFileManager::Get().MakeDirectory(*BlockedSlotPath, true))) return true;
                return Next(EGuideStage::Result);
            }
            Player->SetActorLocation(Wing->Goal(ExitRoom) + Stand + FVector(350, 0, 0));
            return Next(EGuideStage::Interrupt);

        case EGuideStage::Interrupt:
            if (State->Phase == EARRunPhase::Extracting) return false;
            if (!Test.TestTrue(TEXT("Leaving the portal keeps the third objective ready and saves nothing"),
                State->Phase == EARRunPhase::InDungeon && Step == EARFirstRuinsStep::Extract &&
                !State->Profile->bCompletedFirstRuinsGuide)) return true;
            Player->Health->ReceiveDamage(5000.f);
            return Next(EGuideStage::Result);

        case EGuideStage::Result:
            if (State->Phase == EARRunPhase::Settling && Attempt == 1 && !BlockedSlotPath.IsEmpty())
            {
                if (!Test.TestTrue(TEXT("A blocked settlement shows pending loot and offers only retry"),
                    !State->HasFirstReturnGuide() && UI->LabelText(TEXT("ResultLoot")).Contains(TEXT("待入库")) &&
                    UI->LabelText(TEXT("ResultReturn")).Contains(TEXT("重试保存")) &&
                    !UI->ExecuteAction(TEXT("PrepareNextRun")) &&
                    IFileManager::Get().DeleteDirectory(*BlockedSlotPath, true, false))) return true;
                BlockedSlotPath.Empty();
                if (!Test.TestTrue(TEXT("Retry commits the exact same settlement"), UI->ExecuteAction(TEXT("Return")))) return true;
            }
            if (State->Phase != EARRunPhase::Result) return false;
            if (Attempt == 0)
            {
                if (!Test.TestTrue(TEXT("Death after an interrupted attempt preserves no guide progress"),
                    !State->Summary.bSuccess && !State->Summary.bFirstRuinsGuideCompleted &&
                    !State->Profile->bCompletedFirstRuinsGuide && !State->HasFirstReturnGuide() &&
                    Step == EARFirstRuinsStep::None)) return true;
                ++Attempt;
                StarterPotion.Reset();
                Wing.Reset();
                Player->ReturnOrRetry();
                return Next(EGuideStage::Town);
            }
            {
                const auto* Saved = Cast<UARProfile>(UGameplayStatics::LoadGameFromSlot(State->GetProfileSlot(), 0));
                if (!Test.TestTrue(TEXT("The guide and starter loot survive a disk reload in the same settlement"),
                    Saved && Saved->bCompletedFirstRuinsGuide && Saved->Stash.FindRef(TEXT("Potion")) == 2 &&
                    Saved->HighestExpeditionTier == 2 && State->Summary.bSuccess && State->Summary.bFirstRuinsGuideCompleted &&
                    Saved->FirstReturn.Stage == EARFirstReturnStage::Ready && Saved->FirstReturn.Gold == 40 &&
                    Saved->FirstReturn.Runes == 1 && Saved->FirstReturn.Loot.FindRef(TEXT("Potion")) == 2 &&
                    Saved->FirstReturn.UnlockedTier == 2 && UI->LabelText(TEXT("ResultLoot")).Contains(TEXT("已入库")) &&
                    UI->LabelText(TEXT("ResultHint")).Contains(TEXT("首次出征已完成")))) return true;
                if (!Capture(World, bCaptureReturn ? TEXT("FirstReturn037_Result.png") : TEXT("FirstRuins022_Result.png")))
                    return false;
                if (!Test.TestTrue(TEXT("The settlement opens camp preparation through the real return action"),
                    UI->ExecuteAction(TEXT("PrepareNextRun")))) return true;
                return Next(EGuideStage::ReviewCamp);
            }

        case EGuideStage::ReviewCamp:
            if (!Mode->IsExpeditionTown() || World->GetTimeSeconds() < .6f) return false;
            if (!Test.TestTrue(TEXT("Arrival opens the real camp and presents the deposited items and available supplies"),
                UI->CurrentScreen() == EARUIScreen::Camp && UI->FindAction(TEXT("ReviewFirstReturn")) &&
                UI->LabelText(TEXT("FirstReturnDeposit")).Contains(TEXT("治疗药水 ×2")) &&
                UI->LabelText(TEXT("FirstReturnSupplies")).Contains(TEXT("皮甲 35")) &&
                UI->LabelText(TEXT("FirstReturnTier")).Contains(TEXT("已解锁 2 档")))) return true;
            if (!Capture(World, TEXT("FirstReturn037_Camp.png"))) return false;
            if (!Test.TestTrue(TEXT("Affordability, planned carry and selected difficulty update through real buttons"),
                UI->ExecuteAction(TEXT("CampPurchase"), 4) && State->Profile->BankGold == 32 &&
                !UI->LabelText(TEXT("FirstReturnSupplies")).Contains(TEXT("皮甲 35")) &&
                UI->ExecuteAction(TEXT("PreparePlus"), 4) &&
                UI->LabelText(TEXT("FirstReturnCarry")).Contains(TEXT("1 件")) &&
                UI->ExecuteAction(TEXT("SelectTier"), 1) &&
                UI->LabelText(TEXT("FirstReturnTier")).Contains(TEXT("选中 1 档")) &&
                UI->ExecuteAction(TEXT("SelectTier"), 2))) return true;
            if (!Test.TestTrue(TEXT("Review saves only the guide flag and reuses the normal camp and deployment"),
                UI->ExecuteAction(TEXT("ReviewFirstReturn")) && !State->HasFirstReturnGuide() &&
                !UI->FindAction(TEXT("ReviewFirstReturn")) &&
                !UI->LabelText(TEXT("DeployRuinsLabel")).Contains(TEXT("新手")) &&
                UI->ExecuteAction(TEXT("DeployRuins")))) return true;
            ++Attempt;
            StarterPotion.Reset();
            Wing.Reset();
            return Next(EGuideStage::Arrival);
        }
        return true;
    }
};
}

bool FARFirstRuinsGuideTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")))
    {
        AddError(TEXT("Run this test from Map_Hub with -ARTestProfile."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FARFirstRuinsGuideCommand(*this));
    return true;
}
#endif
