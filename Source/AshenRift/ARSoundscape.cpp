#include "ARCombatFeedback.h"

#include "ARPrototype.h"
#include "ARProgression.h"
#include "ARHealthComponent.h"
#include "ARRunGameInstance.h"
#include "Components/AudioComponent.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"

namespace
{
    const TCHAR* AudioSection = TEXT("AshenRift.Audio");

    float SafeVolume(float Value, float Default)
    {
        return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.f, 1.f) : Default;
    }

    void ReleaseLoop(UAudioComponent*& Voice, float& Gain)
    {
        if (IsValid(Voice))
        {
            Voice->Stop();
            if (IsValid(Voice)) Voice->DestroyComponent();
        }
        Voice = nullptr;
        Gain = 0.f;
    }

    void UpdateLoop(UWorld& World, USoundWave* Track, UAudioComponent*& Voice, float& Gain,
        FName Tag, float Target, float DeltaSeconds, float FadeRate)
    {
        if (!IsValid(Voice) || !Voice->IsPlaying()) ReleaseLoop(Voice, Gain);
        if (Voice)
        {
            const float Next = FMath::FInterpConstantTo(Gain, Voice->Sound == Track ? Target : 0.f,
                DeltaSeconds, FadeRate);
            if (Next <= KINDA_SMALL_NUMBER && (Target == 0.f || Voice->Sound != Track))
                ReleaseLoop(Voice, Gain);
            else if (!FMath::IsNearlyEqual(Gain, Next))
            {
                Gain = Next;
                Voice->SetVolumeMultiplier(FMath::Max(.001f, Gain));
            }
        }
        if (!Voice && Track && Target > 0.f)
        {
            Voice = UGameplayStatics::CreateSound2D(&World, Track, .001f, 1.f, 0.f, nullptr, false, false);
            if (Voice)
            {
                Voice->ComponentTags.Add(Tag);
                Voice->SetUISound(false);
                Voice->Play();
            }
        }
    }
}

void UARFeedbackSubsystem::InitializeSoundscape()
{
    bool bAutomation = false;
    bool bAudioTest = false;
#if WITH_DEV_AUTOMATION_TESTS
    bAutomation = FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile"));
    bAudioTest = bAutomation && FParse::Param(FCommandLine::Get(), TEXT("ARAudioSettingsTest"));
#endif
    if (bAutomation && !bAudioTest) return;
    const FString File = bAudioTest ?
        FString::Printf(TEXT("AshenRiftAudioTest-%u.ini"), FPlatformProcess::GetCurrentProcessId()) :
        FString(TEXT("AshenRiftAudio.ini"));
    AudioSettingsPath = FPaths::ProjectSavedDir() / TEXT("Config") / File;
    FConfigFile Settings;
    Settings.Read(AudioSettingsPath);
    Settings.GetBool(AudioSection, TEXT("Enabled"), bSoundEnabled);
    Settings.GetFloat(AudioSection, TEXT("EffectsVolume"), EffectsVolume);
    Settings.GetFloat(AudioSection, TEXT("AmbienceVolume"), AmbienceVolume);
    EffectsVolume = SafeVolume(EffectsVolume, 1.f);
    AmbienceVolume = SafeVolume(AmbienceVolume, .65f);
    TownAmbience = LoadObject<USoundWave>(nullptr, TEXT("/Game/AshenRift/Audio/S_ARAtmosphere_Town.S_ARAtmosphere_Town"));
    DungeonAmbience = LoadObject<USoundWave>(nullptr, TEXT("/Game/AshenRift/Audio/S_ARAtmosphere_Ruins.S_ARAtmosphere_Ruins"));
    WardenScore = LoadObject<USoundWave>(nullptr, TEXT("/Game/AshenRift/Audio/S_ARAtmosphere_Warden.S_ARAtmosphere_Warden"));
    SoundscapeTick = FTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UARFeedbackSubsystem::TickSoundscape));
}

void UARFeedbackSubsystem::ShutdownSoundscape()
{
    if (SoundscapeTick.IsValid()) FTicker::GetCoreTicker().RemoveTicker(SoundscapeTick);
    SaveAudioSettings();
    StopSoundscape();
    StopEffects();
}

void UARFeedbackSubsystem::StopEffects()
{
    for (const auto& Voice : Voices)
        if (auto* Playing = Voice.Get()) Playing->Stop();
    Voices.Empty();
    if (auto* Warning = WardenWarning.Get()) Warning->Stop();
    WardenWarning.Reset();
}

void UARFeedbackSubsystem::SetSoundEnabled(bool bEnabled)
{
    if (bSoundEnabled == bEnabled) return;
    bSoundEnabled = bEnabled;
    if (!bEnabled)
    {
        StopEffects();
        StopSoundscape();
    }
    QueueAudioSettingsSave();
}

void UARFeedbackSubsystem::SetEffectsVolume(float Value)
{
    const float Volume = SafeVolume(Value, EffectsVolume);
    if (FMath::IsNearlyEqual(EffectsVolume, Volume)) return;
    EffectsVolume = Volume;
    if (Volume == 0.f) StopEffects();
    else
    {
        if (auto* Warning = WardenWarning.Get()) Warning->SetVolumeMultiplier(Volume);
        for (const auto& Voice : Voices)
            if (auto* Playing = Voice.Get()) Playing->SetVolumeMultiplier((Playing->bIsUISound ? .42f : .55f) * Volume);
    }
    QueueAudioSettingsSave();
}

void UARFeedbackSubsystem::SetAmbienceVolume(float Value)
{
    const float Volume = SafeVolume(Value, AmbienceVolume);
    if (FMath::IsNearlyEqual(AmbienceVolume, Volume)) return;
    AmbienceVolume = Volume;
    if (Volume == 0.f) StopSoundscape();
    QueueAudioSettingsSave();
}

void UARFeedbackSubsystem::QueueAudioSettingsSave()
{
    if (AudioSettingsPath.IsEmpty()) return;
    bAudioSettingsDirty = true;
    SaveAudioAt = FPlatformTime::Seconds() + .30;
}

void UARFeedbackSubsystem::SaveAudioSettings()
{
    if (!bAudioSettingsDirty) return;
    SaveAudioAt = 0.;
    FConfigFile Settings;
    Settings.SetString(AudioSection, TEXT("Enabled"), bSoundEnabled ? TEXT("True") : TEXT("False"));
    Settings.SetString(AudioSection, TEXT("EffectsVolume"), *FString::SanitizeFloat(EffectsVolume));
    Settings.SetString(AudioSection, TEXT("AmbienceVolume"), *FString::SanitizeFloat(AmbienceVolume));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(AudioSettingsPath), true);
    bAudioSettingsDirty = !Settings.Write(AudioSettingsPath, false);
    if (bAudioSettingsDirty)
        UE_LOG(LogTemp, Warning, TEXT("Could not write Ashen Rift audio preferences."));
}

void UARFeedbackSubsystem::RefreshWardenEncounter(AARBoss& Boss, float Now)
{
    EngagedWarden = &Boss;
    WardenActiveUntil = Now + 2.f;
}

void UARFeedbackSubsystem::StopSoundscape()
{
    ReleaseLoop(Ambience, AmbienceGain);
    ReleaseLoop(Score, ScoreGain);
    AmbienceWorld.Reset();
}

bool UARFeedbackSubsystem::TickSoundscape(float DeltaSeconds)
{
    if (SaveAudioAt > 0. && FPlatformTime::Seconds() >= SaveAudioAt) SaveAudioSettings();
    auto* World = GetWorld();
    const auto* State = Cast<UARRunGameInstance>(GetGameInstance());
    if (!bSoundEnabled || AmbienceVolume <= 0.f || !World || !State || !World->IsGameWorld() ||
        !World->HasBegunPlay() || !World->AllowAudioPlayback())
    {
        StopSoundscape();
        return true;
    }

    if (AmbienceWorld.Get() != World)
    {
        StopSoundscape();
        AmbienceWorld = World;
    }
    const auto* Mode = World->GetAuthGameMode<AARPrototypeGameMode>();
    if (!Mode || World->IsPaused()) return true;
    const bool bTown = Mode->IsExpeditionTown() || State->Phase == EARRunPhase::Hub;
    const auto* Boss = EngagedWarden.Get();
    const bool bInFight = WardenScore && !bTown && State->Phase == EARRunPhase::InDungeon && Boss &&
        Boss->GetWorld() == World && !Boss->Health->bDead && World->GetTimeSeconds() < WardenActiveUntil;
    const bool bWarning = bInFight && WardenWarning.IsValid() && WardenWarning->IsPlaying();
    const float Bed = bInFight ? (bWarning ? .10f : .28f) :
        (State->Phase == EARRunPhase::Extracting ? .35f : .85f);
    const float Music = bInFight ? (bWarning ? .13f : .76f) : 0.f;
    const float FadeRate = bWarning ? 14.f : 1.05f;
    UpdateLoop(*World, bTown ? TownAmbience : DungeonAmbience, Ambience, AmbienceGain,
        TEXT("AshenRiftAmbience"), AmbienceVolume * Bed, DeltaSeconds, FadeRate);
    UpdateLoop(*World, WardenScore, Score, ScoreGain, TEXT("AshenRiftWardenScore"),
        AmbienceVolume * Music, DeltaSeconds, FadeRate);
    return true;
}
