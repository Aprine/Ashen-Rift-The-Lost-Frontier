#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/AudioComponent.h"
#include "Components/Slider.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"
#include "UnrealClient.h"
#include "../ARBranchWing.h"
#include "../ARCombatFeedback.h"
#include "../ARGameWidget.h"
#include "../ARPrototype.h"
#include "../ARRunGameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FARSoundscapeTest, "AshenRift.Integration.AmbienceAudio",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

namespace
{
    enum class EStep { Menu, Preferences, TownBed, TownSample, RuinsBed, RuinsSample, Extraction, AfterCancellation };

    class FSoundscapeCommand : public IAutomationLatentCommand
    {
    public:
        explicit FSoundscapeCommand(FAutomationTestBase& InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() > Deadline)
            {
                Test.AddError(FString::Printf(TEXT("Soundscape test timed out at step %d"), int32(Step)));
                return true;
            }
            UWorld* World = nullptr;
            for (const auto& Context : GEngine->GetWorldContexts())
                if (Context.WorldType == EWorldType::Game) World = Context.World();
            auto* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
            auto* Player = PC ? Cast<AARPlayerCharacter>(PC->GetPawn()) : nullptr;
            auto* HUD = PC ? Cast<AARPrototypeHUD>(PC->GetHUD()) : nullptr;
            auto* Mode = World ? World->GetAuthGameMode<AARPrototypeGameMode>() : nullptr;
            auto* State = World ? World->GetGameInstance<UARRunGameInstance>() : nullptr;
            auto* Audio = World ? UARFeedbackSubsystem::Get(World) : nullptr;
            if (!Player || !HUD || !HUD->GameUI || !Mode || !State || !Audio) return false;
            if (FScreenshotRequest::IsScreenshotRequested()) return false;
            auto* UI = HUD->GameUI;
            const float Now = World->GetTimeSeconds();
            switch (Step)
            {
            case EStep::Menu:
            {
                if (!Mode->IsExpeditionTown() || !Player->IsAtCamp() || Now < .5f) return false;
                if (!Test.TestTrue(TEXT("Both original stereo assets are imported as loops"),
                    CheckAsset(TEXT("S_ARAtmosphere_Town"), 20.f) &&
                    CheckAsset(TEXT("S_ARAtmosphere_Ruins"), 24.f))) return true;
                if (!UI->OpenMainMenu()) return false;
                if (!Test.TestTrue(TEXT("Title settings are available on their own screen"),
                    UI->ExecuteAction(TEXT("TitleSettings")) && UI->CurrentScreen() == EARUIScreen::TitleSettings)) return true;
                TArray<USlider*> Sliders;
                UI->WidgetTree->ForEachWidget([&Sliders](UWidget* Widget)
                { if (auto* Slider = Cast<USlider>(Widget)) Sliders.Add(Slider); });
                if (!Test.TestTrue(TEXT("Both independent sliders appear in title settings"), Sliders.Num() == 2 &&
                    UI->LabelText(TEXT("EffectsVolumeLabel")).Contains(TEXT("100%")) &&
                    UI->LabelText(TEXT("AmbienceVolumeLabel")).Contains(TEXT("65%")))) return true;
                for (auto* Slider : Sliders)
                {
                    const float Value = FMath::IsNearlyEqual(Slider->GetValue(), 1.f) ? .70f : .45f;
                    Slider->SetValue(Value);
                    Slider->OnValueChanged.Broadcast(Value);
                }
                if (!Test.TestTrue(TEXT("The slider bindings change both gains independently"),
                    FMath::IsNearlyEqual(Audio->GetEffectsVolume(), .70f) &&
                    FMath::IsNearlyEqual(Audio->GetAmbienceVolume(), .45f))) return true;
                UI->ExecuteAction(TEXT("Sound"));
                if (!Test.TestTrue(TEXT("Master mute stops both playback paths"), !Audio->bSoundEnabled &&
                    FindVoice() == nullptr && !Audio->PlayCue(EARFeedbackCue::Hit, FVector::ZeroVector))) return true;
                Step = EStep::Preferences;
                break;
            }
            case EStep::Preferences:
            {
                FConfigFile Stored;
                Stored.Read(SettingsPath);
                bool Enabled = true;
                float Effects = 0.f, Ambience = 0.f;
                if (!Stored.GetBool(TEXT("AshenRift.Audio"), TEXT("Enabled"), Enabled)) return false;
                if (!Test.TestTrue(TEXT("The local preferences save all three values together"), !Enabled &&
                    Stored.GetFloat(TEXT("AshenRift.Audio"), TEXT("EffectsVolume"), Effects) &&
                    Stored.GetFloat(TEXT("AshenRift.Audio"), TEXT("AmbienceVolume"), Ambience) &&
                    FMath::IsNearlyEqual(Effects, .70f) && FMath::IsNearlyEqual(Ambience, .45f))) return true;
                UI->ExecuteAction(TEXT("Sound"));
                if (bRendered)
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("AudioSettings034.png"), true, false);
                Step = EStep::TownBed;
                break;
            }
            case EStep::TownBed:
                if (bRendered)
                {
                    auto* Voice = FindVoice();
                    if (!MatchesVoice(Voice, TEXT("S_ARAtmosphere_Town"), .45f * .85f)) return false;
                    TownVoice = Voice;
                    RecordFrom(*World, Now);
                    Step = EStep::TownSample;
                    break;
                }
                return Depart(*UI);
            case EStep::TownSample:
                if (Now < SampleUntil) return false;
                FinishSample(*World, TEXT("Soundscape034_Town"));
                return Depart(*UI);
            case EStep::RuinsBed:
                if (!World->GetMapName().EndsWith(TEXT("Map_RandomRuins")) || !Player->CanPlay() || Now < .75f) return false;
                if (bRendered && !MatchesVoice(FindVoice(), TEXT("S_ARAtmosphere_Ruins"), .45f * .85f)) return false;
                UI->TogglePause();
                if (!Test.TestTrue(TEXT("The pause menu rebuilds both controls with the same values"),
                    UI->CurrentScreen() == EARUIScreen::Pause &&
                    UI->LabelText(TEXT("EffectsVolumeLabel")).Contains(TEXT("70%")) &&
                    UI->LabelText(TEXT("AmbienceVolumeLabel")).Contains(TEXT("45%")) &&
                    UI->ExecuteAction(TEXT("Resume")))) return true;
                if (!bRendered) return FinishTest();
                if (!Test.TestTrue(TEXT("Map travel retires the town voice"),
                    !TownVoice.IsValid() || !TownVoice->IsPlaying())) return true;
                Audio->SetEffectsVolume(0.f);
                if (!Test.TestTrue(TEXT("Muting effects leaves the ambience setting intact"),
                    !Audio->PlayCue(EARFeedbackCue::Hit, FVector::ZeroVector) &&
                    FMath::IsNearlyEqual(Audio->GetAmbienceVolume(), .45f))) return true;
                RecordFrom(*World, Now);
                Step = EStep::RuinsSample;
                break;
            case EStep::RuinsSample:
                if (Now < SampleUntil) return false;
                FinishSample(*World, TEXT("Soundscape034_Ruins"));
                for (TActorIterator<AARExpeditionBranchWing> It(World); It; ++It)
                    if (It->bStandalone && It->IsBuilt())
                    {
                        BeforeExtraction = Player->GetActorLocation();
                        Player->SetActorLocation(It->Goal(static_cast<int32>(EARBranchRoom::Exit)) + FVector(0, 0, 105));
                        Player->Interact();
                        if (!Test.TestTrue(TEXT("Start a real extraction countdown"), State->Phase == EARRunPhase::Extracting))
                            return true;
                        Step = EStep::Extraction;
                        return false;
                    }
                Test.AddError(TEXT("The Ruins did not provide its extraction portal."));
                return true;
            case EStep::Extraction:
                if (!MatchesVoice(FindVoice(), TEXT("S_ARAtmosphere_Ruins"), .45f * .35f)) return false;
                if (!Test.TestTrue(TEXT("The same loop ducks while the portal countdown runs"),
                    State->Phase == EARRunPhase::Extracting)) return true;
                Player->SetActorLocation(BeforeExtraction);
                Step = EStep::AfterCancellation;
                break;
            case EStep::AfterCancellation:
                if (State->Phase != EARRunPhase::InDungeon ||
                    !MatchesVoice(FindVoice(), TEXT("S_ARAtmosphere_Ruins"), .45f * .85f)) return false;
                return FinishTest();
            }
            return false;
        }

    private:
        static bool CheckAsset(const TCHAR* Name, float Seconds)
        {
            const auto* Sound = LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/AshenRift/Audio/%s.%s"), Name, Name));
            return Sound && Sound->bLooping && Sound->NumChannels == 2 && FMath::IsNearlyEqual(Sound->Duration, Seconds, .05f);
        }

        static UAudioComponent* FindVoice()
        {
            for (TObjectIterator<UAudioComponent> It; It; ++It)
                if (IsValid(*It) && It->ComponentHasTag(TEXT("AshenRiftAmbience")) && It->IsPlaying()) return *It;
            return nullptr;
        }

        static bool MatchesVoice(const UAudioComponent* Voice, const TCHAR* Name, float Gain)
        {
            return Voice && Voice->Sound && Voice->Sound->GetFName() == FName(Name) &&
                FMath::IsNearlyEqual(Voice->VolumeMultiplier, Gain, .015f);
        }

        bool Depart(UARGameWidget& UI)
        {
            if (!Test.TestTrue(TEXT("Use normal menu and Ruins deployment"), UI.ExecuteAction(TEXT("TitleBack")) &&
                UI.ExecuteAction(TEXT("Start")) &&
                UI.ExecuteAction(TEXT("DeployRuins")))) return true;
            Step = EStep::RuinsBed;
            return false;
        }

        void RecordFrom(UWorld& World, float Now)
        {
            SampleUntil = Now + 1.25f;
            UAudioMixerBlueprintLibrary::StartRecordingOutput(&World, 1.25f);
        }

        static void FinishSample(UWorld& World, const TCHAR* Name)
        {
            UAudioMixerBlueprintLibrary::StopRecordingOutput(&World, EAudioRecordingExportType::WavFile, Name,
                FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AudioCaptures")));
        }

        bool FinishTest()
        {
            IFileManager::Get().Delete(*SettingsPath);
            return true;
        }

        FAutomationTestBase& Test;
        const double Deadline = FPlatformTime::Seconds() + 65.;
        const bool bRendered = FParse::Param(FCommandLine::Get(), TEXT("ARCaptureSoundscape"));
        const FString SettingsPath = FPaths::ProjectSavedDir() / TEXT("Config") /
            FString::Printf(TEXT("AshenRiftAudioTest-%u.ini"), FPlatformProcess::GetCurrentProcessId());
        EStep Step = EStep::Menu;
        float SampleUntil = 0.f;
        FVector BeforeExtraction = FVector::ZeroVector;
        TWeakObjectPtr<UAudioComponent> TownVoice;
    };
}

bool FARSoundscapeTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("ARTestProfile")) ||
        !FParse::Param(FCommandLine::Get(), TEXT("ARAudioSettingsTest")))
    {
        AddError(TEXT("Use Map_Hub -game -ARTestProfile -ARAudioSettingsTest."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FSoundscapeCommand(*this));
    return true;
}
#endif
