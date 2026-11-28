#include "ARProfileStorage.h"

#include "ARProfile.h"
#include "ARRunGameInstance.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/CustomVersion.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#else
#include <cstdio>
#endif

namespace
{
    FString SlotPath(const FString& Slot)
    {
        return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"), Slot + TEXT(".sav"));
    }

    FString BackupPath(const FString& Slot)
    {
        return SlotPath(Slot + TEXT("_Backup"));
    }

    UARProfile* ReadProfile(const FString& Path, TArray<uint8>& Data)
    {
        if (!FFileHelper::LoadFileToArray(Data, *Path, FILEREAD_Silent) || Data.Num() == 0) return nullptr;

        // Keep the UE4.27 slot format, but reject truncated reads that LoadGameFromSlot may still deserialize.
        FMemoryReader Reader(Data, true);
        uint32 Tag = 0;
        int32 FormatVersion = 0;
        Reader << Tag << FormatVersion;
        if (Reader.IsError() || Tag != 0x53415647 || FormatVersion != 2) return nullptr;

        int32 PackageVersion = 0;
        FEngineVersion EngineVersion;
        int32 CustomFormat = 0;
        Reader << PackageVersion;
        Reader << EngineVersion;
        Reader << CustomFormat;
        if (Reader.IsError() || CustomFormat != ECustomVersionSerializationFormat::Optimized) return nullptr;

        const int64 CustomVersionStart = Reader.Tell();
        int32 CustomCount = 0;
        Reader << CustomCount;
        constexpr int64 CustomVersionBytes = sizeof(FGuid) + sizeof(int32);
        if (Reader.IsError() || CustomCount < 0 || CustomCount > (Reader.TotalSize() - Reader.Tell()) / CustomVersionBytes)
            return nullptr;
        Reader.Seek(CustomVersionStart);
        FCustomVersionContainer CustomVersions;
        CustomVersions.Serialize(Reader, ECustomVersionSerializationFormat::Optimized);
        Reader.SetUE4Ver(PackageVersion);
        Reader.SetEngineVer(EngineVersion);
        Reader.SetCustomVersions(CustomVersions);

        FString ClassName;
        Reader << ClassName;
        if (Reader.IsError() || ClassName != UARProfile::StaticClass()->GetPathName()) return nullptr;
        auto* Profile = NewObject<UARProfile>();
        FObjectAndNameAsStringProxyArchive Archive(Reader, false);
        Profile->Serialize(Archive);
        if (Archive.IsError() || Reader.IsError() || !Reader.AtEnd() || Profile->SaveVersion != 1 ||
            Profile->BankGold < 0 || Profile->BankRunes < 0 || Profile->HighestExpeditionTier < 1 ||
            Profile->HighestExpeditionTier > UARRunGameInstance::MaxExpeditionTier) return nullptr;

        for (const auto& Pair : Profile->Stash)
            if (Pair.Key.IsNone() || Pair.Value <= 0) return nullptr;
        for (const auto& Pair : Profile->TalentRanks)
            if ((Pair.Key != TEXT("Vitality") && Pair.Key != TEXT("Might")) || Pair.Value < 0 || Pair.Value > 3)
                return nullptr;
        return Profile;
    }

    bool WriteAndReplace(const FString& Destination, const TArray<uint8>& Data)
    {
        IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
        const FString Stage = Destination + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
        ON_SCOPE_EXIT { Files.DeleteFile(*Stage); };

        TUniquePtr<IFileHandle> Handle(Files.OpenWrite(*Stage));
        if (!Handle || !Handle->Write(Data.GetData(), Data.Num()) || !Handle->Flush(true)) return false;
        Handle.Reset();

        IFileManager& Manager = IFileManager::Get();
        const FString SourcePath = Manager.ConvertToAbsolutePathForExternalAppForWrite(*Stage);
        const FString DestinationPath = Manager.ConvertToAbsolutePathForExternalAppForWrite(*Destination);
        // Both files are in the same directory. Never delete the destination before publishing the staged file.
#if PLATFORM_WINDOWS
        return ::MoveFileExW(*SourcePath, *DestinationPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
        return std::rename(TCHAR_TO_UTF8(*SourcePath), TCHAR_TO_UTF8(*DestinationPath)) == 0;
#endif
    }
}

UARProfile* ARProfileStorage::Load(const FString& Slot, bool& bFoundSave, bool& bRecoveredBackup)
{
    TArray<uint8> Data;
    const FString Primary = SlotPath(Slot);
    const FString Backup = BackupPath(Slot);
    IFileManager& Files = IFileManager::Get();
    bFoundSave = Files.FileExists(*Primary) || Files.FileExists(*Backup);
    bRecoveredBackup = false;
    if (!bFoundSave) return nullptr;
    if (auto* Profile = ReadProfile(Primary, Data)) return Profile;
    auto* Profile = ReadProfile(Backup, Data);
    bRecoveredBackup = Profile != nullptr;
    return Profile;
}

bool ARProfileStorage::Write(const FString& Slot, UARProfile* Candidate)
{
    TArray<uint8> Data;
    if (!UGameplayStatics::SaveGameToMemory(Candidate, Data) || Data.Num() == 0) return false;
    const FString Primary = SlotPath(Slot);
    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    if (!Files.CreateDirectoryTree(*FPaths::GetPath(Primary))) return false;

    TArray<uint8> Previous;
    // A failed or corrupt read must never replace the last usable backup.
    if (ReadProfile(Primary, Previous) && !WriteAndReplace(BackupPath(Slot), Previous)) return false;
    return WriteAndReplace(Primary, Data);
}
