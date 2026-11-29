#include "ARRunGameInstance.h"
#include "ARProfile.h"
#include "ARProfileStorage.h"
#include "ARInventoryComponent.h"
#include "AREquipmentComponent.h"
#include "ARPrototype.h"
#include "ARHealthComponent.h"
#include "ARCombatFeedback.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void UARRunGameInstance::Init()
{
    Super::Init();
#if !UE_BUILD_SHIPPING
    // Integration tests never read or overwrite the player's real profile.
    if (FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")))
    {
        SlotRoot = TEXT("AshenRift_Automation_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        bUseSaveSlotPicker = FParse::Param(FCommandLine::Get(), TEXT("ARSaveSlotsTest"));
    }
#endif
    Slot = SaveSlotName(1);
    bool bFoundSave = false;
    bool bRecoveredBackup = false;
    Profile = ARProfileStorage::Load(Slot, bFoundSave, bRecoveredBackup);
    if (!Profile && bFoundSave)
    {
        LastError = TEXT("Profile load failed or unsupported version. Existing save files were not overwritten.");
        return;
    }
    if (!Profile) Profile = NewObject<UARProfile>(this);
    if (bRecoveredBackup) LastError = TEXT("Recovered the previous valid profile backup.");
    bProfileLoaded = Profile != nullptr;
    CampExpeditionTier = HighestExpeditionTier();
}

int32 UARRunGameInstance::HighestExpeditionTier() const
{
    return Profile ? Profile->HighestExpeditionTier : 1;
}

bool UARRunGameInstance::SelectExpeditionTier(int32 Tier)
{
    if (!bProfileLoaded || bProfileTransaction || Phase != EARRunPhase::Hub ||
        !PendingExpedition.IsNone() || Tier < 1 || Tier > HighestExpeditionTier()) return false;
    CampExpeditionTier = Tier;
    return true;
}

bool UARRunGameInstance::BeginRun(int32 InSeed, UARInventoryComponent* LoadoutInventory)
{
    return BeginExpedition(InSeed, LoadoutInventory, 0);
}

bool UARRunGameInstance::BeginExpedition(int32 InSeed, UARInventoryComponent* LoadoutInventory, int32 Tier, bool bRandomRuins)
{
    if (!bProfileLoaded || bProfileTransaction || Phase != EARRunPhase::Hub ||
        Tier < 0 || Tier > HighestExpeditionTier()) return false;
    TGuardValue<bool> Guard(bProfileTransaction, true);
    if (LoadoutInventory && (!IsValid(LoadoutInventory) || LoadoutInventory->Items.Num() != 0 ||
        !IsValid(LoadoutInventory->GetOwner()) || LoadoutInventory->GetOwner()->GetGameInstance() != this)) return false;
    if (PreparedLoadout.Num() > 0)
    {
        auto* Player = LoadoutInventory ? Cast<AARPlayerCharacter>(LoadoutInventory->GetOwner()) : nullptr;
        if (!CanManageCamp(Player) || Player->Inventory != LoadoutInventory || PreparedLoadout.Num() > LoadoutInventory->Capacity)
        { LastError = TEXT("Cannot deploy: return to camp with an empty backpack and enough slots."); return false; }
        const FName OtherWeapon = Player->SelectedClass == EARPlayerClass::Mage ? FName(TEXT("IronSword")) : FName(TEXT("OakStaff"));
        auto* Candidate = DuplicateObject<UARProfile>(Profile, this);
        for (const auto& Pair : PreparedLoadout)
        {
            const int32 Limit = Pair.Key == TEXT("Potion") ? 5 : 1;
            if ((Pair.Key != TEXT("Potion") && !UAREquipmentComponent::IsEquipment(Pair.Key)) || Pair.Key == OtherWeapon ||
                Pair.Value <= 0 || Pair.Value > Limit || Pair.Value > Profile->Stash.FindRef(Pair.Key) || !LoadoutInventory->CanAdd(Pair.Key, Pair.Value))
            { LastError = TEXT("Cannot deploy: prepared items are unavailable or exceed backpack limits."); return false; }
            const int32 Left = Candidate->Stash.FindRef(Pair.Key) - Pair.Value;
            if (Left == 0) Candidate->Stash.Remove(Pair.Key); else Candidate->Stash.Add(Pair.Key, Left);
        }
        // Persist the debit before entering danger. Failure leaves the entire plan and stash intact.
        if (!WriteProfile(Candidate))
        { LastError = TEXT("Could not save loadout. Nothing was withdrawn; press E to retry."); return false; }
        Phase = EARRunPhase::Settling;
        Profile = Candidate;
        LoadoutInventory->Items = PreparedLoadout;
        PreparedLoadout.Empty();
        LoadoutInventory->OnChanged.Broadcast();
    }
    RunGold = RunRunes = 0;
    GoldEarned = GoldSpent = 0;
    PendingExtractionBonus = 0;
    bExtractionFromPortal = false;
    bFirstRuinsGuide = bRandomRuins && !Profile->bCompletedFirstRuinsGuide;
    bRuinsDodged = bRuinsLooted = false;
    bBossDefeated = false;
    Seed = InSeed;
    ExpeditionTier = Tier;
    Summary = FARRunSummary();
    LastError.Empty();
    Phase = EARRunPhase::InDungeon;
    OnChanged.Broadcast();
    return true;
}
EARFirstRuinsStep UARRunGameInstance::FirstRuinsStep() const
{
    if (!bFirstRuinsGuide || (Phase != EARRunPhase::InDungeon && Phase != EARRunPhase::Extracting))
        return EARFirstRuinsStep::None;
    if (!bRuinsDodged) return EARFirstRuinsStep::Dodge;
    if (!bRuinsLooted) return EARFirstRuinsStep::Loot;
    return EARFirstRuinsStep::Extract;
}

void UARRunGameInstance::RecordRuinsDodge()
{
    if (bFirstRuinsGuide && Phase == EARRunPhase::InDungeon) bRuinsDodged = true;
}

void UARRunGameInstance::RecordRuinsLoot()
{
    if (bFirstRuinsGuide && Phase == EARRunPhase::InDungeon) bRuinsLooted = true;
}

bool UARRunGameInstance::AddCurrency(int32 Gold, int32 Runes)
{
    if (Phase != EARRunPhase::InDungeon || Gold < 0 || Runes < 0 ||
        Gold > MAX_int32 - RunGold || Gold > MAX_int32 - GoldEarned || Runes > MAX_int32 - RunRunes) return false;
    RunGold += Gold;
    GoldEarned += Gold;
    RunRunes += Runes;
    OnChanged.Broadcast();
    return true;
}
bool UARRunGameInstance::BuyPotion(UARInventoryComponent* Inventory)
{
    const int32 Price = 8;
    if (Phase != EARRunPhase::InDungeon || !IsValid(Inventory) || RunGold < Price || !Inventory->CanAdd(TEXT("Potion"), 1)) return false;
    // Debit before dispatching inventory events so observers see a committed price.
    RunGold -= Price;
    GoldSpent += Price;
    if (!Inventory->TryAdd(TEXT("Potion"), 1))
    { RunGold += Price; GoldSpent -= Price; return false; }
    OnChanged.Broadcast();
    return true;
}
float UARRunGameInstance::BuyFieldTreatment(AARPlayerCharacter* Player)
{
    if (Phase != EARRunPhase::InDungeon || RunGold < TreatmentPrice || !IsValid(Player) ||
        Player->GetGameInstance() != this || Player->Health->bDead ||
        Player->Health->CurrentHealth >= Player->Health->MaxHealth) return 0.f;

    RunGold -= TreatmentPrice;
    GoldSpent += TreatmentPrice;
    const float Restored = Player->Health->Heal(TreatmentHealth);
    if (Restored <= 0.f)
    {
        RunGold += TreatmentPrice;
        GoldSpent -= TreatmentPrice;
        return 0.f;
    }
    OnChanged.Broadcast();
    return Restored;
}

bool UARRunGameInstance::BuyPower(AARPlayerCharacter* Player)
{
    const int32 Price = 15;
    if (Phase != EARRunPhase::InDungeon || !IsValid(Player) || Player->Health->bDead || RunGold < Price || Player->RunPowerBonus >= 15) return false;
    RunGold -= Price;
    GoldSpent += Price;
    Player->RunPowerBonus += 5;
    OnChanged.Broadcast();
    return true;
}
bool UARRunGameInstance::BeginExtraction()
{
    return StartExtraction(0);
}
bool UARRunGameInstance::BeginPortalExtraction(const AARPortal& Portal)
{
    return !Portal.IsSealed() && StartExtraction(Portal.BonusRunes(), true);
}
bool UARRunGameInstance::StartExtraction(int32 BonusRunes, bool bFromPortal)
{
    if (Phase != EARRunPhase::InDungeon) return false;
    PendingExtractionBonus = BonusRunes;
    bExtractionFromPortal = bFromPortal;
    Phase = EARRunPhase::Extracting;
    OnChanged.Broadcast();
    return true;
}
void UARRunGameInstance::CancelExtraction()
{
    if (Phase != EARRunPhase::Extracting) return;
    PendingExtractionBonus = 0;
    bExtractionFromPortal = false;
    Phase = EARRunPhase::InDungeon;
    OnChanged.Broadcast();
}
bool UARRunGameInstance::SettleRun(bool bSuccess, UARInventoryComponent* Inventory)
{
    // Death is valid while exploring or extracting; success requires an extraction.
    if (!bProfileLoaded || bProfileTransaction || !IsValid(Inventory) ||
        (bSuccess && Phase != EARRunPhase::Extracting) ||
        (Phase != EARRunPhase::InDungeon && Phase != EARRunPhase::Extracting)) return false;
    const bool bFinishedGuide = bSuccess && bExtractionFromPortal && FirstRuinsStep() == EARFirstRuinsStep::Extract;
    bExtractionFromPortal = false;
    Phase = EARRunPhase::Settling;
    Summary.bSuccess = bSuccess;
    Summary.EarnedGold = GoldEarned;
    Summary.SpentGold = GoldSpent;
    Summary.bBossDefeated = bBossDefeated;
    Summary.ExpeditionTier = ExpeditionTier;
    Summary.EarnedRunes = RunRunes;
    Summary.ExtractionBonusRunes = bSuccess ? PendingExtractionBonus : 0;
    PendingExtractionBonus = 0;
    Summary.BankedGold = bSuccess ? RunGold : 0;
    Summary.LostGold = bSuccess ? 0 : RunGold;
    Summary.Loot = Inventory->Items;
    PendingInventory = Inventory;
    if (!bSuccess)
    {
        SavePlayTime();
        FinishSettlement();
        return true;
    }
    PendingProfile = DuplicateObject<UARProfile>(Profile, this);
    if (bFinishedGuide) PendingProfile->bCompletedFirstRuinsGuide = true;
    const int64 NewBankRunes = static_cast<int64>(Profile->BankRunes) + RunRunes + Summary.ExtractionBonusRunes;
    if (RunGold > MAX_int32 - Profile->BankGold || NewBankRunes > MAX_int32)
    {
        LastError = TEXT("Bank currency overflow. Settlement remains locked.");
        PendingProfile = nullptr;
        OnChanged.Broadcast();
        return false;
    }
    PendingProfile->BankGold += RunGold;
    PendingProfile->BankRunes = static_cast<int32>(NewBankRunes);
    if (ExpeditionTier == Profile->HighestExpeditionTier && ExpeditionTier < MaxExpeditionTier)
        ++PendingProfile->HighestExpeditionTier;
    for (const auto& Pair : Summary.Loot)
    {
        const int32 Existing = PendingProfile->Stash.FindRef(Pair.Key);
        if (Pair.Key.IsNone() || Pair.Value <= 0 || Existing < 0 || Pair.Value > MAX_int32 - Existing)
        {
            LastError = TEXT("Invalid stash quantity. Settlement remains locked.");
            PendingProfile = nullptr;
            OnChanged.Broadcast();
            return false;
        }
        PendingProfile->Stash.Add(Pair.Key, Existing + Pair.Value);
    }
    if (PendingProfile->FirstReturn.Stage == EARFirstReturnStage::AwaitingExtraction)
    {
        auto& First = PendingProfile->FirstReturn;
        First.Stage = EARFirstReturnStage::Ready;
        First.Gold = Summary.BankedGold;
        First.Runes = Summary.EarnedRunes + Summary.ExtractionBonusRunes;
        First.UnlockedTier = PendingProfile->HighestExpeditionTier > Profile->HighestExpeditionTier ?
            PendingProfile->HighestExpeditionTier : 0;
        First.Loot = Summary.Loot;
    }
    return CommitPendingSave();
}
bool UARRunGameInstance::CommitPendingSave()
{
    if (!PendingProfile || Phase != EARRunPhase::Settling) return false;
    if (!WriteProfile(PendingProfile))
    {
        LastError = TEXT("Could not save extracted loot. RetrySave without starting a new run.");
        OnChanged.Broadcast();
        return false;
    }
    if (PendingProfile->HighestExpeditionTier > Profile->HighestExpeditionTier)
    {
        Summary.UnlockedTier = PendingProfile->HighestExpeditionTier;
        CampExpeditionTier = Summary.UnlockedTier;
    }
    Summary.bFirstRuinsGuideCompleted = PendingProfile->bCompletedFirstRuinsGuide && !Profile->bCompletedFirstRuinsGuide;
    Profile = PendingProfile;
    PendingProfile = nullptr;
    FinishSettlement();
    return true;
}
bool UARRunGameInstance::RetrySave() { return CommitPendingSave(); }
void UARRunGameInstance::FinishSettlement()
{
    RunGold = RunRunes = 0;
    Phase = EARRunPhase::Result;
    LastError.Empty();
    UARInventoryComponent* Inventory = PendingInventory;
    PendingInventory = nullptr;
    if (IsValid(Inventory)) Inventory->Clear();
    if (Summary.bSuccess)
        if (auto* Audio = UARFeedbackSubsystem::Get(this))
            if (auto* Player = UGameplayStatics::GetPlayerPawn(this, 0)) Audio->PlayCue(EARFeedbackCue::Extract, Player->GetActorLocation());
    OnChanged.Broadcast();
}
bool UARRunGameInstance::ReturnToHub()
{
    if (Phase != EARRunPhase::Result) return false;
    ExpeditionTier = 0;
    Phase = EARRunPhase::Hub;
    OnChanged.Broadcast();
    return true;
}
