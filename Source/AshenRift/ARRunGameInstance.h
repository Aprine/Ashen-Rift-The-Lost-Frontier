#pragma once
#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "ARCoreTypes.h"
#include "ARRunGameInstance.generated.h"

class UARProfile;
class UARInventoryComponent;
class AARPlayerCharacter;
class AARPortal;
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FARRunChanged);

enum class EARCampSupplyStatus : uint8 { Available, Unavailable, WrongClass, StashLimit, InsufficientGold };

struct FARSaveSlotInfo
{
    bool bExists = false;
    bool bReadable = false;
    bool bRecoveredBackup = false;
    bool bHasPlayTime = false;
    int64 PlaySeconds = 0;
    FDateTime LastSavedUtc = FDateTime(0);
    int32 BankGold = 0;
    int32 BankRunes = 0;
    int32 HighestTier = 1;
};

struct FARDungeonDescent
{
    FName Destination;
    TMap<FName, int32> Items;
    FName Weapon;
    FName Armor;
    FName Charm;
    float Health = 0.f;
    float Mana = 0.f;
    float AttackCooldown = 0.f;
    float SkillCooldown = 0.f;
    float DodgeCooldown = 0.f;
    int32 PowerBonus = 0;
};

UCLASS()
class ASHENRIFT_API UARRunGameInstance : public UGameInstance
{
    GENERATED_BODY()
public:
    virtual void Init() override;
    virtual void Shutdown() override;
    EARPlayerClass TravelClass = EARPlayerClass::Warrior;
    FName PendingExpedition;
    int32 PendingExpeditionSeed = 0;
    int32 PendingExpeditionTier = 0;
    TOptional<FARDungeonDescent> PendingDungeonDescent;
    bool bHasDepartedTown = false;
    UPROPERTY(BlueprintReadOnly, Category="Run") EARRunPhase Phase = EARRunPhase::Hub;
    UPROPERTY(BlueprintReadOnly, Category="Run") int32 RunGold = 0;
    UPROPERTY(BlueprintReadOnly, Category="Run") int32 GoldEarned = 0;
    UPROPERTY(BlueprintReadOnly, Category="Run") int32 GoldSpent = 0;
    UPROPERTY(BlueprintReadOnly, Category="Run") bool bBossDefeated = false;
    UPROPERTY(BlueprintReadOnly, Category="Run") int32 RunRunes = 0;
    UPROPERTY(BlueprintReadOnly, Category="Run") int32 Seed = 0;
    UPROPERTY(BlueprintReadOnly, Category="Run") int32 ExpeditionTier = 0;
    UPROPERTY(BlueprintReadOnly, Category="Run") FARRunSummary Summary;
    UPROPERTY(BlueprintReadOnly, Category="Save") UARProfile* Profile = nullptr;
    UPROPERTY(BlueprintReadOnly, Category="Save") FString LastError;
    UPROPERTY(BlueprintAssignable) FARRunChanged OnChanged;
    UFUNCTION(BlueprintCallable, Category="Run") bool BeginRun(int32 InSeed, UARInventoryComponent* LoadoutInventory = nullptr);
    bool BeginExpedition(int32 InSeed, UARInventoryComponent* LoadoutInventory, int32 Tier, bool bRandomRuins = false);
    EARFirstRuinsStep FirstRuinsStep() const;
    void RecordRuinsDodge();
    void RecordRuinsLoot();
    static constexpr int32 MaxExpeditionTier = 3;
    int32 HighestExpeditionTier() const;
    int32 SelectedExpeditionTier() const { return CampExpeditionTier; }
    bool SelectExpeditionTier(int32 Tier);
    UPROPERTY(BlueprintReadOnly, Category="Camp") TMap<FName, int32> PreparedLoadout;
    UFUNCTION(BlueprintPure, Category="Camp") int32 TalentRank(FName Talent) const;
    UFUNCTION(BlueprintPure, Category="Camp") int32 TalentCost(FName Talent) const;
    int32 PermanentHealthBonus() const { return TalentRank(TEXT("Vitality")) * 10; }
    int32 PermanentDamageBonus() const { return TalentRank(TEXT("Might")) * 2; }
    UFUNCTION(BlueprintCallable, Category="Camp") bool PurchaseTalent(FName Talent, AARPlayerCharacter* Player);
    static int32 CampSupplyPrice(FName Item);
    EARCampSupplyStatus CampSupplyStatus(FName Item, const AARPlayerCharacter* Player) const;
    UFUNCTION(BlueprintCallable, Category="Camp") bool BuyCampSupply(FName Item, AARPlayerCharacter* Player);
    UFUNCTION(BlueprintCallable, Category="Camp") bool AdjustLoadout(FName Item, int32 Delta, AARPlayerCharacter* Player);
    void MatchLoadoutToClass(AARPlayerCharacter* Player);
    bool HasFirstReturnGuide() const;
    bool ReviewFirstReturn(AARPlayerCharacter* Player);
    bool CanPrepareAfterReturn() const;
    bool RequestCampPreparation();
    bool ConsumeCampPreparation();
    UFUNCTION(BlueprintCallable, Category="Run") bool AddCurrency(int32 Gold, int32 Runes);
    bool BuyPotion(UARInventoryComponent* Inventory);
    static constexpr int32 TreatmentPrice = 12;
    static constexpr float TreatmentHealth = 40.f;
    float BuyFieldTreatment(AARPlayerCharacter* Player);
    bool BuyPower(AARPlayerCharacter* Player);
    UFUNCTION(BlueprintCallable, Category="Run") bool BeginExtraction();
    bool BeginPortalExtraction(const AARPortal& Portal);
    UFUNCTION(BlueprintCallable, Category="Run") void CancelExtraction();
    UFUNCTION(BlueprintCallable, Category="Run") bool SettleRun(bool bSuccess, UARInventoryComponent* Inventory);
    UFUNCTION(BlueprintCallable, Category="Save") bool RetrySave();
    UFUNCTION(BlueprintCallable, Category="Run") bool ReturnToHub();
    FString GetProfileSlot() const { return Slot; }
    static constexpr int32 SaveSlotCount = 3;
    bool UsesSaveSlotPicker() const { return bUseSaveSlotPicker; }
    int32 ActiveSaveSlot() const { return ActiveSlotIndex; }
    FARSaveSlotInfo SaveSlotInfo(int32 Index) const;
    bool OpenSaveSlot(int32 Index, AARPlayerCharacter* Player);
    bool DeleteSaveSlot(int32 Index);
    void SetPlayClockRunning(bool bRun);
    bool SavePlayTime();
private:
    UPROPERTY() UARProfile* PendingProfile = nullptr;
    UPROPERTY() UARInventoryComponent* PendingInventory = nullptr;
    bool bProfileLoaded = false;
    bool bProfileTransaction = false;
    int32 CampExpeditionTier = 1;
    int32 PendingExtractionBonus = 0;
    bool bFirstRuinsGuide = false;
    bool bRuinsDodged = false;
    bool bRuinsLooted = false;
    bool bExtractionFromPortal = false;
    bool bPrepareCampOnReturn = false;
    bool StartExtraction(int32 BonusRunes, bool bFromPortal = false);
    bool CanManageCamp(const AARPlayerCharacter* Player) const;
    bool CommitPendingSave();
    void FinishSettlement();
    FString SaveSlotName(int32 Index) const;
    bool WriteProfile(UARProfile* Candidate);
    bool CanChooseSaveSlot() const;
    bool bUseSaveSlotPicker = true;
    int32 ActiveSlotIndex = 1;
    double PlayClockStartedAt = 0.;
    double UnsavedPlaySeconds = 0.;
    FString SlotRoot = TEXT("AshenRift_Profile_v1");
    FString Slot = TEXT("AshenRift_Profile_v1");
};
