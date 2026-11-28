#pragma once

#include "CoreMinimal.h"

class UARProfile;

namespace ARProfileStorage
{
    UARProfile* Load(const FString& Slot, bool& bFoundSave, bool& bRecoveredBackup);
    bool Write(const FString& Slot, UARProfile* Candidate);
}
