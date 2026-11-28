#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "HAL/PlatformFileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "../ARProfile.h"
#include "../ARProfileStorage.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARProfileStorageTest, "AshenRift.Core.ProfileStorage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FARProfileStorageTest::RunTest(const FString&)
{
    const FString Slot = TEXT("AshenRift_Automation_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const FString Backup = Slot + TEXT("_Backup");
    const FString PrimaryPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"), Slot + TEXT(".sav"));
    ON_SCOPE_EXIT
    {
        UGameplayStatics::DeleteGameInSlot(Slot, 0);
        UGameplayStatics::DeleteGameInSlot(Backup, 0);
    };

    bool bFound = true;
    bool bRecovered = true;
    TestNull(TEXT("An unused slot has no profile"), ARProfileStorage::Load(Slot, bFound, bRecovered));
    TestFalse(TEXT("A new profile can be created"), bFound);

    auto* First = NewObject<UARProfile>();
    First->BankGold = 19;
    First->BankRunes = 5;
    First->HighestExpeditionTier = 2;
    First->bCompletedFirstRuinsGuide = true;
    First->Stash.Add(TEXT("Potion"), 3);
    First->TalentRanks.Add(TEXT("Vitality"), 1);
    if (!TestTrue(TEXT("Write a save using the original Unreal slot API"), UGameplayStatics::SaveGameToSlot(First, Slot, 0))) return false;

    const auto* Loaded = ARProfileStorage::Load(Slot, bFound, bRecovered);
    if (!TestTrue(TEXT("The original profile loads intact"), bFound && !bRecovered && Loaded &&
        Loaded->BankGold == 19 && Loaded->BankRunes == 5 && Loaded->HighestExpeditionTier == 2 &&
        Loaded->bCompletedFirstRuinsGuide && Loaded->Stash.FindRef(TEXT("Potion")) == 3 &&
        Loaded->TalentRanks.FindRef(TEXT("Vitality")) == 1)) return false;

    auto* Second = DuplicateObject<UARProfile>(First, GetTransientPackage());
    Second->BankGold = 47;
#if PLATFORM_WINDOWS
    // Unreal's Windows read handle allows other reads but blocks replacement of this file.
    {
        auto& Files = FPlatformFileManager::Get().GetPlatformFile();
        const TUniquePtr<IFileHandle> Locked(Files.OpenRead(*PrimaryPath));
        if (!TestTrue(TEXT("Lock the original file to simulate a failed publish"), Locked.IsValid())) return false;
        TestFalse(TEXT("A failed publish reports a failure"), ARProfileStorage::Write(Slot, Second));
        Loaded = ARProfileStorage::Load(Slot, bFound, bRecovered);
        TestTrue(TEXT("The main profile survives a failed publish"), Loaded && Loaded->BankGold == 19 && !bRecovered);
    }
#endif
    if (!TestTrue(TEXT("Retry publishes the new save"), ARProfileStorage::Write(Slot, Second))) return false;
    Loaded = ARProfileStorage::Load(Slot, bFound, bRecovered);
    TestTrue(TEXT("The newest valid main profile takes precedence"), Loaded && Loaded->BankGold == 47 && !bRecovered);

    TArray<uint8> Truncated;
    if (!FFileHelper::LoadFileToArray(Truncated, *PrimaryPath) || Truncated.Num() < 10) return false;
    Truncated.SetNum(Truncated.Num() - 3);
    if (!TestTrue(TEXT("Truncate only the temporary primary save"), FFileHelper::SaveArrayToFile(Truncated, *PrimaryPath))) return false;
    Loaded = ARProfileStorage::Load(Slot, bFound, bRecovered);
    TestTrue(TEXT("A truncated primary falls back to the previous save"), bFound && bRecovered && Loaded && Loaded->BankGold == 19);
    if (!TestTrue(TEXT("Save again after recovering the backup"), ARProfileStorage::Write(Slot, Second))) return false;
    if (!TestTrue(TEXT("Remove only the temporary primary"), UGameplayStatics::DeleteGameInSlot(Slot, 0))) return false;
    Loaded = ARProfileStorage::Load(Slot, bFound, bRecovered);
    TestTrue(TEXT("The previous valid backup survives and can recover a missing primary"), bFound && bRecovered && Loaded && Loaded->BankGold == 19);

    if (!TestTrue(TEXT("Remove only the temporary backup"), UGameplayStatics::DeleteGameInSlot(Backup, 0))) return false;
    if (!TestTrue(TEXT("Leave only an invalid save"), FFileHelper::SaveArrayToFile(Truncated, *PrimaryPath))) return false;
    TestNull(TEXT("Do not load an invalid profile or silently create a new one"), ARProfileStorage::Load(Slot, bFound, bRecovered));
    TestTrue(TEXT("An invalid profile is distinguished from a new game"), bFound && !bRecovered);
    return true;
}
#endif
