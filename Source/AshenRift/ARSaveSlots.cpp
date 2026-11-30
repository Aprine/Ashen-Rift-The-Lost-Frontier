#include "ARRunGameInstance.h"

#include "ARProfile.h"
#include "ARProfileStorage.h"
#include "ARPrototype.h"
#include "HAL/PlatformTime.h"

void UARRunGameInstance::Shutdown()
{
    SetPlayClockRunning(false);
    SavePlayTime();
    Super::Shutdown();
}

FString UARRunGameInstance::SaveSlotName(int32 Index) const
{
    // Slot one keeps its original path for pre-slot saves and their backups.
    return Index == 1 ? SlotRoot : FString::Printf(TEXT("%s_Slot%d"), *SlotRoot, Index);
}

FARSaveSlotInfo UARRunGameInstance::SaveSlotInfo(int32 Index) const
{
    FARSaveSlotInfo Info;
    if (Index < 1 || Index > SaveSlotCount) return Info;
    if (const auto* Saved = ARProfileStorage::Load(SaveSlotName(Index), Info.bExists,
        Info.bRecoveredBackup, &Info.LastSavedUtc))
    {
        Info.bReadable = true;
        Info.bHasPlayTime = Saved->LastSavedUtc != FDateTime::MinValue();
        Info.PlaySeconds = Saved->PlaySeconds;
        if (Info.bHasPlayTime) Info.LastSavedUtc = Saved->LastSavedUtc;
        Info.BankGold = Saved->BankGold;
        Info.BankRunes = Saved->BankRunes;
        Info.HighestTier = Saved->HighestExpeditionTier;
    }
    return Info;
}

bool UARRunGameInstance::CanChooseSaveSlot() const
{
    return Phase == EARRunPhase::Hub && PendingExpedition.IsNone() && !bProfileTransaction;
}

bool UARRunGameInstance::OpenSaveSlot(int32 Index, AARPlayerCharacter* Player)
{
    if (Index < 1 || Index > SaveSlotCount || !CanChooseSaveSlot() || !IsValid(Player) ||
        Player->GetGameInstance() != this)
    {
        LastError = TEXT("当前无法打开此存档。请在营地准备就绪后重试。");
        return false;
    }
    SetPlayClockRunning(false);
    if (!SavePlayTime()) return false;

    TGuardValue<bool> Guard(bProfileTransaction, true);
    const FString Target = SaveSlotName(Index);
    bool bExists = false;
    bool bBackup = false;
    auto* Candidate = ARProfileStorage::Load(Target, bExists, bBackup);
    if (!Candidate && bExists)
    {
        LastError = TEXT("此存档无法读取。请选择其他存档，或确认删除此档。");
        return false;
    }
    if (!Candidate)
    {
        Candidate = NewObject<UARProfile>(this);
        Candidate->LastSavedUtc = FDateTime::UtcNow();
        if (!ARProfileStorage::Write(Target, Candidate))
        {
            LastError = TEXT("新建存档失败，请检查存档目录的写入权限后重试。");
            return false;
        }
    }

    Slot = Target;
    ActiveSlotIndex = Index;
    Profile = Candidate;
    bProfileLoaded = true;
    UnsavedPlaySeconds = 0.;
    PreparedLoadout.Empty();
    bPrepareCampOnReturn = false;
    Summary = FARRunSummary();
    CampExpeditionTier = HighestExpeditionTier();
    LastError = bBackup ? TEXT("已从上一次有效的备份读取此存档。") : TEXT("");
    Player->ResetForHub();
    Player->ShowNotice(LastError);
    OnChanged.Broadcast();
    return true;
}

bool UARRunGameInstance::DeleteSaveSlot(int32 Index)
{
    if (Index < 1 || Index > SaveSlotCount || !CanChooseSaveSlot()) return false;
    TGuardValue<bool> Guard(bProfileTransaction, true);
    if (!ARProfileStorage::Delete(SaveSlotName(Index)))
    {
        LastError = TEXT("删除存档失败，请检查存档目录的写入权限后重试。");
        return false;
    }
    if (Index == ActiveSlotIndex)
    {
        SetPlayClockRunning(false);
        bProfileLoaded = false;
        Profile = nullptr;
        ActiveSlotIndex = 0;
        CampExpeditionTier = 1;
        UnsavedPlaySeconds = 0.;
        PreparedLoadout.Empty();
        bPrepareCampOnReturn = false;
    }
    LastError.Empty();
    return true;
}

void UARRunGameInstance::SetPlayClockRunning(bool bRun)
{
    const bool bCount = bRun && bUseSaveSlotPicker && bProfileLoaded;
    if (bCount == (PlayClockStartedAt > 0.)) return;
    const double Now = FPlatformTime::Seconds();
    if (!bCount) UnsavedPlaySeconds += Now - PlayClockStartedAt;
    PlayClockStartedAt = bCount ? Now : 0.;
}

bool UARRunGameInstance::SavePlayTime()
{
    if (!bProfileLoaded || !Profile || bProfileTransaction) return !bProfileTransaction;
    const double Elapsed = PlayClockStartedAt > 0. ? FPlatformTime::Seconds() - PlayClockStartedAt : 0.;
    if (UnsavedPlaySeconds + Elapsed < 1.) return true;

    TGuardValue<bool> Guard(bProfileTransaction, true);
    auto* Candidate = DuplicateObject<UARProfile>(Profile, this);
    if (!WriteProfile(Candidate))
    {
        LastError = TEXT("游玩时长保存失败，请重试。");
        return false;
    }
    Profile = Candidate;
    return true;
}

bool UARRunGameInstance::WriteProfile(UARProfile* Candidate)
{
    const double Now = FPlatformTime::Seconds();
    const double Pending = UnsavedPlaySeconds + (PlayClockStartedAt > 0. ? Now - PlayClockStartedAt : 0.);
    const int64 Whole = static_cast<int64>(FMath::Max(0., Pending));
    const int64 Saved = Profile->PlaySeconds;
    Candidate->PlaySeconds = Saved + FMath::Min(Whole, MAX_int64 - Saved);
    Candidate->LastSavedUtc = FDateTime::UtcNow();
    if (!ARProfileStorage::Write(Slot, Candidate)) return false;
    UnsavedPlaySeconds = Pending - Whole;
    if (PlayClockStartedAt > 0.) PlayClockStartedAt = Now;
    return true;
}
