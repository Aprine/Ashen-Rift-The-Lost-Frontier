#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"
#include "../ARBranchWing.h"
#include "../ARCombatFeedback.h"
#include "../ARHealthComponent.h"
#include "../ARProfile.h"
#include "../ARProgression.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARWardenAudioTest, "AshenRift.Integration.WardenAudio",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
    enum class EStep { Town, Approach, Spawn, Fight, Retreat, Reengage, RestoreAudio, Defeat };
    const FName ScoreTag(TEXT("AshenRiftWardenScore"));
    const FName BedTag(TEXT("AshenRiftAmbience"));
    const FName WarningTag(TEXT("AshenRiftWardenWarning"));
    const TCHAR* RecordingName = TEXT("Warden035_CombatMix");
    const float AmbienceVolume = .65f;
    const float EffectsVolume = .25f;

    UAudioComponent* FindVoice(FName Tag)
    {
        for (TObjectIterator<UAudioComponent> It; It; ++It)
            if (IsValid(*It) && It->ComponentHasTag(Tag) && It->IsPlaying()) return *It;
        return nullptr;
    }

    bool AtGain(const UAudioComponent* Voice, float Gain)
    {
        return Voice && FMath::IsNearlyEqual(Voice->VolumeMultiplier, Gain, .014f);
    }

    const TCHAR* WarningName(EARWardenAttack Attack)
    {
        switch (Attack)
        {
        case EARWardenAttack::Slam: return TEXT("S_AR_WardenSlam");
        case EARWardenAttack::Sweep: return TEXT("S_AR_WardenSweep");
        case EARWardenAttack::Punch: return TEXT("S_AR_WardenPunch");
        default: return TEXT("");
        }
    }

    void PlacePlayer(AARPlayerCharacter& Player, FVector Position)
    {
        Player.GetCharacterMovement()->StopMovementImmediately();
        Player.SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
        Player.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    }

    class FTestWardenAudio : public IAutomationLatentCommand
    {
    public:
        explicit FTestWardenAudio(FAutomationTestBase& InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() > Deadline)
            {
                Test.AddError(FString::Printf(TEXT("Warden audio timed out at step %d, warnings heard %d"),
                    int32(Step), Observed.Num()));
                return true;
            }
            UWorld* World = nullptr;
            for (const auto& Context : GEngine->GetWorldContexts())
                if (Context.WorldType == EWorldType::Game) World = Context.World();
            if (!World) return false;
            auto* Player = Cast<AARPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
            auto* Mode = World->GetAuthGameMode<AARPrototypeGameMode>();
            auto* State = World->GetGameInstance<UARRunGameInstance>();
            auto* Audio = UARFeedbackSubsystem::Get(World);
            if (!Player || !Mode || !State || !State->Profile || !Audio) return false;

            const float Now = World->GetTimeSeconds();
            auto* Score = FindVoice(ScoreTag);
            auto* Bed = FindVoice(BedTag);
            switch (Step)
            {
            case EStep::Town:
            {
                if (!Mode->IsExpeditionTown() || !Player->IsAtCamp() || Now < .5f) return false;
                const auto* Track = LoadObject<USoundWave>(nullptr,
                    TEXT("/Game/AshenRift/Audio/S_ARAtmosphere_Warden.S_ARAtmosphere_Warden"));
                if (!Test.TestTrue(TEXT("The Warden theme is a 24-second stereo loop"), Track &&
                    Track->bLooping && Track->NumChannels == 2 && FMath::IsNearlyEqual(Track->Duration, 24.f, .05f)))
                    return true;
                State->Profile->bCompletedFirstRuinsGuide = true;
                Audio->SetAmbienceVolume(AmbienceVolume);
                Audio->SetEffectsVolume(EffectsVolume);
                if (!Test.TestTrue(TEXT("Travel through normal deployment without playing the Warden theme in town"),
                    !Score && Mode->DepartTown(Player, AARPrototypeGameMode::RandomRuinsDeparture))) return true;
                Step = EStep::Approach;
                break;
            }
            case EStep::Approach:
                if (!World->GetMapName().EndsWith(TEXT("Map_RandomRuins")) || !Player->CanPlay() || Now < 1.f ||
                    !AtGain(Bed, AmbienceVolume * .85f)) return false;
                if (!Test.TestNull(TEXT("The Ruins entry has no Boss music"), Score)) return true;
                for (TActorIterator<AARExpeditionBranchWing> It(World); It; ++It)
                {
                    if (!It->bStandalone || !It->IsBuilt()) continue;
                    Arena = It->Center(static_cast<int32>(EARBranchRoom::Boss));
                    RetreatPosition = Player->GetActorLocation();
                    Mode->ClearRunActors();
                    if (bCapture)
                        UAudioMixerBlueprintLibrary::StartRecordingOutput(World, 6.f);
                    RecordStart = Now;
                    Step = EStep::Spawn;
                    return false;
                }
                return false;
            case EStep::Spawn:
                if (Now < RecordStart + .30f) return false;
                PlacePlayer(*Player, Arena + FVector(-172, 0, 105));
                Boss = Cast<AARBoss>(Mode->SpawnExpeditionEnemy(Mode->BossClass, Arena + FVector(0, 0, 150),
                    Player->GetActorLocation(), NAME_None, 1));
                if (!Test.TestNotNull(TEXT("Fight the real Warden in its arena"), Boss.Get())) return true;
                Player->Health->SetDamageImmunity(10.f);
                Step = EStep::Fight;
                break;
            case EStep::Fight:
            {
                if (!Boss.IsValid()) return true;
                const auto Move = Boss->WindingAttack();
                const auto* Warning = FindVoice(WarningTag);
                if (Move != EARWardenAttack::None && !Observed.Contains(Move) && Warning && Warning->Sound &&
                    Warning->Sound->GetFName() == FName(WarningName(Move)) &&
                    AtGain(Bed, AmbienceVolume * .10f) && Score && Score->VolumeMultiplier <= AmbienceVolume * .15f)
                {
                    if (!Test.TestTrue(TEXT("The dedicated warning retains the 25% effects setting"),
                        AtGain(Warning, EffectsVolume))) return true;
                    // Feed the regular cues at a consistent level across camera positions.
                    const bool bOverlap = Audio->PlayCue(EARFeedbackCue::Swing, Player->GetActorLocation(), true) &&
                        Audio->PlayCue(EARFeedbackCue::Cast, Player->GetActorLocation(), true) &&
                        Audio->PlayCue(EARFeedbackCue::Hit, Player->GetActorLocation(), true);
                    if (!Test.TestTrue(TEXT("Melee, casting and hit effects play during the warning"), bOverlap)) return true;
                    Observed.Add(Move);
                    Test.AddInfo(FString::Printf(TEXT("Warden035 %s: %.3f seconds, warning %.3f, score %.3f, ambience %.3f"),
                        WarningName(Move), Now - RecordStart, Warning->VolumeMultiplier, Score->VolumeMultiplier,
                        Bed->VolumeMultiplier));
                }
                if (Observed.Num() != 3 || Warning || !AtGain(Score, AmbienceVolume * .76f)) return false;
                if (bCapture)
                {
                    UAudioMixerBlueprintLibrary::StopRecordingOutput(World, EAudioRecordingExportType::WavFile, RecordingName,
                        FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AudioCaptures")));
                }
                Audio->SetEffectsVolume(0.f);
                if (!Test.TestTrue(TEXT("Muting effects leaves the Warden music running"),
                    Score->Sound && Score->Sound->GetFName() == FName(TEXT("S_ARAtmosphere_Warden")) &&
                    !Audio->PlayCue(EARFeedbackCue::WardenSlam, Player->GetActorLocation()))) return true;
                PlacePlayer(*Player, RetreatPosition);
                Step = EStep::Retreat;
                break;
            }
            case EStep::Retreat:
                if (Score || !AtGain(Bed, AmbienceVolume * .85f)) return false;
                if (!Test.TestTrue(TEXT("Breaking contact returns to the exploration mix"), Boss.IsValid() && !Boss->Health->bDead))
                    return true;
                PlacePlayer(*Player, Boss->GetActorLocation() - FVector(172.f, 0.f, 16.f));
                Step = EStep::Reengage;
                break;
            case EStep::Reengage:
                if (!AtGain(Score, AmbienceVolume * .76f)) return false;
                Audio->SetSoundEnabled(false);
                if (!Test.TestTrue(TEXT("Master mute immediately silences the ambience and the score"),
                    !FindVoice(ScoreTag) && !FindVoice(BedTag))) return true;
                Audio->SetSoundEnabled(true);
                Step = EStep::RestoreAudio;
                break;
            case EStep::RestoreAudio:
                if (!AtGain(Score, AmbienceVolume * .76f)) return false;
                Boss->Health->ReceiveDamage(5000.f);
                Step = EStep::Defeat;
                break;
            case EStep::Defeat:
                if (Score || !AtGain(Bed, AmbienceVolume * .85f)) return false;
                Test.TestTrue(TEXT("Defeating the Warden restores the dungeon bed"), State->bBossDefeated);
                if (bCapture)
                {
                    const FString File = FPaths::ProjectSavedDir() / TEXT("AudioCaptures/Warden035_CombatMix.wav");
                    if (IFileManager::Get().FileSize(*File) <= 44) return false;
                }
                UGameplayStatics::DeleteGameInSlot(State->GetProfileSlot(), 0);
                return true;
            }
            return false;
        }

    private:
        FAutomationTestBase& Test;
        EStep Step = EStep::Town;
        const double Deadline = FPlatformTime::Seconds() + 65.;
        const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("ARCaptureWardenMix"));
        TSet<EARWardenAttack> Observed;
        TWeakObjectPtr<AARBoss> Boss;
        FVector Arena = FVector::ZeroVector;
        FVector RetreatPosition = FVector::ZeroVector;
        float RecordStart = 0.f;
    };
}

bool FARWardenAudioTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")) ||
        !FParse::Param(FCommandLine::Get(), TEXT("ARAudioSettingsTest")))
    {
        AddError(TEXT("Use Map_Hub -game -ARTestProfile -ARAudioSettingsTest -DeterministicAudio."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FTestWardenAudio(*this));
    return true;
}
#endif
