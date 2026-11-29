#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "ARProfile.generated.h"

UENUM()
enum class EARFirstReturnStage : uint8 { AwaitingExtraction, Ready, Reviewed };

USTRUCT()
struct FARFirstReturnReport
{
    GENERATED_BODY()
    UPROPERTY(SaveGame) EARFirstReturnStage Stage = EARFirstReturnStage::AwaitingExtraction;
    UPROPERTY(SaveGame) int32 Gold = 0;
    UPROPERTY(SaveGame) int32 Runes = 0;
    UPROPERTY(SaveGame) int32 UnlockedTier = 0;
    UPROPERTY(SaveGame) TMap<FName, int32> Loot;
};

UCLASS()
class ASHENRIFT_API UARProfile : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY(SaveGame, BlueprintReadOnly) int32 SaveVersion = 1;
    UPROPERTY(SaveGame, BlueprintReadOnly) int32 BankGold = 0;
    UPROPERTY(SaveGame, BlueprintReadOnly) int32 BankRunes = 0;
    // Tagged saves from earlier builds keep the default when this field is absent.
    UPROPERTY(SaveGame, BlueprintReadOnly) int32 HighestExpeditionTier = 1;
    UPROPERTY(SaveGame, BlueprintReadOnly) bool bCompletedFirstRuinsGuide = false;
    UPROPERTY(SaveGame) int64 PlaySeconds = 0;
    UPROPERTY(SaveGame) FDateTime LastSavedUtc = FDateTime(0);
    UPROPERTY(SaveGame) FARFirstReturnReport FirstReturn;
    UPROPERTY(SaveGame, BlueprintReadOnly) TMap<FName, int32> Stash;
    UPROPERTY(SaveGame, BlueprintReadOnly) TMap<FName, int32> TalentRanks;
};
