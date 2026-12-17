// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Settings/ScrubbySettingsSubsystem.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTagContainer.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "Systems/Settings/ScrubbySettingsDeveloperConfig.h"
#include "Systems/VoiceCasting/Recognition/VoiceRecognizerSubsystem.h"
#include "Systems/VoiceChat/ScrubbyVoiceChatSubsystem.h"
#include "UserSettings/EnhancedInputUserSettings.h"

DEFINE_LOG_CATEGORY(LogScrubbySettings);

namespace ScrubbySettingsIni
{
	static const TCHAR* Section = TEXT("/Script/ScrubbyBooGame.ScrubbySettingsSubsystem");
}

void UScrubbySettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Ensure Voice subsystems initialize first so we can sync VoiceChatVolume cleanly.
	Collection.InitializeDependency<UScrubbyVoiceChatSubsystem>();
	Collection.InitializeDependency<UVoiceRecognizerSubsystem>();

	LoadFromEngineAndIni();

	if (const UScrubbyVoiceChatSubsystem* VoiceChat = GetVoiceChatSubsystem())
	{
		AudioSettings.VoiceChatVolume = VoiceChat->GetVoiceSettings().MasterVoiceVolume;
	}

	ApplyRuntimeDisplayExtras();
	ApplyUnfocusedAudioRule();
	ApplyColorblindFilter();

	if (!HasAnyFlags(RF_ClassDefaultObject))
	{
		PostWorldInitHandle = FWorldDelegates::OnPostWorldInitialization.AddUObject(
			this, &UScrubbySettingsSubsystem::HandlePostWorldInitialization);
		WorldBeginTearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(
			this, &UScrubbySettingsSubsystem::HandleWorldBeginTearDown);
		RegisterConsoleCommands();
	}

	UE_LOG(LogScrubbySettings, Log, TEXT("SettingsSubsystem initialized (Res=%dx%d, Preset=%d, FOV=%.1f, MasterVol=%.2f)."),
		DisplaySettings.Resolution.X,
		DisplaySettings.Resolution.Y,
		static_cast<int32>(DisplaySettings.OverallQuality),
		DisplaySettings.FieldOfView,
		AudioSettings.MasterVolume);
}

void UScrubbySettingsSubsystem::Deinitialize()
{
	UnregisterConsoleCommands();

	if (PostWorldInitHandle.IsValid())
	{
		FWorldDelegates::OnPostWorldInitialization.Remove(PostWorldInitHandle);
		PostWorldInitHandle.Reset();
	}

	if (WorldBeginTearDownHandle.IsValid())
	{
		FWorldDelegates::OnWorldBeginTearDown.Remove(WorldBeginTearDownHandle);
		WorldBeginTearDownHandle.Reset();
	}

	Super::Deinitialize();
}

// ============================================================================
// Display & Graphics
// ============================================================================

TArray<FScrubbyResolutionOption> UScrubbySettingsSubsystem::GetSupportedResolutions() const
{
	TArray<FIntPoint> RawResolutions;
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(RawResolutions);

	if (RawResolutions.Num() == 0)
	{
		RawResolutions = {
			FIntPoint(1280, 720),
			FIntPoint(1600, 900),
			FIntPoint(1920, 1080),
			FIntPoint(2560, 1440),
			FIntPoint(3840, 2160)
		};
	}

	RawResolutions.Sort([](const FIntPoint& A, const FIntPoint& B)
	{
		return (A.X != B.X) ? (A.X < B.X) : (A.Y < B.Y);
	});

	TArray<FScrubbyResolutionOption> Options;
	Options.Reserve(RawResolutions.Num());

	for (const FIntPoint& Res : RawResolutions)
	{
		const bool bAlreadyAdded = Options.ContainsByPredicate([&Res](const FScrubbyResolutionOption& Existing)
		{
			return Existing.Resolution == Res;
		});
		if (bAlreadyAdded)
		{
			continue;
		}

		FScrubbyResolutionOption& Entry = Options.AddDefaulted_GetRef();
		Entry.Resolution = Res;
		Entry.DisplayLabel = FString::Printf(TEXT("%d x %d"), Res.X, Res.Y);
	}

	return Options;
}

TArray<float> UScrubbySettingsSubsystem::GetFrameRateLimitPresets()
{
	return { 0.0f, 30.0f, 60.0f, 90.0f, 120.0f, 144.0f, 165.0f, 240.0f };
}

void UScrubbySettingsSubsystem::SetWindowMode(EScrubbyWindowMode NewMode)
{
	if (DisplaySettings.WindowMode == NewMode)
	{
		return;
	}

	DisplaySettings.WindowMode = NewMode;
	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetScreenResolution(FIntPoint NewResolution)
{
	if (NewResolution.X <= 0 || NewResolution.Y <= 0 || DisplaySettings.Resolution == NewResolution)
	{
		return;
	}

	DisplaySettings.Resolution = NewResolution;
	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetVSyncEnabled(bool bEnabled)
{
	if (DisplaySettings.bVSyncEnabled == bEnabled)
	{
		return;
	}

	DisplaySettings.bVSyncEnabled = bEnabled;
	if (UGameUserSettings* EngineSettings = UGameUserSettings::GetGameUserSettings())
	{
		EngineSettings->SetVSyncEnabled(bEnabled);
		EngineSettings->ApplyNonResolutionSettings();
		EngineSettings->SaveSettings();
	}

	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetFrameRateLimit(float NewLimit)
{
	const float SanitizedLimit = (NewLimit <= 0.0f) ? 0.0f : FMath::Clamp(NewLimit, 15.0f, 360.0f);
	if (FMath::IsNearlyEqual(DisplaySettings.FrameRateLimit, SanitizedLimit))
	{
		return;
	}

	DisplaySettings.FrameRateLimit = SanitizedLimit;
	if (UGameUserSettings* EngineSettings = UGameUserSettings::GetGameUserSettings())
	{
		EngineSettings->SetFrameRateLimit(SanitizedLimit);
		EngineSettings->ApplyNonResolutionSettings();
		EngineSettings->SaveSettings();
	}

	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetResolutionScalePercent(float NewScalePercent)
{
	const float Clamped = FMath::Clamp(NewScalePercent, 50.0f, 100.0f);
	if (FMath::IsNearlyEqual(DisplaySettings.ResolutionScalePercent, Clamped))
	{
		return;
	}

	DisplaySettings.ResolutionScalePercent = Clamped;
	if (UGameUserSettings* EngineSettings = UGameUserSettings::GetGameUserSettings())
	{
		EngineSettings->SetResolutionScaleValueEx(Clamped);
		EngineSettings->ApplyNonResolutionSettings();
		EngineSettings->SaveSettings();
	}

	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetOverallQualityPreset(EScrubbyQualityPreset NewPreset)
{
	DisplaySettings.OverallQuality = NewPreset;

	if (NewPreset != EScrubbyQualityPreset::Custom)
	{
		const int32 Level = FMath::Clamp(static_cast<int32>(NewPreset), 0, 3);
		DisplaySettings.ViewDistanceQuality = Level;
		DisplaySettings.AntiAliasingQuality = Level;
		DisplaySettings.ShadowQuality = Level;
		DisplaySettings.GlobalIlluminationQuality = Level;
		DisplaySettings.ReflectionQuality = Level;
		DisplaySettings.PostProcessingQuality = Level;
		DisplaySettings.TextureQuality = Level;
		DisplaySettings.VisualEffectQuality = Level;
		DisplaySettings.FoliageQuality = Level;
		DisplaySettings.ShadingQuality = Level;

		if (UGameUserSettings* EngineSettings = UGameUserSettings::GetGameUserSettings())
		{
			EngineSettings->SetOverallScalabilityLevel(Level);
			EngineSettings->ApplyNonResolutionSettings();
			EngineSettings->SaveSettings();
		}
	}

	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetViewDistanceQuality(int32 Level)
{
	DisplaySettings.ViewDistanceQuality = FMath::Clamp(Level, 0, 4);
	ApplyScalabilityUpdate();
}

void UScrubbySettingsSubsystem::SetAntiAliasingQuality(int32 Level)
{
	DisplaySettings.AntiAliasingQuality = FMath::Clamp(Level, 0, 4);
	ApplyScalabilityUpdate();
}

void UScrubbySettingsSubsystem::SetShadowQuality(int32 Level)
{
	DisplaySettings.ShadowQuality = FMath::Clamp(Level, 0, 4);
	ApplyScalabilityUpdate();
}

void UScrubbySettingsSubsystem::SetGlobalIlluminationQuality(int32 Level)
{
	DisplaySettings.GlobalIlluminationQuality = FMath::Clamp(Level, 0, 4);
	ApplyScalabilityUpdate();
}

void UScrubbySettingsSubsystem::SetReflectionQuality(int32 Level)
{
	DisplaySettings.ReflectionQuality = FMath::Clamp(Level, 0, 4);
	ApplyScalabilityUpdate();
}

void UScrubbySettingsSubsystem::SetPostProcessingQuality(int32 Level)
{
	DisplaySettings.PostProcessingQuality = FMath::Clamp(Level, 0, 4);
	ApplyScalabilityUpdate();
}

void UScrubbySettingsSubsystem::SetTextureQuality(int32 Level)
{
	DisplaySettings.TextureQuality = FMath::Clamp(Level, 0, 4);
	ApplyScalabilityUpdate();
}

void UScrubbySettingsSubsystem::SetVisualEffectQuality(int32 Level)
{
	DisplaySettings.VisualEffectQuality = FMath::Clamp(Level, 0, 4);
	ApplyScalabilityUpdate();
}

void UScrubbySettingsSubsystem::SetFoliageQuality(int32 Level)
{
	DisplaySettings.FoliageQuality = FMath::Clamp(Level, 0, 4);
	ApplyScalabilityUpdate();
}

void UScrubbySettingsSubsystem::SetShadingQuality(int32 Level)
{
	DisplaySettings.ShadingQuality = FMath::Clamp(Level, 0, 4);
	ApplyScalabilityUpdate();
}

void UScrubbySettingsSubsystem::SetDisplayGamma(float NewGamma)
{
	const float Clamped = FMath::Clamp(NewGamma, 1.5f, 3.0f);
	if (FMath::IsNearlyEqual(DisplaySettings.DisplayGamma, Clamped))
	{
		return;
	}

	DisplaySettings.DisplayGamma = Clamped;
	ApplyRuntimeDisplayExtras();
	SaveCustomSettingsToIni();
	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetMotionBlurEnabled(bool bEnabled)
{
	if (DisplaySettings.bMotionBlurEnabled == bEnabled)
	{
		return;
	}

	DisplaySettings.bMotionBlurEnabled = bEnabled;
	ApplyRuntimeDisplayExtras();
	SaveCustomSettingsToIni();
	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetFieldOfView(float NewFOV)
{
	const float Clamped = FMath::Clamp(NewFOV, 70.0f, 110.0f);
	if (FMath::IsNearlyEqual(DisplaySettings.FieldOfView, Clamped))
	{
		return;
	}

	DisplaySettings.FieldOfView = Clamped;
	SaveCustomSettingsToIni();
	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::ApplyFOVToPlayerController(APlayerController* PlayerController) const
{
	if (!PlayerController || !PlayerController->IsLocalController())
	{
		return;
	}

	if (APlayerCameraManager* CameraManager = PlayerController->PlayerCameraManager)
	{
		CameraManager->SetFOV(DisplaySettings.FieldOfView);
	}
}

void UScrubbySettingsSubsystem::ApplyDisplaySettings(bool bCheckForCommandLineOverrides)
{
	if (UGameUserSettings* EngineSettings = UGameUserSettings::GetGameUserSettings())
	{
		PreApplyDisplaySnapshot = DisplaySettings;
		bHasPreApplyDisplaySnapshot = true;

		PushToGameUserSettings(EngineSettings);
		EngineSettings->ApplySettings(bCheckForCommandLineOverrides);
		EngineSettings->SaveSettings();
	}

	ApplyRuntimeDisplayExtras();
	SaveCustomSettingsToIni();
	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::ConfirmDisplaySettings()
{
	if (UGameUserSettings* EngineSettings = UGameUserSettings::GetGameUserSettings())
	{
		EngineSettings->ConfirmVideoMode();
		EngineSettings->SaveSettings();
		SyncFromGameUserSettings(EngineSettings);
	}

	PreApplyDisplaySnapshot = DisplaySettings;
	bHasPreApplyDisplaySnapshot = true;
	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
}

void UScrubbySettingsSubsystem::RevertDisplaySettings()
{
	if (UGameUserSettings* EngineSettings = UGameUserSettings::GetGameUserSettings())
	{
		EngineSettings->RevertVideoMode();
		EngineSettings->ApplyResolutionSettings(false);
		EngineSettings->SaveSettings();
		SyncFromGameUserSettings(EngineSettings);
	}
	else if (bHasPreApplyDisplaySnapshot)
	{
		DisplaySettings = PreApplyDisplaySnapshot;
	}

	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::RunHardwareBenchmarkAndApply()
{
	if (UGameUserSettings* EngineSettings = UGameUserSettings::GetGameUserSettings())
	{
		EngineSettings->RunHardwareBenchmark();
		EngineSettings->ApplyHardwareBenchmarkResults();
		EngineSettings->SaveSettings();
		SyncFromGameUserSettings(EngineSettings);
	}

	RecomputeOverallQualityPreset();
	SaveCustomSettingsToIni();
	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

// ============================================================================
// Audio
// ============================================================================

void UScrubbySettingsSubsystem::SetMasterVolume(float NewVolume)
{
	const float Clamped = FMath::Clamp(NewVolume, 0.0f, 1.0f);
	if (FMath::IsNearlyEqual(AudioSettings.MasterVolume, Clamped))
	{
		return;
	}

	AudioSettings.MasterVolume = Clamped;
	ApplyAudioSettings();
	SaveCustomSettingsToIni();
	OnAudioSettingsChanged.Broadcast(AudioSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetSFXVolume(float NewVolume)
{
	const float Clamped = FMath::Clamp(NewVolume, 0.0f, 1.0f);
	if (FMath::IsNearlyEqual(AudioSettings.SFXVolume, Clamped))
	{
		return;
	}

	AudioSettings.SFXVolume = Clamped;
	ApplyAudioSettings();
	SaveCustomSettingsToIni();
	OnAudioSettingsChanged.Broadcast(AudioSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetMusicVolume(float NewVolume)
{
	const float Clamped = FMath::Clamp(NewVolume, 0.0f, 1.0f);
	if (FMath::IsNearlyEqual(AudioSettings.MusicVolume, Clamped))
	{
		return;
	}

	AudioSettings.MusicVolume = Clamped;
	ApplyAudioSettings();
	SaveCustomSettingsToIni();
	OnAudioSettingsChanged.Broadcast(AudioSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetAmbienceVolume(float NewVolume)
{
	const float Clamped = FMath::Clamp(NewVolume, 0.0f, 1.0f);
	if (FMath::IsNearlyEqual(AudioSettings.AmbienceVolume, Clamped))
	{
		return;
	}

	AudioSettings.AmbienceVolume = Clamped;
	ApplyAudioSettings();
	SaveCustomSettingsToIni();
	OnAudioSettingsChanged.Broadcast(AudioSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetVoiceChatVolume(float NewVolume)
{
	const float Clamped = FMath::Clamp(NewVolume, 0.0f, 2.0f);
	if (FMath::IsNearlyEqual(AudioSettings.VoiceChatVolume, Clamped))
	{
		return;
	}

	AudioSettings.VoiceChatVolume = Clamped;
	if (UScrubbyVoiceChatSubsystem* VoiceChat = GetVoiceChatSubsystem())
	{
		VoiceChat->SetMasterVoiceVolume(Clamped);
	}

	ApplyAudioSettings();
	SaveCustomSettingsToIni();
	OnAudioSettingsChanged.Broadcast(AudioSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetMuteWhenUnfocused(bool bMute)
{
	if (AudioSettings.bMuteWhenUnfocused == bMute)
	{
		return;
	}

	AudioSettings.bMuteWhenUnfocused = bMute;
	ApplyUnfocusedAudioRule();
	SaveCustomSettingsToIni();
	OnAudioSettingsChanged.Broadcast(AudioSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetAudioRoutingAssets(
	USoundMix* InMasterMix,
	USoundClass* InMasterClass,
	USoundClass* InSFXClass,
	USoundClass* InMusicClass,
	USoundClass* InAmbienceClass,
	USoundClass* InVoiceClass)
{
	OverrideMasterSoundMix = InMasterMix;
	OverrideMasterSoundClass = InMasterClass;
	OverrideSFXSoundClass = InSFXClass;
	OverrideMusicSoundClass = InMusicClass;
	OverrideAmbienceSoundClass = InAmbienceClass;
	OverrideVoiceSoundClass = InVoiceClass;

	ApplyAudioSettings();
}

void UScrubbySettingsSubsystem::ApplyAudioSettings(UObject* WorldContextObject)
{
	ApplyUnfocusedAudioRule();

	UWorld* TargetWorld = ResolveTargetWorld(WorldContextObject);
	if (!TargetWorld || TargetWorld->bIsTearingDown || !TargetWorld->IsGameWorld() || TargetWorld->GetAudioDeviceRaw() == nullptr)
	{
		return;
	}

	USoundMix* SoundMix = nullptr;
	USoundClass* MasterClass = nullptr;
	USoundClass* SFXClass = nullptr;
	USoundClass* MusicClass = nullptr;
	USoundClass* AmbienceClass = nullptr;
	USoundClass* VoiceClass = nullptr;
	ResolveAudioAssets(SoundMix, MasterClass, SFXClass, MusicClass, AmbienceClass, VoiceClass);

	if (!SoundMix)
	{
		return;
	}

	UGameplayStatics::PushSoundMixModifier(TargetWorld, SoundMix);

	const auto ApplyBusVolume = [TargetWorld, SoundMix](USoundClass* SoundClass, float Volume)
	{
		if (SoundClass)
		{
			UGameplayStatics::SetSoundMixClassOverride(TargetWorld, SoundMix, SoundClass, Volume, 1.0f, 0.0f, true);
		}
	};

	ApplyBusVolume(MasterClass, AudioSettings.MasterVolume);
	ApplyBusVolume(SFXClass, AudioSettings.SFXVolume);
	ApplyBusVolume(MusicClass, AudioSettings.MusicVolume);
	ApplyBusVolume(AmbienceClass, AudioSettings.AmbienceVolume);
	ApplyBusVolume(VoiceClass, FMath::Clamp(AudioSettings.VoiceChatVolume, 0.0f, 2.0f));
}

// ============================================================================
// Controls & Gameplay
// ============================================================================

void UScrubbySettingsSubsystem::SetMouseSensitivity(float NewSensitivity)
{
	const float Clamped = FMath::Clamp(NewSensitivity, 0.1f, 3.0f);
	if (FMath::IsNearlyEqual(ControlsSettings.MouseSensitivity, Clamped))
	{
		return;
	}

	ControlsSettings.MouseSensitivity = Clamped;
	SaveCustomSettingsToIni();
	OnControlsSettingsChanged.Broadcast(ControlsSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetInvertMouseY(bool bInvert)
{
	if (ControlsSettings.bInvertMouseY == bInvert)
	{
		return;
	}

	ControlsSettings.bInvertMouseY = bInvert;
	SaveCustomSettingsToIni();
	OnControlsSettingsChanged.Broadcast(ControlsSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetInvertMouseX(bool bInvert)
{
	if (ControlsSettings.bInvertMouseX == bInvert)
	{
		return;
	}

	ControlsSettings.bInvertMouseX = bInvert;
	SaveCustomSettingsToIni();
	OnControlsSettingsChanged.Broadcast(ControlsSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetSprintMode(EScrubbyInputToggleMode NewMode)
{
	if (ControlsSettings.SprintMode == NewMode)
	{
		return;
	}

	ControlsSettings.SprintMode = NewMode;
	SaveCustomSettingsToIni();
	OnControlsSettingsChanged.Broadcast(ControlsSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetCrouchMode(EScrubbyInputToggleMode NewMode)
{
	if (ControlsSettings.CrouchMode == NewMode)
	{
		return;
	}

	ControlsSettings.CrouchMode = NewMode;
	SaveCustomSettingsToIni();
	OnControlsSettingsChanged.Broadcast(ControlsSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetGrabMode(EScrubbyInputToggleMode NewMode)
{
	if (ControlsSettings.GrabMode == NewMode)
	{
		return;
	}

	ControlsSettings.GrabMode = NewMode;
	SaveCustomSettingsToIni();
	OnControlsSettingsChanged.Broadcast(ControlsSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetCameraBobScale(float NewScale)
{
	const float Clamped = FMath::Clamp(NewScale, 0.0f, 1.0f);
	if (FMath::IsNearlyEqual(ControlsSettings.CameraBobScale, Clamped))
	{
		return;
	}

	ControlsSettings.CameraBobScale = Clamped;
	SaveCustomSettingsToIni();
	OnControlsSettingsChanged.Broadcast(ControlsSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetShowFpsCounter(bool bShow)
{
	if (ControlsSettings.bShowFpsCounter == bShow)
	{
		return;
	}

	ControlsSettings.bShowFpsCounter = bShow;
	SaveCustomSettingsToIni();
	OnControlsSettingsChanged.Broadcast(ControlsSettings);
	OnSettingsChanged.Broadcast();
}

FVector2D UScrubbySettingsSubsystem::ApplyLookInputSettings(FVector2D RawLookInput) const
{
	const float ScaleX = ControlsSettings.MouseSensitivity * (ControlsSettings.bInvertMouseX ? -1.0f : 1.0f);
	const float ScaleY = ControlsSettings.MouseSensitivity * (ControlsSettings.bInvertMouseY ? -1.0f : 1.0f);
	return FVector2D(RawLookInput.X * ScaleX, RawLookInput.Y * ScaleY);
}

// ============================================================================
// Accessibility
// ============================================================================

void UScrubbySettingsSubsystem::SetSubtitlesEnabled(bool bEnabled)
{
	if (AccessibilitySettings.bSubtitlesEnabled == bEnabled)
	{
		return;
	}

	AccessibilitySettings.bSubtitlesEnabled = bEnabled;
	SaveCustomSettingsToIni();
	OnAccessibilitySettingsChanged.Broadcast(AccessibilitySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetSubtitleScale(float NewScale)
{
	const float Clamped = FMath::Clamp(NewScale, 0.75f, 1.5f);
	if (FMath::IsNearlyEqual(AccessibilitySettings.SubtitleScale, Clamped))
	{
		return;
	}

	AccessibilitySettings.SubtitleScale = Clamped;
	SaveCustomSettingsToIni();
	OnAccessibilitySettingsChanged.Broadcast(AccessibilitySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetScreenShakeScale(float NewScale)
{
	const float Clamped = FMath::Clamp(NewScale, 0.0f, 1.0f);
	if (FMath::IsNearlyEqual(AccessibilitySettings.ScreenShakeScale, Clamped))
	{
		return;
	}

	AccessibilitySettings.ScreenShakeScale = Clamped;
	SaveCustomSettingsToIni();
	OnAccessibilitySettingsChanged.Broadcast(AccessibilitySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetReduceFlashes(bool bReduce)
{
	if (AccessibilitySettings.bReduceFlashes == bReduce)
	{
		return;
	}

	AccessibilitySettings.bReduceFlashes = bReduce;
	SaveCustomSettingsToIni();
	OnAccessibilitySettingsChanged.Broadcast(AccessibilitySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::SetColorblindMode(EScrubbyColorblindMode Mode, float Severity)
{
	const float ClampedSeverity = (Mode == EScrubbyColorblindMode::Normal) ? 0.0f : FMath::Clamp(Severity, 0.0f, 1.0f);
	if (AccessibilitySettings.ColorblindMode == Mode && FMath::IsNearlyEqual(AccessibilitySettings.ColorblindSeverity, ClampedSeverity))
	{
		return;
	}

	AccessibilitySettings.ColorblindMode = Mode;
	AccessibilitySettings.ColorblindSeverity = ClampedSeverity;
	ApplyColorblindFilter();
	SaveCustomSettingsToIni();
	OnAccessibilitySettingsChanged.Broadcast(AccessibilitySettings);
	OnSettingsChanged.Broadcast();
}

// ============================================================================
// Voice Chat & Voice Casting Facade
// ============================================================================

EScrubbyVoiceInputMode UScrubbySettingsSubsystem::GetVoiceInputMode() const
{
	const UScrubbyVoiceChatSubsystem* VoiceChat = GetVoiceChatSubsystem();
	return VoiceChat ? VoiceChat->GetVoiceInputMode() : EScrubbyVoiceInputMode::OpenMic;
}

void UScrubbySettingsSubsystem::SetVoiceInputMode(EScrubbyVoiceInputMode NewMode)
{
	if (UScrubbyVoiceChatSubsystem* VoiceChat = GetVoiceChatSubsystem())
	{
		VoiceChat->SetVoiceInputMode(NewMode);
		OnSettingsChanged.Broadcast();
	}
}

float UScrubbySettingsSubsystem::GetVoiceNoiseGate() const
{
	const UScrubbyVoiceChatSubsystem* VoiceChat = GetVoiceChatSubsystem();
	return VoiceChat ? VoiceChat->GetVoiceSettings().NoiseGateThreshold : 0.04f;
}

void UScrubbySettingsSubsystem::SetVoiceNoiseGate(float NewThreshold)
{
	if (UScrubbyVoiceChatSubsystem* VoiceChat = GetVoiceChatSubsystem())
	{
		VoiceChat->SetNoiseGateThreshold(NewThreshold);
		OnSettingsChanged.Broadcast();
	}
}

bool UScrubbySettingsSubsystem::IsVoiceSelfMuted() const
{
	const UScrubbyVoiceChatSubsystem* VoiceChat = GetVoiceChatSubsystem();
	return VoiceChat ? VoiceChat->IsSelfMuted() : false;
}

void UScrubbySettingsSubsystem::SetVoiceSelfMuted(bool bSelfMuted)
{
	if (UScrubbyVoiceChatSubsystem* VoiceChat = GetVoiceChatSubsystem())
	{
		VoiceChat->SetSelfMuted(bSelfMuted);
		OnSettingsChanged.Broadcast();
	}
}

void UScrubbySettingsSubsystem::SetMicTestMeteringEnabled(bool bEnabled)
{
	if (UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem())
	{
		Recognizer->SetMicTestMeteringEnabled(bEnabled);
	}
}

float UScrubbySettingsSubsystem::GetLocalMicAmplitude() const
{
	const UScrubbyVoiceChatSubsystem* VoiceChat = GetVoiceChatSubsystem();
	const UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();

	const float VoiceChatAmp = VoiceChat ? VoiceChat->GetLocalMicAmplitude() : 0.0f;
	const float RecognizerAmp = Recognizer ? Recognizer->GetCurrentMicLevelNormalized() : 0.0f;
	return FMath::Max(VoiceChatAmp, RecognizerAmp);
}

TArray<FString> UScrubbySettingsSubsystem::GetSupportedChantLanguageLabels() const
{
	return UVoiceRecognizerSubsystem::GetSupportedLanguageLabels();
}

FString UScrubbySettingsSubsystem::GetPreferredChantLanguageLabel() const
{
	const UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	return Recognizer ? Recognizer->GetPreferredLanguageLabel() : TEXT("English");
}

void UScrubbySettingsSubsystem::SetPreferredChantLanguageByLabel(const FString& DisplayLabel)
{
	if (UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem())
	{
		Recognizer->SetPreferredLanguageByLabel(DisplayLabel);
		OnSettingsChanged.Broadcast();
	}
}

TArray<FVoiceCaptureDeviceEntry> UScrubbySettingsSubsystem::GetAvailableMicDevices() const
{
	UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	return Recognizer ? Recognizer->GetAvailableInputDevices() : TArray<FVoiceCaptureDeviceEntry>();
}

bool UScrubbySettingsSubsystem::SetMicDeviceById(const FString& DeviceId, const FString& FallbackDeviceName)
{
	UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	if (!Recognizer)
	{
		return false;
	}

	const bool bChanged = Recognizer->SetInputDeviceById(DeviceId, FallbackDeviceName);
	if (bChanged)
	{
		OnSettingsChanged.Broadcast();
	}
	return bChanged;
}

FString UScrubbySettingsSubsystem::GetActiveMicDeviceName() const
{
	const UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	return Recognizer ? Recognizer->GetActiveInputDeviceName() : FString();
}

TArray<FString> UScrubbySettingsSubsystem::GetAvailableVoiceModels() const
{
	const UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	return Recognizer ? Recognizer->GetAvailableVoiceModels() : TArray<FString>();
}

FString UScrubbySettingsSubsystem::GetSelectedVoiceModel() const
{
	const UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	return Recognizer ? Recognizer->GetSelectedVoiceModel() : FString();
}

void UScrubbySettingsSubsystem::SetSelectedVoiceModel(const FString& ModelFileName)
{
	if (UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem())
	{
		Recognizer->SetSelectedVoiceModel(ModelFileName);
		OnSettingsChanged.Broadcast();
	}
}

EScrubbyVoiceModelQuality UScrubbySettingsSubsystem::GetVoiceModelQuality() const
{
	const UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	if (!Recognizer)
	{
		return EScrubbyVoiceModelQuality::Auto;
	}

	const FString Override = Recognizer->GetSelectedVoiceModelOverride();
	if (Override.IsEmpty())
	{
		switch (Recognizer->GetPerformanceTier())
		{
		case EVoicePerformanceTier::FastCPU:
			return EScrubbyVoiceModelQuality::Low;
		case EVoicePerformanceTier::BalancedCPU:
			return EScrubbyVoiceModelQuality::Medium;
		case EVoicePerformanceTier::HighQualityGPU:
			return EScrubbyVoiceModelQuality::High;
		case EVoicePerformanceTier::Auto:
		default:
			return EScrubbyVoiceModelQuality::Auto;
		}
	}

	if (Override.Contains(TEXT("tiny"), ESearchCase::IgnoreCase))
	{
		return EScrubbyVoiceModelQuality::Low;
	}
	if (Override.Contains(TEXT("base"), ESearchCase::IgnoreCase))
	{
		return EScrubbyVoiceModelQuality::Medium;
	}
	if (Override.Contains(TEXT("small"), ESearchCase::IgnoreCase))
	{
		return EScrubbyVoiceModelQuality::High;
	}

	return EScrubbyVoiceModelQuality::Auto;
}

void UScrubbySettingsSubsystem::SetVoiceModelQuality(EScrubbyVoiceModelQuality NewQuality)
{
	UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	if (!Recognizer)
	{
		return;
	}

	switch (NewQuality)
	{
	case EScrubbyVoiceModelQuality::Low:
		Recognizer->SetSelectedVoiceModel(TEXT("ggml-tiny-q5_1.bin"));
		break;
	case EScrubbyVoiceModelQuality::Medium:
		Recognizer->SetSelectedVoiceModel(TEXT("ggml-base-q5_1.bin"));
		break;
	case EScrubbyVoiceModelQuality::High:
		Recognizer->SetSelectedVoiceModel(TEXT("ggml-small-q5_1.bin"));
		break;
	case EScrubbyVoiceModelQuality::Auto:
	default:
		if (Recognizer->GetPerformanceTier() != EVoicePerformanceTier::Auto)
		{
			Recognizer->SetPerformanceTier(EVoicePerformanceTier::Auto);
		}
		if (!Recognizer->GetSelectedVoiceModelOverride().IsEmpty())
		{
			Recognizer->SetSelectedVoiceModel(TEXT(""));
		}
		break;
	}

	OnSettingsChanged.Broadcast();
}

bool UScrubbySettingsSubsystem::IsVoiceGpuAccelerationAvailable() const
{
	const UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	return Recognizer ? Recognizer->IsGpuAccelerationAvailable() : false;
}

bool UScrubbySettingsSubsystem::GetUseVoiceGpuAcceleration() const
{
	const UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	return Recognizer ? Recognizer->GetUseGpuAcceleration() : false;
}

void UScrubbySettingsSubsystem::SetUseVoiceGpuAcceleration(bool bEnable)
{
	if (UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem())
	{
		Recognizer->SetUseGpuAcceleration(bEnable);
		OnSettingsChanged.Broadcast();
	}
}

EVoicePerformanceTier UScrubbySettingsSubsystem::GetVoicePerformanceTier() const
{
	const UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	return Recognizer ? Recognizer->GetPerformanceTier() : EVoicePerformanceTier::Auto;
}

void UScrubbySettingsSubsystem::SetVoicePerformanceTier(EVoicePerformanceTier NewTier)
{
	if (UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem())
	{
		Recognizer->SetPerformanceTier(NewTier);
		OnSettingsChanged.Broadcast();
	}
}

bool UScrubbySettingsSubsystem::IsStreamerSafeSubtitlesEnabled() const
{
	const UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	return Recognizer ? Recognizer->IsStreamerSafeSubtitlesEnabled() : false;
}

void UScrubbySettingsSubsystem::SetStreamerSafeSubtitlesEnabled(bool bEnabled)
{
	if (UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem())
	{
		Recognizer->SetStreamerSafeSubtitlesEnabled(bEnabled);
		OnSettingsChanged.Broadcast();
	}
}

EVoiceCastInputMode UScrubbySettingsSubsystem::GetSkillCastMode() const
{
	const UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem();
	return Recognizer ? Recognizer->GetPreferredCastInputMode() : EVoiceCastInputMode::Voice;
}

void UScrubbySettingsSubsystem::SetSkillCastMode(EVoiceCastInputMode NewMode)
{
	if (UVoiceRecognizerSubsystem* Recognizer = GetVoiceRecognizerSubsystem())
	{
		Recognizer->SetPreferredCastInputMode(NewMode);
		OnSettingsChanged.Broadcast();
	}
}

// ============================================================================
// Enhanced Input Key Rebinding
// ============================================================================

bool UScrubbySettingsSubsystem::IsKeyRebindingAvailable(APlayerController* PlayerController) const
{
	return GetEnhancedInputUserSettings(PlayerController) != nullptr;
}

TArray<FScrubbyKeyBindingEntry> UScrubbySettingsSubsystem::GetRemappableKeyBindings(APlayerController* PlayerController) const
{
	TArray<FScrubbyKeyBindingEntry> Entries;

	const UEnhancedInputUserSettings* InputSettings = GetEnhancedInputUserSettings(PlayerController);
	if (!InputSettings)
	{
		return Entries;
	}

	const UEnhancedPlayerMappableKeyProfile* Profile = InputSettings->GetActiveKeyProfile();
	if (!Profile)
	{
		return Entries;
	}

	const TMap<FName, FKeyMappingRow>& Rows = Profile->GetPlayerMappingRows();
	for (const TPair<FName, FKeyMappingRow>& RowPair : Rows)
	{
		for (const FPlayerKeyMapping& Mapping : RowPair.Value.Mappings)
		{
			if (!Mapping.IsValid())
			{
				continue;
			}

			FScrubbyKeyBindingEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.MappingName = Mapping.GetMappingName();
			Entry.DisplayName = Mapping.GetDisplayName().IsEmpty()
				? FText::FromName(Mapping.GetMappingName())
				: Mapping.GetDisplayName();
			Entry.DisplayCategory = Mapping.GetDisplayCategory();
			Entry.Slot = Mapping.GetSlot();
			Entry.CurrentKey = Mapping.GetCurrentKey();
			Entry.DefaultKey = Mapping.GetDefaultKey();
			Entry.bIsCustomized = Mapping.IsCustomized();
		}
	}

	Entries.Sort([](const FScrubbyKeyBindingEntry& A, const FScrubbyKeyBindingEntry& B)
	{
		const int32 CatCmp = A.DisplayCategory.ToString().Compare(B.DisplayCategory.ToString());
		if (CatCmp != 0)
		{
			return CatCmp < 0;
		}
		const int32 NameCmp = A.DisplayName.ToString().Compare(B.DisplayName.ToString());
		if (NameCmp != 0)
		{
			return NameCmp < 0;
		}
		return static_cast<uint8>(A.Slot) < static_cast<uint8>(B.Slot);
	});

	return Entries;
}

FKey UScrubbySettingsSubsystem::GetCurrentKeyForMapping(
	APlayerController* PlayerController,
	FName MappingName,
	EPlayerMappableKeySlot Slot) const
{
	if (MappingName.IsNone())
	{
		return EKeys::Invalid;
	}

	const UEnhancedInputUserSettings* InputSettings = GetEnhancedInputUserSettings(PlayerController);
	const UEnhancedPlayerMappableKeyProfile* Profile = InputSettings ? InputSettings->GetActiveKeyProfile() : nullptr;
	if (!Profile)
	{
		return EKeys::Invalid;
	}

	const FKeyMappingRow* Row = Profile->GetPlayerMappingRows().Find(MappingName);
	if (!Row)
	{
		return EKeys::Invalid;
	}

	FKey FallbackKey = EKeys::Invalid;
	for (const FPlayerKeyMapping& Mapping : Row->Mappings)
	{
		if (!Mapping.IsValid())
		{
			continue;
		}

		if (Mapping.GetSlot() == Slot)
		{
			return Mapping.GetCurrentKey();
		}

		if (!FallbackKey.IsValid())
		{
			FallbackKey = Mapping.GetCurrentKey();
		}
	}

	return FallbackKey;
}

FText UScrubbySettingsSubsystem::GetKeyDisplayText(
	APlayerController* PlayerController,
	FName MappingName,
	EPlayerMappableKeySlot Slot,
	bool bUseShortLabels) const
{
	return FormatKeyDisplayText(GetCurrentKeyForMapping(PlayerController, MappingName, Slot), bUseShortLabels);
}

FText UScrubbySettingsSubsystem::FormatKeyDisplayText(FKey Key, bool bUseShortLabels)
{
	if (!Key.IsValid())
	{
		return NSLOCTEXT("ScrubbySettings", "UnboundKey", "Unbound");
	}

	if (bUseShortLabels)
	{
		static const TMap<FKey, const TCHAR*> ShortLabels = {
			{ EKeys::LeftMouseButton,   TEXT("LMB") },
			{ EKeys::RightMouseButton,  TEXT("RMB") },
			{ EKeys::MiddleMouseButton, TEXT("MMB") },
			{ EKeys::ThumbMouseButton,  TEXT("MB4") },
			{ EKeys::ThumbMouseButton2, TEXT("MB5") },
			{ EKeys::LeftShift,         TEXT("Shift") },
			{ EKeys::RightShift,        TEXT("R-Shift") },
			{ EKeys::LeftControl,       TEXT("Ctrl") },
			{ EKeys::RightControl,      TEXT("R-Ctrl") },
			{ EKeys::LeftAlt,           TEXT("Alt") },
			{ EKeys::RightAlt,          TEXT("R-Alt") },
			{ EKeys::SpaceBar,          TEXT("Space") },
			{ EKeys::Escape,            TEXT("Esc") },
			{ EKeys::BackSpace,         TEXT("Backspace") },
			{ EKeys::Tab,               TEXT("Tab") },
			{ EKeys::CapsLock,          TEXT("Caps") },
			{ EKeys::Enter,             TEXT("Enter") }
		};

		if (const TCHAR* const* FoundLabel = ShortLabels.Find(Key))
		{
			return FText::FromString(*FoundLabel);
		}
	}

	return Key.GetDisplayName(false);
}

TArray<FScrubbyKeyBindingEntry> UScrubbySettingsSubsystem::FindConflictingKeyBindings(
	APlayerController* PlayerController,
	FName MappingName,
	FKey CandidateKey) const
{
	TArray<FScrubbyKeyBindingEntry> Conflicts;
	if (!CandidateKey.IsValid())
	{
		return Conflicts;
	}

	const TArray<FScrubbyKeyBindingEntry> AllBindings = GetRemappableKeyBindings(PlayerController);
	for (const FScrubbyKeyBindingEntry& Entry : AllBindings)
	{
		if (Entry.MappingName != MappingName && Entry.CurrentKey == CandidateKey)
		{
			Conflicts.Add(Entry);
		}
	}

	return Conflicts;
}

bool UScrubbySettingsSubsystem::RemapKeyBinding(
	APlayerController* PlayerController,
	FName MappingName,
	EPlayerMappableKeySlot Slot,
	FKey NewKey,
	FString& OutFailureReason)
{
	OutFailureReason.Reset();

	UEnhancedInputUserSettings* InputSettings = GetEnhancedInputUserSettings(PlayerController);
	if (!InputSettings)
	{
		OutFailureReason = TEXT("Enhanced Input User Settings are disabled or unavailable.");
		return false;
	}

	const FKey PreviousKey = GetCurrentKeyForMapping(PlayerController, MappingName, Slot);
	const TArray<FScrubbyKeyBindingEntry> Conflicts = FindConflictingKeyBindings(PlayerController, MappingName, NewKey);

	FMapPlayerKeyArgs Args;
	Args.MappingName = MappingName;
	Args.Slot = Slot;
	Args.NewKey = NewKey;
	Args.bCreateMatchingSlotIfNeeded = true;

	FGameplayTagContainer FailureTags;
	InputSettings->MapPlayerKey(Args, FailureTags);

	if (!FailureTags.IsEmpty())
	{
		OutFailureReason = FailureTags.ToStringSimple();
		return false;
	}

	// Auto-swap any conflicting bindings back to the previous key so no action is left unbound.
	if (PreviousKey.IsValid() && PreviousKey != NewKey)
	{
		for (const FScrubbyKeyBindingEntry& Conflict : Conflicts)
		{
			FMapPlayerKeyArgs SwapArgs;
			SwapArgs.MappingName = Conflict.MappingName;
			SwapArgs.Slot = Conflict.Slot;
			SwapArgs.NewKey = PreviousKey;
			SwapArgs.bCreateMatchingSlotIfNeeded = true;

			FGameplayTagContainer SwapFailureTags;
			InputSettings->MapPlayerKey(SwapArgs, SwapFailureTags);
			if (!SwapFailureTags.IsEmpty())
			{
				UE_LOG(LogScrubbySettings, Warning, TEXT("Could not auto-swap conflicting binding '%s': %s"),
					*Conflict.MappingName.ToString(), *SwapFailureTags.ToStringSimple());
			}
		}
	}

	InputSettings->ApplySettings();
	InputSettings->SaveSettings();
	OnKeyBindingsChanged.Broadcast();
	OnSettingsChanged.Broadcast();
	return true;
}

bool UScrubbySettingsSubsystem::ResetKeyBindingToDefault(
	APlayerController* PlayerController,
	FName MappingName,
	EPlayerMappableKeySlot Slot)
{
	UEnhancedInputUserSettings* InputSettings = GetEnhancedInputUserSettings(PlayerController);
	if (!InputSettings)
	{
		return false;
	}

	FMapPlayerKeyArgs Args;
	Args.MappingName = MappingName;
	Args.Slot = Slot;

	FGameplayTagContainer FailureTags;
	InputSettings->ResetAllPlayerKeysInRow(Args, FailureTags);

	if (!FailureTags.IsEmpty())
	{
		return false;
	}

	InputSettings->ApplySettings();
	InputSettings->SaveSettings();
	OnKeyBindingsChanged.Broadcast();
	OnSettingsChanged.Broadcast();
	return true;
}

bool UScrubbySettingsSubsystem::ResetAllKeyBindingsToDefault(APlayerController* PlayerController)
{
	UEnhancedInputUserSettings* InputSettings = GetEnhancedInputUserSettings(PlayerController);
	if (!InputSettings)
	{
		return false;
	}

	FGameplayTagContainer FailureTags;
	InputSettings->ResetKeyProfileIdToDefault(InputSettings->GetActiveKeyProfileId(), FailureTags);

	if (!FailureTags.IsEmpty())
	{
		return false;
	}

	InputSettings->ApplySettings();
	InputSettings->SaveSettings();
	OnKeyBindingsChanged.Broadcast();
	OnSettingsChanged.Broadcast();
	return true;
}

// ============================================================================
// Persistence & Reset
// ============================================================================

void UScrubbySettingsSubsystem::ApplyAndSaveAllSettings(UObject* WorldContextObject)
{
	ApplyDisplaySettings(false);
	ApplyAudioSettings(WorldContextObject);
	ApplyColorblindFilter();
	SaveCustomSettingsToIni();
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::ReloadSettingsFromDisk()
{
	LoadFromEngineAndIni();
	ApplyRuntimeDisplayExtras();
	ApplyUnfocusedAudioRule();
	ApplyColorblindFilter();
	ApplyAudioSettings();

	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnAudioSettingsChanged.Broadcast(AudioSettings);
	OnControlsSettingsChanged.Broadcast(ControlsSettings);
	OnAccessibilitySettingsChanged.Broadcast(AccessibilitySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::ResetDisplaySettingsToDefaults()
{
	const UScrubbySettingsDeveloperConfig* DevConfig = GetDefault<UScrubbySettingsDeveloperConfig>();

	DisplaySettings = FScrubbyDisplaySettings();
	if (DevConfig)
	{
		DisplaySettings.FieldOfView = FMath::Clamp(DevConfig->DefaultFieldOfView, 70.0f, 110.0f);
		DisplaySettings.DisplayGamma = FMath::Clamp(DevConfig->DefaultDisplayGamma, 1.5f, 3.0f);
	}

	if (UGameUserSettings* EngineSettings = UGameUserSettings::GetGameUserSettings())
	{
		EngineSettings->SetToDefaults();
		EngineSettings->SetOverallScalabilityLevel(2);
		EngineSettings->ApplySettings(false);
		EngineSettings->SaveSettings();
		SyncFromGameUserSettings(EngineSettings);
	}

	ApplyRuntimeDisplayExtras();
	SaveCustomSettingsToIni();
	OnDisplaySettingsChanged.Broadcast(DisplaySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::ResetAudioSettingsToDefaults(UObject* WorldContextObject)
{
	AudioSettings = FScrubbyAudioSettings();

	if (UScrubbyVoiceChatSubsystem* VoiceChat = GetVoiceChatSubsystem())
	{
		VoiceChat->SetMasterVoiceVolume(AudioSettings.VoiceChatVolume);
	}

	ApplyAudioSettings(WorldContextObject);
	SaveCustomSettingsToIni();
	OnAudioSettingsChanged.Broadcast(AudioSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::ResetControlsSettingsToDefaults()
{
	ControlsSettings = FScrubbyControlsSettings();
	SaveCustomSettingsToIni();
	OnControlsSettingsChanged.Broadcast(ControlsSettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::ResetAccessibilitySettingsToDefaults()
{
	AccessibilitySettings = FScrubbyAccessibilitySettings();
	ApplyColorblindFilter();
	SaveCustomSettingsToIni();
	OnAccessibilitySettingsChanged.Broadcast(AccessibilitySettings);
	OnSettingsChanged.Broadcast();
}

void UScrubbySettingsSubsystem::ResetAllSettingsToDefaults(UObject* WorldContextObject)
{
	ResetDisplaySettingsToDefaults();
	ResetAudioSettingsToDefaults(WorldContextObject);
	ResetControlsSettingsToDefaults();
	ResetAccessibilitySettingsToDefaults();
	OnSettingsChanged.Broadcast();
}

// ============================================================================
// Internal Helpers
// ============================================================================

void UScrubbySettingsSubsystem::LoadFromEngineAndIni()
{
	const UScrubbySettingsDeveloperConfig* DevConfig = GetDefault<UScrubbySettingsDeveloperConfig>();
	DisplaySettings = FScrubbyDisplaySettings();
	if (DevConfig)
	{
		DisplaySettings.FieldOfView = FMath::Clamp(DevConfig->DefaultFieldOfView, 70.0f, 110.0f);
		DisplaySettings.DisplayGamma = FMath::Clamp(DevConfig->DefaultDisplayGamma, 1.5f, 3.0f);
	}

	if (UGameUserSettings* EngineSettings = UGameUserSettings::GetGameUserSettings())
	{
		EngineSettings->LoadSettings(false);
		SyncFromGameUserSettings(EngineSettings);
	}

	if (!GConfig)
	{
		return;
	}

	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("DisplayGamma"), DisplaySettings.DisplayGamma, GGameUserSettingsIni);
	GConfig->GetBool(ScrubbySettingsIni::Section, TEXT("bMotionBlurEnabled"), DisplaySettings.bMotionBlurEnabled, GGameUserSettingsIni);
	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("FieldOfView"), DisplaySettings.FieldOfView, GGameUserSettingsIni);
	DisplaySettings.DisplayGamma = FMath::Clamp(DisplaySettings.DisplayGamma, 1.5f, 3.0f);
	DisplaySettings.FieldOfView = FMath::Clamp(DisplaySettings.FieldOfView, 70.0f, 110.0f);

	AudioSettings = FScrubbyAudioSettings();
	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("MasterVolume"), AudioSettings.MasterVolume, GGameUserSettingsIni);
	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("SFXVolume"), AudioSettings.SFXVolume, GGameUserSettingsIni);
	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("MusicVolume"), AudioSettings.MusicVolume, GGameUserSettingsIni);
	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("AmbienceVolume"), AudioSettings.AmbienceVolume, GGameUserSettingsIni);
	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("VoiceChatVolume"), AudioSettings.VoiceChatVolume, GGameUserSettingsIni);
	GConfig->GetBool(ScrubbySettingsIni::Section, TEXT("bMuteWhenUnfocused"), AudioSettings.bMuteWhenUnfocused, GGameUserSettingsIni);
	AudioSettings.MasterVolume = FMath::Clamp(AudioSettings.MasterVolume, 0.0f, 1.0f);
	AudioSettings.SFXVolume = FMath::Clamp(AudioSettings.SFXVolume, 0.0f, 1.0f);
	AudioSettings.MusicVolume = FMath::Clamp(AudioSettings.MusicVolume, 0.0f, 1.0f);
	AudioSettings.AmbienceVolume = FMath::Clamp(AudioSettings.AmbienceVolume, 0.0f, 1.0f);
	AudioSettings.VoiceChatVolume = FMath::Clamp(AudioSettings.VoiceChatVolume, 0.0f, 2.0f);

	ControlsSettings = FScrubbyControlsSettings();
	int32 SprintModeInt = static_cast<int32>(ControlsSettings.SprintMode);
	int32 CrouchModeInt = static_cast<int32>(ControlsSettings.CrouchMode);
	int32 GrabModeInt = static_cast<int32>(ControlsSettings.GrabMode);
	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("MouseSensitivity"), ControlsSettings.MouseSensitivity, GGameUserSettingsIni);
	GConfig->GetBool(ScrubbySettingsIni::Section, TEXT("bInvertMouseY"), ControlsSettings.bInvertMouseY, GGameUserSettingsIni);
	GConfig->GetBool(ScrubbySettingsIni::Section, TEXT("bInvertMouseX"), ControlsSettings.bInvertMouseX, GGameUserSettingsIni);
	GConfig->GetInt(ScrubbySettingsIni::Section, TEXT("SprintMode"), SprintModeInt, GGameUserSettingsIni);
	GConfig->GetInt(ScrubbySettingsIni::Section, TEXT("CrouchMode"), CrouchModeInt, GGameUserSettingsIni);
	GConfig->GetInt(ScrubbySettingsIni::Section, TEXT("GrabMode"), GrabModeInt, GGameUserSettingsIni);
	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("CameraBobScale"), ControlsSettings.CameraBobScale, GGameUserSettingsIni);
	GConfig->GetBool(ScrubbySettingsIni::Section, TEXT("bShowFpsCounter"), ControlsSettings.bShowFpsCounter, GGameUserSettingsIni);
	ControlsSettings.MouseSensitivity = FMath::Clamp(ControlsSettings.MouseSensitivity, 0.1f, 3.0f);
	ControlsSettings.SprintMode = (SprintModeInt == static_cast<int32>(EScrubbyInputToggleMode::Toggle))
		? EScrubbyInputToggleMode::Toggle
		: EScrubbyInputToggleMode::Hold;
	ControlsSettings.CrouchMode = (CrouchModeInt == static_cast<int32>(EScrubbyInputToggleMode::Hold))
		? EScrubbyInputToggleMode::Hold
		: EScrubbyInputToggleMode::Toggle;
	ControlsSettings.GrabMode = (GrabModeInt == static_cast<int32>(EScrubbyInputToggleMode::Toggle))
		? EScrubbyInputToggleMode::Toggle
		: EScrubbyInputToggleMode::Hold;
	ControlsSettings.CameraBobScale = FMath::Clamp(ControlsSettings.CameraBobScale, 0.0f, 1.0f);

	AccessibilitySettings = FScrubbyAccessibilitySettings();
	int32 ColorblindInt = static_cast<int32>(AccessibilitySettings.ColorblindMode);
	GConfig->GetBool(ScrubbySettingsIni::Section, TEXT("bSubtitlesEnabled"), AccessibilitySettings.bSubtitlesEnabled, GGameUserSettingsIni);
	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("SubtitleScale"), AccessibilitySettings.SubtitleScale, GGameUserSettingsIni);
	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("ScreenShakeScale"), AccessibilitySettings.ScreenShakeScale, GGameUserSettingsIni);
	GConfig->GetBool(ScrubbySettingsIni::Section, TEXT("bReduceFlashes"), AccessibilitySettings.bReduceFlashes, GGameUserSettingsIni);
	GConfig->GetInt(ScrubbySettingsIni::Section, TEXT("ColorblindMode"), ColorblindInt, GGameUserSettingsIni);
	GConfig->GetFloat(ScrubbySettingsIni::Section, TEXT("ColorblindSeverity"), AccessibilitySettings.ColorblindSeverity, GGameUserSettingsIni);
	AccessibilitySettings.SubtitleScale = FMath::Clamp(AccessibilitySettings.SubtitleScale, 0.75f, 1.5f);
	AccessibilitySettings.ScreenShakeScale = FMath::Clamp(AccessibilitySettings.ScreenShakeScale, 0.0f, 1.0f);
	AccessibilitySettings.ColorblindMode = static_cast<EScrubbyColorblindMode>(FMath::Clamp(ColorblindInt, 0, 3));
	AccessibilitySettings.ColorblindSeverity = FMath::Clamp(AccessibilitySettings.ColorblindSeverity, 0.0f, 1.0f);

	PreApplyDisplaySnapshot = DisplaySettings;
	bHasPreApplyDisplaySnapshot = true;
}

void UScrubbySettingsSubsystem::SaveCustomSettingsToIni() const
{
	if (!GConfig)
	{
		return;
	}

	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("DisplayGamma"), DisplaySettings.DisplayGamma, GGameUserSettingsIni);
	GConfig->SetBool(ScrubbySettingsIni::Section, TEXT("bMotionBlurEnabled"), DisplaySettings.bMotionBlurEnabled, GGameUserSettingsIni);
	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("FieldOfView"), DisplaySettings.FieldOfView, GGameUserSettingsIni);

	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("MasterVolume"), AudioSettings.MasterVolume, GGameUserSettingsIni);
	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("SFXVolume"), AudioSettings.SFXVolume, GGameUserSettingsIni);
	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("MusicVolume"), AudioSettings.MusicVolume, GGameUserSettingsIni);
	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("AmbienceVolume"), AudioSettings.AmbienceVolume, GGameUserSettingsIni);
	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("VoiceChatVolume"), AudioSettings.VoiceChatVolume, GGameUserSettingsIni);
	GConfig->SetBool(ScrubbySettingsIni::Section, TEXT("bMuteWhenUnfocused"), AudioSettings.bMuteWhenUnfocused, GGameUserSettingsIni);

	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("MouseSensitivity"), ControlsSettings.MouseSensitivity, GGameUserSettingsIni);
	GConfig->SetBool(ScrubbySettingsIni::Section, TEXT("bInvertMouseY"), ControlsSettings.bInvertMouseY, GGameUserSettingsIni);
	GConfig->SetBool(ScrubbySettingsIni::Section, TEXT("bInvertMouseX"), ControlsSettings.bInvertMouseX, GGameUserSettingsIni);
	GConfig->SetInt(ScrubbySettingsIni::Section, TEXT("SprintMode"), static_cast<int32>(ControlsSettings.SprintMode), GGameUserSettingsIni);
	GConfig->SetInt(ScrubbySettingsIni::Section, TEXT("CrouchMode"), static_cast<int32>(ControlsSettings.CrouchMode), GGameUserSettingsIni);
	GConfig->SetInt(ScrubbySettingsIni::Section, TEXT("GrabMode"), static_cast<int32>(ControlsSettings.GrabMode), GGameUserSettingsIni);
	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("CameraBobScale"), ControlsSettings.CameraBobScale, GGameUserSettingsIni);
	GConfig->SetBool(ScrubbySettingsIni::Section, TEXT("bShowFpsCounter"), ControlsSettings.bShowFpsCounter, GGameUserSettingsIni);

	GConfig->SetBool(ScrubbySettingsIni::Section, TEXT("bSubtitlesEnabled"), AccessibilitySettings.bSubtitlesEnabled, GGameUserSettingsIni);
	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("SubtitleScale"), AccessibilitySettings.SubtitleScale, GGameUserSettingsIni);
	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("ScreenShakeScale"), AccessibilitySettings.ScreenShakeScale, GGameUserSettingsIni);
	GConfig->SetBool(ScrubbySettingsIni::Section, TEXT("bReduceFlashes"), AccessibilitySettings.bReduceFlashes, GGameUserSettingsIni);
	GConfig->SetInt(ScrubbySettingsIni::Section, TEXT("ColorblindMode"), static_cast<int32>(AccessibilitySettings.ColorblindMode), GGameUserSettingsIni);
	GConfig->SetFloat(ScrubbySettingsIni::Section, TEXT("ColorblindSeverity"), AccessibilitySettings.ColorblindSeverity, GGameUserSettingsIni);

	GConfig->Flush(false, GGameUserSettingsIni);
}

void UScrubbySettingsSubsystem::SyncFromGameUserSettings(const UGameUserSettings* EngineSettings)
{
	if (!EngineSettings)
	{
		return;
	}

	DisplaySettings.WindowMode = FromEngineWindowMode(EngineSettings->GetFullscreenMode());
	DisplaySettings.Resolution = EngineSettings->GetScreenResolution();
	DisplaySettings.bVSyncEnabled = EngineSettings->IsVSyncEnabled();
	DisplaySettings.FrameRateLimit = EngineSettings->GetFrameRateLimit();

	float ScaleNormalized = 1.0f;
	float ScaleValue = 100.0f;
	float MinScale = 25.0f;
	float MaxScale = 100.0f;
	EngineSettings->GetResolutionScaleInformationEx(ScaleNormalized, ScaleValue, MinScale, MaxScale);
	DisplaySettings.ResolutionScalePercent = FMath::Clamp(ScaleValue, 50.0f, 100.0f);

	DisplaySettings.ViewDistanceQuality = EngineSettings->GetViewDistanceQuality();
	DisplaySettings.AntiAliasingQuality = EngineSettings->GetAntiAliasingQuality();
	DisplaySettings.ShadowQuality = EngineSettings->GetShadowQuality();
	DisplaySettings.GlobalIlluminationQuality = EngineSettings->GetGlobalIlluminationQuality();
	DisplaySettings.ReflectionQuality = EngineSettings->GetReflectionQuality();
	DisplaySettings.PostProcessingQuality = EngineSettings->GetPostProcessingQuality();
	DisplaySettings.TextureQuality = EngineSettings->GetTextureQuality();
	DisplaySettings.VisualEffectQuality = EngineSettings->GetVisualEffectQuality();
	DisplaySettings.FoliageQuality = EngineSettings->GetFoliageQuality();
	DisplaySettings.ShadingQuality = EngineSettings->GetShadingQuality();

	RecomputeOverallQualityPreset();
}

void UScrubbySettingsSubsystem::PushToGameUserSettings(UGameUserSettings* EngineSettings) const
{
	if (!EngineSettings)
	{
		return;
	}

	EngineSettings->SetFullscreenMode(ToEngineWindowMode(DisplaySettings.WindowMode));
	EngineSettings->SetScreenResolution(DisplaySettings.Resolution);
	EngineSettings->SetVSyncEnabled(DisplaySettings.bVSyncEnabled);
	EngineSettings->SetFrameRateLimit(DisplaySettings.FrameRateLimit);
	EngineSettings->SetResolutionScaleValueEx(DisplaySettings.ResolutionScalePercent);

	EngineSettings->SetViewDistanceQuality(DisplaySettings.ViewDistanceQuality);
	EngineSettings->SetAntiAliasingQuality(DisplaySettings.AntiAliasingQuality);
	EngineSettings->SetShadowQuality(DisplaySettings.ShadowQuality);
	EngineSettings->SetGlobalIlluminationQuality(DisplaySettings.GlobalIlluminationQuality);
	EngineSettings->SetReflectionQuality(DisplaySettings.ReflectionQuality);
	EngineSettings->SetPostProcessingQuality(DisplaySettings.PostProcessingQuality);
	EngineSettings->SetTextureQuality(DisplaySettings.TextureQuality);
	EngineSettings->SetVisualEffectQuality(DisplaySettings.VisualEffectQuality);
	EngineSettings->SetFoliageQuality(DisplaySettings.FoliageQuality);
	EngineSettings->SetShadingQuality(DisplaySettings.ShadingQuality);
}

void UScrubbySettingsSubsystem::ApplyRuntimeDisplayExtras() const
{
	if (GEngine)
	{
		GEngine->DisplayGamma = DisplaySettings.DisplayGamma;
	}

	if (IConsoleVariable* MotionBlurCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality")))
	{
		MotionBlurCVar->Set(DisplaySettings.bMotionBlurEnabled ? 4 : 0, ECVF_SetByGameSetting);
	}
}

void UScrubbySettingsSubsystem::ApplyUnfocusedAudioRule() const
{
	FApp::SetUnfocusedVolumeMultiplier(AudioSettings.bMuteWhenUnfocused ? 0.0f : 1.0f);
}

void UScrubbySettingsSubsystem::ApplyColorblindFilter() const
{
	EColorVisionDeficiency EngineMode = EColorVisionDeficiency::NormalVision;
	switch (AccessibilitySettings.ColorblindMode)
	{
	case EScrubbyColorblindMode::Deuteranope:
		EngineMode = EColorVisionDeficiency::Deuteranope;
		break;
	case EScrubbyColorblindMode::Protanope:
		EngineMode = EColorVisionDeficiency::Protanope;
		break;
	case EScrubbyColorblindMode::Tritanope:
		EngineMode = EColorVisionDeficiency::Tritanope;
		break;
	case EScrubbyColorblindMode::Normal:
	default:
		EngineMode = EColorVisionDeficiency::NormalVision;
		break;
	}

	const float Severity = (EngineMode == EColorVisionDeficiency::NormalVision)
		? 0.0f
		: FMath::Clamp(AccessibilitySettings.ColorblindSeverity, 0.0f, 1.0f);

	UWidgetBlueprintLibrary::SetColorVisionDeficiencyType(EngineMode, Severity, true, false);
}

void UScrubbySettingsSubsystem::ApplyScalabilityUpdate(bool bSaveAndBroadcast)
{
	RecomputeOverallQualityPreset();

	if (UGameUserSettings* EngineSettings = UGameUserSettings::GetGameUserSettings())
	{
		PushToGameUserSettings(EngineSettings);
		EngineSettings->ApplyNonResolutionSettings();
		if (bSaveAndBroadcast)
		{
			EngineSettings->SaveSettings();
		}
	}

	if (bSaveAndBroadcast)
	{
		OnDisplaySettingsChanged.Broadcast(DisplaySettings);
		OnSettingsChanged.Broadcast();
	}
}

void UScrubbySettingsSubsystem::RecomputeOverallQualityPreset()
{
	const int32 Base = DisplaySettings.ViewDistanceQuality;
	const bool bAllMatch =
		Base >= 0 && Base <= 3 &&
		DisplaySettings.AntiAliasingQuality == Base &&
		DisplaySettings.ShadowQuality == Base &&
		DisplaySettings.GlobalIlluminationQuality == Base &&
		DisplaySettings.ReflectionQuality == Base &&
		DisplaySettings.PostProcessingQuality == Base &&
		DisplaySettings.TextureQuality == Base &&
		DisplaySettings.VisualEffectQuality == Base &&
		DisplaySettings.FoliageQuality == Base &&
		DisplaySettings.ShadingQuality == Base;

	DisplaySettings.OverallQuality = bAllMatch
		? static_cast<EScrubbyQualityPreset>(Base)
		: EScrubbyQualityPreset::Custom;
}

void UScrubbySettingsSubsystem::HandlePostWorldInitialization(UWorld* World, const UWorld::InitializationValues IVS)
{
	if (!World || !World->IsGameWorld() || World->bIsTearingDown || World->IsInSeamlessTravel())
	{
		return;
	}

	const UGameInstance* OwnGI = GetGameInstance();
	if (OwnGI && World->GetGameInstance() != OwnGI)
	{
		return;
	}

	ApplyAudioSettings(World);
}

void UScrubbySettingsSubsystem::HandleWorldBeginTearDown(UWorld* World)
{
	if (!World || !World->IsGameWorld() || World->GetAudioDeviceRaw() == nullptr)
	{
		return;
	}

	const UGameInstance* OwnGI = GetGameInstance();
	if (OwnGI && World->GetGameInstance() != OwnGI)
	{
		return;
	}

	UGameplayStatics::ClearSoundMixModifiers(World);
}

UWorld* UScrubbySettingsSubsystem::ResolveTargetWorld(UObject* WorldContextObject) const
{
	if (WorldContextObject && GEngine)
	{
		if (UWorld* ContextWorld = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
		{
			return ContextWorld;
		}
	}

	if (const UGameInstance* GI = GetGameInstance())
	{
		return GI->GetWorld();
	}

	return nullptr;
}

UScrubbyVoiceChatSubsystem* UScrubbySettingsSubsystem::GetVoiceChatSubsystem() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UScrubbyVoiceChatSubsystem>() : nullptr;
}

UVoiceRecognizerSubsystem* UScrubbySettingsSubsystem::GetVoiceRecognizerSubsystem() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UVoiceRecognizerSubsystem>() : nullptr;
}

UEnhancedInputLocalPlayerSubsystem* UScrubbySettingsSubsystem::GetEnhancedInputSubsystem(APlayerController* PlayerController) const
{
	if (!PlayerController)
	{
		return nullptr;
	}

	const ULocalPlayer* LocalPlayer = PlayerController->GetLocalPlayer();
	return LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
}

UEnhancedInputUserSettings* UScrubbySettingsSubsystem::GetEnhancedInputUserSettings(APlayerController* PlayerController) const
{
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = GetEnhancedInputSubsystem(PlayerController);
	return InputSubsystem ? InputSubsystem->GetUserSettings() : nullptr;
}

void UScrubbySettingsSubsystem::ResolveAudioAssets(
	USoundMix*& OutMix,
	USoundClass*& OutMaster,
	USoundClass*& OutSFX,
	USoundClass*& OutMusic,
	USoundClass*& OutAmbience,
	USoundClass*& OutVoice) const
{
	const UScrubbySettingsDeveloperConfig* DevConfig = GetDefault<UScrubbySettingsDeveloperConfig>();

	OutMix = OverrideMasterSoundMix.Get();
	if (!OutMix && DevConfig && !DevConfig->MasterSoundMix.IsNull())
	{
		OutMix = DevConfig->MasterSoundMix.LoadSynchronous();
	}

	const auto ResolveClass = [](const TObjectPtr<USoundClass>& Override, const TSoftObjectPtr<USoundClass>& ConfigPtr) -> USoundClass*
	{
		if (Override)
		{
			return Override.Get();
		}
		return (!ConfigPtr.IsNull()) ? ConfigPtr.LoadSynchronous() : nullptr;
	};

	OutMaster = ResolveClass(OverrideMasterSoundClass, DevConfig ? DevConfig->MasterSoundClass : TSoftObjectPtr<USoundClass>());
	OutSFX = ResolveClass(OverrideSFXSoundClass, DevConfig ? DevConfig->SFXSoundClass : TSoftObjectPtr<USoundClass>());
	OutMusic = ResolveClass(OverrideMusicSoundClass, DevConfig ? DevConfig->MusicSoundClass : TSoftObjectPtr<USoundClass>());
	OutAmbience = ResolveClass(OverrideAmbienceSoundClass, DevConfig ? DevConfig->AmbienceSoundClass : TSoftObjectPtr<USoundClass>());
	OutVoice = ResolveClass(OverrideVoiceSoundClass, DevConfig ? DevConfig->VoiceSoundClass : TSoftObjectPtr<USoundClass>());
}

EScrubbyWindowMode UScrubbySettingsSubsystem::FromEngineWindowMode(EWindowMode::Type Mode)
{
	switch (Mode)
	{
	case EWindowMode::Fullscreen:
		return EScrubbyWindowMode::Fullscreen;
	case EWindowMode::Windowed:
		return EScrubbyWindowMode::Windowed;
	case EWindowMode::WindowedFullscreen:
	default:
		return EScrubbyWindowMode::WindowedFullscreen;
	}
}

EWindowMode::Type UScrubbySettingsSubsystem::ToEngineWindowMode(EScrubbyWindowMode Mode)
{
	switch (Mode)
	{
	case EScrubbyWindowMode::Fullscreen:
		return EWindowMode::Fullscreen;
	case EScrubbyWindowMode::Windowed:
		return EWindowMode::Windowed;
	case EScrubbyWindowMode::WindowedFullscreen:
	default:
		return EWindowMode::WindowedFullscreen;
	}
}

void UScrubbySettingsSubsystem::RegisterConsoleCommands()
{
	IConsoleManager& ConsoleMgr = IConsoleManager::Get();

	if (!DumpConsoleCmd && !ConsoleMgr.FindConsoleObject(TEXT("ScrubbySettings.Dump")))
	{
		DumpConsoleCmd = ConsoleMgr.RegisterConsoleCommand(
			TEXT("ScrubbySettings.Dump"),
			TEXT("Logs all current ScrubbyBoo Display, Audio, Controls, and Accessibility settings."),
			FConsoleCommandWithArgsDelegate::CreateUObject(this, &UScrubbySettingsSubsystem::HandleConsoleDump),
			ECVF_Default);
	}

	if (!ResetConsoleCmd && !ConsoleMgr.FindConsoleObject(TEXT("ScrubbySettings.Reset")))
	{
		ResetConsoleCmd = ConsoleMgr.RegisterConsoleCommand(
			TEXT("ScrubbySettings.Reset"),
			TEXT("Resets all ScrubbyBoo Display, Audio, Controls, and Accessibility settings to defaults."),
			FConsoleCommandWithArgsDelegate::CreateUObject(this, &UScrubbySettingsSubsystem::HandleConsoleReset),
			ECVF_Default);
	}
}

void UScrubbySettingsSubsystem::UnregisterConsoleCommands()
{
	IConsoleManager& ConsoleMgr = IConsoleManager::Get();

	if (DumpConsoleCmd)
	{
		ConsoleMgr.UnregisterConsoleObject(DumpConsoleCmd, false);
		DumpConsoleCmd = nullptr;
	}

	if (ResetConsoleCmd)
	{
		ConsoleMgr.UnregisterConsoleObject(ResetConsoleCmd, false);
		ResetConsoleCmd = nullptr;
	}
}

void UScrubbySettingsSubsystem::HandleConsoleDump(const TArray<FString>& Args)
{
	UE_LOG(LogScrubbySettings, Log,
		TEXT("[Display] Mode=%d Res=%dx%d VSync=%d FPS=%.0f Scale=%.0f%% Preset=%d Gamma=%.2f MotionBlur=%d FOV=%.1f"),
		static_cast<int32>(DisplaySettings.WindowMode),
		DisplaySettings.Resolution.X,
		DisplaySettings.Resolution.Y,
		DisplaySettings.bVSyncEnabled ? 1 : 0,
		DisplaySettings.FrameRateLimit,
		DisplaySettings.ResolutionScalePercent,
		static_cast<int32>(DisplaySettings.OverallQuality),
		DisplaySettings.DisplayGamma,
		DisplaySettings.bMotionBlurEnabled ? 1 : 0,
		DisplaySettings.FieldOfView);

	UE_LOG(LogScrubbySettings, Log,
		TEXT("[Audio] Master=%.2f SFX=%.2f Music=%.2f Ambience=%.2f Voice=%.2f MuteUnfocused=%d"),
		AudioSettings.MasterVolume,
		AudioSettings.SFXVolume,
		AudioSettings.MusicVolume,
		AudioSettings.AmbienceVolume,
		AudioSettings.VoiceChatVolume,
		AudioSettings.bMuteWhenUnfocused ? 1 : 0);

	UE_LOG(LogScrubbySettings, Log,
		TEXT("[Controls] Sens=%.2f InvertX=%d InvertY=%d Sprint=%d Crouch=%d Grab=%d Bob=%.2f ShowFPS=%d"),
		ControlsSettings.MouseSensitivity,
		ControlsSettings.bInvertMouseX ? 1 : 0,
		ControlsSettings.bInvertMouseY ? 1 : 0,
		static_cast<int32>(ControlsSettings.SprintMode),
		static_cast<int32>(ControlsSettings.CrouchMode),
		static_cast<int32>(ControlsSettings.GrabMode),
		ControlsSettings.CameraBobScale,
		ControlsSettings.bShowFpsCounter ? 1 : 0);

	UE_LOG(LogScrubbySettings, Log,
		TEXT("[Accessibility] Subtitles=%d SubScale=%.2f ShakeScale=%.2f ReduceFlashes=%d Colorblind=%d (%.2f)"),
		AccessibilitySettings.bSubtitlesEnabled ? 1 : 0,
		AccessibilitySettings.SubtitleScale,
		AccessibilitySettings.ScreenShakeScale,
		AccessibilitySettings.bReduceFlashes ? 1 : 0,
		static_cast<int32>(AccessibilitySettings.ColorblindMode),
		AccessibilitySettings.ColorblindSeverity);
}

void UScrubbySettingsSubsystem::HandleConsoleReset(const TArray<FString>& Args)
{
	ResetAllSettingsToDefaults();
	UE_LOG(LogScrubbySettings, Log, TEXT("All ScrubbyBoo settings reset to defaults."));
}
