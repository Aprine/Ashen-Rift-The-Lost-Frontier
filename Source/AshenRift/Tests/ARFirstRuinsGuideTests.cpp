#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "ImageUtils.h"
#include "HAL/PlatformTime.h"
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
enum class EGuideStage { Town, Arrival, WaitForEarlyLoot, Dodge, WaitForDodge, Collect, FindExit, Portal, Interrupt, Result };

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

    bool Next(EGuideStage NextStage)
    {
        Stage = NextStage;
        return false;
    }

    bool Capture(UWorld* World, const TCHAR* Name)
    {
        if (Attempt != 1 || !FParse::Param(FCommandLine::Get(), TEXT("ARCaptureGuide"))) return true;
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
                UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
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
            Player->Interact();
            if (!Test.TestTrue(TEXT("The real blue portal starts its timer without marking the guide complete"),
                State->Phase == EARRunPhase::Extracting && !State->Profile->bCompletedFirstRuinsGuide &&
                Player->ExtractionRemaining() > 2.9f && UI->LabelText(TEXT("HudFirstRuins")).Contains(TEXT("留在")))) return true;
            if (Attempt == 1) return Next(EGuideStage::Result);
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
            if (State->Phase != EARRunPhase::Result) return false;
            if (Attempt == 0)
            {
                if (!Test.TestTrue(TEXT("Death after an interrupted attempt preserves no guide progress"),
                    !State->Summary.bSuccess && !State->Summary.bFirstRuinsGuideCompleted &&
                    !State->Profile->bCompletedFirstRuinsGuide && Step == EARFirstRuinsStep::None)) return true;
            }
            else
            {
                const auto* Saved = Cast<UARProfile>(UGameplayStatics::LoadGameFromSlot(State->GetProfileSlot(), 0));
                if (!Test.TestTrue(TEXT("The guide and starter loot survive a disk reload in the same settlement"),
                    Saved && Saved->bCompletedFirstRuinsGuide && Saved->Stash.FindRef(TEXT("Potion")) == 2 &&
                    Saved->HighestExpeditionTier == 2 && State->Summary.bSuccess && State->Summary.bFirstRuinsGuideCompleted &&
                    UI->LabelText(TEXT("ResultHint")).Contains(TEXT("首次出征已完成")))) return true;
                if (!Capture(World, TEXT("FirstRuins022_Result.png"))) return false;
            }
            ++Attempt;
            StarterPotion.Reset();
            Wing.Reset();
            Player->ReturnOrRetry();
            return Next(EGuideStage::Town);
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
