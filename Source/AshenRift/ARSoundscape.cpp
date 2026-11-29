#include "ARCombatFeedback.h"

#include "ARPrototype.h"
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
}

void UARFeedbackSubsystem::InitializeSoundscape()
{
    bool bAutomation = false;
    bool bAudioTest = false;
#if WITH_DEV_AUTOMATION_TESTS
    bAutomation = FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile"));
    bAudioTest = bAutomation && FParse::Param(FCommandLine::Get(), TEXT("ARAudioSettingsTest"));
#endif
    bPlaySoundscape = !bAutomation || bAudioTest;
    if (!bAutomation || bAudioTest)
    {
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
    }
    if (bPlaySoundscape)
    {
        TownAmbience = LoadObject<USoundWave>(nullptr, TEXT("/Game/AshenRift/Audio/S_ARAtmosphere_Town.S_ARAtmosphere_Town"));
        DungeonAmbience = LoadObject<USoundWave>(nullptr, TEXT("/Game/AshenRift/Audio/S_ARAtmosphere_Ruins.S_ARAtmosphere_Ruins"));
        SoundscapeTick = FTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UARFeedbackSubsystem::TickSoundscape));
    }
}

void UARFeedbackSubsystem::ShutdownSoundscape()
{
    if (SoundscapeTick.IsValid()) FTicker::GetCoreTicker().RemoveTicker(SoundscapeTick);
    SaveAudioSettings();
    StopAmbience();
    StopEffects();
}

void UARFeedbackSubsystem::StopEffects()
{
    for (const auto& Voice : Voices)
        if (auto* Playing = Voice.Get()) Playing->Stop();
    Voices.Empty();
}

void UARFeedbackSubsystem::SetSoundEnabled(bool bEnabled)
{
    if (bSoundEnabled == bEnabled) return;
    bSoundEnabled = bEnabled;
    if (!bEnabled)
    {
        StopEffects();
        StopAmbience();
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
        for (const auto& Voice : Voices)
            if (auto* Playing = Voice.Get()) Playing->SetVolumeMultiplier((Playing->bIsUISound ? .42f : .55f) * Volume);
    QueueAudioSettingsSave();
}

void UARFeedbackSubsystem::SetAmbienceVolume(float Value)
{
    const float Volume = SafeVolume(Value, AmbienceVolume);
    if (FMath::IsNearlyEqual(AmbienceVolume, Volume)) return;
    AmbienceVolume = Volume;
    if (Volume == 0.f) StopAmbience();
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

void UARFeedbackSubsystem::StopAmbience()
{
    if (IsValid(Ambience))
    {
        Ambience->Stop();
        if (IsValid(Ambience)) Ambience->DestroyComponent();
    }
    Ambience = nullptr;
    AmbienceWorld.Reset();
    AmbienceGain = 0.f;
}

bool UARFeedbackSubsystem::TickSoundscape(float DeltaSeconds)
{
    if (SaveAudioAt > 0. && FPlatformTime::Seconds() >= SaveAudioAt) SaveAudioSettings();
    auto* World = GetWorld();
    const auto* State = Cast<UARRunGameInstance>(GetGameInstance());
    if (!bSoundEnabled || AmbienceVolume <= 0.f || !World || !State || !World->IsGameWorld() ||
        !World->HasBegunPlay() || !World->AllowAudioPlayback())
    {
        StopAmbience();
        return true;
    }

    if (!IsValid(Ambience) || AmbienceWorld.Get() != World) StopAmbience();
    const auto* Mode = World->GetAuthGameMode<AARPrototypeGameMode>();
    if (!Mode) return true;
    auto* Wanted = Mode->IsExpeditionTown() || State->Phase == EARRunPhase::Hub ? TownAmbience : DungeonAmbience;
    if (World->IsPaused()) return true;
    if (Ambience)
    {
        const bool bCurrentTrack = Ambience->Sound == Wanted;
        // Lower the bed during the countdown so the extraction cue stays audible.
        const float Target = bCurrentTrack ? AmbienceVolume * (State->Phase == EARRunPhase::Extracting ? .35f : .85f) : 0.f;
        const float Gain = FMath::FInterpConstantTo(AmbienceGain, Target, DeltaSeconds, 1.05f);
        if (!bCurrentTrack && Gain <= KINDA_SMALL_NUMBER) StopAmbience();
        else if (!FMath::IsNearlyEqual(Gain, AmbienceGain))
        {
            AmbienceGain = Gain;
            Ambience->SetVolumeMultiplier(FMath::Max(.001f, Gain));
        }
    }
    if (!Ambience && Wanted)
    {
        Ambience = UGameplayStatics::CreateSound2D(World, Wanted, .001f, 1.f, 0.f, nullptr, false, false);
        if (Ambience)
        {
            AmbienceWorld = World;
            Ambience->ComponentTags.Add(TEXT("AshenRiftAmbience"));
            Ambience->SetUISound(false);
            Ambience->Play();
        }
    }
    return true;
}
