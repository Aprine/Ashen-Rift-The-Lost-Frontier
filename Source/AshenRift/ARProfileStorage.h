#pragma once

#include "CoreMinimal.h"

class UARProfile;

namespace ARProfileStorage
{
    UARProfile* Load(const FString& Slot, bool& bFoundSave, bool& bRecoveredBackup, FDateTime* EditedUtc = nullptr);
    bool Write(const FString& Slot, UARProfile* Candidate);
    bool Delete(const FString& Slot);
}
