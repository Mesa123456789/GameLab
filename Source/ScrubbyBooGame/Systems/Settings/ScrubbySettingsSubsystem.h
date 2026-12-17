// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Systems/Settings/ScrubbySettingsTypes.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include "Systems/VoiceChat/ScrubbyVoiceChatTypes.h"
#include "ScrubbySettingsSubsystem.generated.h"

class APlayerController;
class IConsoleObject;
class UEnhancedInputLocalPlayerSubsystem;
class UEnhancedInputUserSettings;
class UGameUserSettings;
class UScrubbyVoiceChatSubsystem;
class USoundClass;
class USoundMix;
class UVoiceRecognizerSubsystem;
class UWorld;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnScrubbySettingsChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyDisplaySettingsChanged, const FScrubbyDisplaySettings&, NewDisplaySettings);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyAudioSettingsChanged, const FScrubbyAudioSettings&, NewAudioSettings);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyControlsSettingsChanged, const FScrubbyControlsSettings&, NewControlsSettings);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyAccessibilitySettingsChanged, const FScrubbyAccessibilitySettings&, NewAccessibilitySettings);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnScrubbyKeyBindingsChanged);

/**
 * Persistent client-local settings service for Display/Graphics, Audio, Controls,
 * Voice (unified facade over VoiceChat & VoiceCasting), Accessibility, and Enhanced Input keybinds.
 * Persists via UGameUserSettings and GameUserSettings.ini; never replicated across the network.
 */
UCLASS()
class SCRUBBYBOOGAME_API UScrubbySettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// --- Delegates (Bindable in UMG Settings / Pause Menu / HUD / Player BP) ---

	/** Fires whenever any settings category is modified, applied, or reset. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Settings")
	FOnScrubbySettingsChanged OnSettingsChanged;

	/** Fires whenever Display / Graphics / Camera FOV settings change. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Settings")
	FOnScrubbyDisplaySettingsChanged OnDisplaySettingsChanged;

	/** Fires whenever Audio volume or background mute settings change. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Settings")
	FOnScrubbyAudioSettingsChanged OnAudioSettingsChanged;

	/** Fires whenever Controls / Mouse / Gameplay toggle settings change. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Settings")
	FOnScrubbyControlsSettingsChanged OnControlsSettingsChanged;

	/** Fires whenever Accessibility settings change. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Settings")
	FOnScrubbyAccessibilitySettingsChanged OnAccessibilitySettingsChanged;

	/** Fires whenever Enhanced Input player key bindings change or reset. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Settings")
	FOnScrubbyKeyBindingsChanged OnKeyBindingsChanged;

	// --- Display & Graphics ---

	/** Returns the current Display & Graphics settings snapshot. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	const FScrubbyDisplaySettings& GetDisplaySettings() const { return DisplaySettings; }

	/** Returns supported screen resolutions formatted for UMG dropdowns. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	TArray<FScrubbyResolutionOption> GetSupportedResolutions() const;

	/** Returns standard frame rate limit presets in FPS (0.0 = Unlimited). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	static TArray<float> GetFrameRateLimitPresets();

	/** Updates the pending window presentation mode (call ApplyDisplaySettings to commit resolution/mode changes). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetWindowMode(EScrubbyWindowMode NewMode);

	/** Updates the pending screen resolution (call ApplyDisplaySettings to commit resolution/mode changes). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetScreenResolution(FIntPoint NewResolution);

	/** Enables or disables VSync and saves immediately. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetVSyncEnabled(bool bEnabled);

	/** Sets the frame rate cap in FPS (0.0 = Unlimited) and applies immediately. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetFrameRateLimit(float NewLimit);

	/** Sets render resolution scale percentage (50.0 - 100.0) and applies immediately. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetResolutionScalePercent(float NewScalePercent);

	/** Applies an overall graphics preset (Low..Epic); passing Custom preserves individual overrides. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetOverallQualityPreset(EScrubbyQualityPreset NewPreset);

	/** Sets View Distance quality level (0 - 4) and applies scalability. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetViewDistanceQuality(int32 Level);

	/** Sets Anti-Aliasing quality level (0 - 4) and applies scalability. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetAntiAliasingQuality(int32 Level);

	/** Sets Shadow quality level (0 - 4) and applies scalability. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetShadowQuality(int32 Level);

	/** Sets Global Illumination quality level (0 - 4) and applies scalability. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetGlobalIlluminationQuality(int32 Level);

	/** Sets Reflection quality level (0 - 4) and applies scalability. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetReflectionQuality(int32 Level);

	/** Sets Post-Processing quality level (0 - 4) and applies scalability. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetPostProcessingQuality(int32 Level);

	/** Sets Texture quality level (0 - 4) and applies scalability. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetTextureQuality(int32 Level);

	/** Sets Visual Effects quality level (0 - 4) and applies scalability. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetVisualEffectQuality(int32 Level);

	/** Sets Foliage quality level (0 - 4) and applies scalability. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetFoliageQuality(int32 Level);

	/** Sets Shading quality level (0 - 4) and applies scalability. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetShadingQuality(int32 Level);

	/** Sets display gamma / brightness (1.5 - 3.0), applies live to GEngine, and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetDisplayGamma(float NewGamma);

	/** Enables or disables post-process motion blur (r.MotionBlurQuality) and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetMotionBlurEnabled(bool bEnabled);

	/** Sets horizontal camera FOV (70.0 - 110.0), saves, and notifies listeners. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetFieldOfView(float NewFOV);

	/** Applies the configured FieldOfView directly to a local PlayerController's PlayerCameraManager. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void ApplyFOVToPlayerController(APlayerController* PlayerController) const;

	/** Commits pending WindowMode, Resolution, and scalability settings via UGameUserSettings. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void ApplyDisplaySettings(bool bCheckForCommandLineOverrides = false);

	/** Confirms the active video mode / resolution so RevertDisplaySettings will not undo it. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void ConfirmDisplaySettings();

	/** Reverts unconfirmed video mode / resolution back to the last confirmed configuration. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void RevertDisplaySettings();

	/** Runs UE's hardware benchmark, applies recommended scalability settings, and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void RunHardwareBenchmarkAndApply();

	// --- Audio ---

	/** Returns the current Audio settings snapshot. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	const FScrubbyAudioSettings& GetAudioSettings() const { return AudioSettings; }

	/** Sets Master volume (0.0 - 1.0), applies SoundMix overrides, and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetMasterVolume(float NewVolume);

	/** Sets SFX volume (0.0 - 1.0), applies SoundMix overrides, and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetSFXVolume(float NewVolume);

	/** Sets Music volume (0.0 - 1.0), applies SoundMix overrides, and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetMusicVolume(float NewVolume);

	/** Sets Ambience volume (0.0 - 1.0), applies SoundMix overrides, and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetAmbienceVolume(float NewVolume);

	/** Sets incoming Voice Chat volume (0.0 - 2.0), forwards to UScrubbyVoiceChatSubsystem, and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetVoiceChatVolume(float NewVolume);

	/** Mutes or unmutes audio when the game window loses focus, applies immediately, and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetMuteWhenUnfocused(bool bMute);

	/** Optional runtime override for SoundMix and SoundClasses if not configured in Project Settings. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetAudioRoutingAssets(
		USoundMix* InMasterMix,
		USoundClass* InMasterClass,
		USoundClass* InSFXClass,
		USoundClass* InMusicClass,
		USoundClass* InAmbienceClass,
		USoundClass* InVoiceClass = nullptr);

	/** Pushes the configured MasterSoundMix and updates SoundClass volume overrides in the active world. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings", meta = (WorldContext = "WorldContextObject"))
	void ApplyAudioSettings(UObject* WorldContextObject = nullptr);

	// --- Controls & Gameplay ---

	/** Returns the current Controls & Gameplay settings snapshot. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	const FScrubbyControlsSettings& GetControlsSettings() const { return ControlsSettings; }

	/** Sets mouse/look sensitivity multiplier (0.1 - 3.0) and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetMouseSensitivity(float NewSensitivity);

	/** Sets vertical look inversion and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetInvertMouseY(bool bInvert);

	/** Sets horizontal look inversion and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetInvertMouseX(bool bInvert);

	/** Sets Sprint Hold vs Toggle preference and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetSprintMode(EScrubbyInputToggleMode NewMode);

	/** Sets Crouch Hold vs Toggle preference and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetCrouchMode(EScrubbyInputToggleMode NewMode);

	/** Sets Grab Hold vs Toggle preference and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetGrabMode(EScrubbyInputToggleMode NewMode);

	/** Sets head-bob intensity scale (0.0 - 1.0) and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetCameraBobScale(float NewScale);

	/** Enables or disables the HUD FPS counter preference and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetShowFpsCounter(bool bShow);

	/** Scales and inverts a raw look input vector according to MouseSensitivity, bInvertMouseX, and bInvertMouseY. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	FVector2D ApplyLookInputSettings(FVector2D RawLookInput) const;

	// --- Accessibility ---

	/** Returns the current Accessibility settings snapshot. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	const FScrubbyAccessibilitySettings& GetAccessibilitySettings() const { return AccessibilitySettings; }

	/** Enables or disables subtitles and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetSubtitlesEnabled(bool bEnabled);

	/** Sets subtitle font scale (0.75 - 1.5) and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetSubtitleScale(float NewScale);

	/** Sets camera shake intensity scale (0.0 - 1.0) and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetScreenShakeScale(float NewScale);

	/** Enables or disables flash/strobe reduction and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetReduceFlashes(bool bReduce);

	/** Applies color vision deficiency filtering live to the viewport and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetColorblindMode(EScrubbyColorblindMode Mode, float Severity = 1.0f);

	// --- Voice Chat & Voice Casting Facade ---

	/** Returns the active Voice Chat transmission mode (Open Mic or Push-to-Talk). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	EScrubbyVoiceInputMode GetVoiceInputMode() const;

	/** Sets Voice Chat transmission mode (Open Mic or Push-to-Talk) via UScrubbyVoiceChatSubsystem. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetVoiceInputMode(EScrubbyVoiceInputMode NewMode);

	/** Returns the Voice Chat microphone noise gate threshold (0.0 - 0.5). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	float GetVoiceNoiseGate() const;

	/** Sets the Voice Chat microphone noise gate threshold (0.0 - 0.5). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetVoiceNoiseGate(float NewThreshold);

	/** Returns true if the local microphone is self-muted for Voice Chat. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	bool IsVoiceSelfMuted() const;

	/** Mutes or unmutes the local microphone for Voice Chat. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetVoiceSelfMuted(bool bSelfMuted);

	/** Enables or disables lightweight passive mic metering for Settings mic test bars. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetMicTestMeteringEnabled(bool bEnabled);

	/** Returns live local microphone amplitude (0.0 - 1.0) for Settings mic test bars. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	float GetLocalMicAmplitude() const;

	/** Returns supported Voice Casting chant language labels ("English", "ไทย (Thai)", "日本語 (Japanese)"). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	TArray<FString> GetSupportedChantLanguageLabels() const;

	/** Returns the active Voice Casting chant language label. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	FString GetPreferredChantLanguageLabel() const;

	/** Sets the default Voice Casting chant language by display label. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetPreferredChantLanguageByLabel(const FString& DisplayLabel);

	/** Lists available OS microphone capture devices from UVoiceRecognizerSubsystem. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	TArray<FVoiceCaptureDeviceEntry> GetAvailableMicDevices() const;

	/** Selects a microphone by stable OS DeviceId (with DeviceName fallback). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	bool SetMicDeviceById(const FString& DeviceId, const FString& FallbackDeviceName = TEXT(""));

	/** Returns the active microphone display name. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	FString GetActiveMicDeviceName() const;

	/** Scans available Whisper .bin model filenames. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	TArray<FString> GetAvailableVoiceModels() const;

	/** Returns the active or overridden Whisper model filename. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	FString GetSelectedVoiceModel() const;

	/** Selects a specific Whisper model filename (or empty to follow PerformanceTier). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetSelectedVoiceModel(const FString& ModelFileName);

	/** Returns the player-friendly Voice Casting model preset (Auto, Low, Medium, High). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	EScrubbyVoiceModelQuality GetVoiceModelQuality() const;

	/** Sets the player-friendly Voice Casting model preset (Auto, Low, Medium, High) without forcing GPU off/on. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetVoiceModelQuality(EScrubbyVoiceModelQuality NewQuality);

	/** Returns true if Vulkan GPU acceleration is supported by the loaded Whisper bridge DLL. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	bool IsVoiceGpuAccelerationAvailable() const;

	/** Returns true if GPU acceleration is enabled for Voice Casting. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	bool GetUseVoiceGpuAcceleration() const;

	/** Enables or disables GPU acceleration for Voice Casting. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetUseVoiceGpuAcceleration(bool bEnable);

	/** Returns the Voice Casting hardware performance tier preset. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	EVoicePerformanceTier GetVoicePerformanceTier() const;

	/** Sets the Voice Casting hardware performance tier preset. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetVoicePerformanceTier(EVoicePerformanceTier NewTier);

	/** Returns true when Streamer / Safe Subtitle Mode is enabled. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	bool IsStreamerSafeSubtitlesEnabled() const;

	/** Enables or disables Streamer / Safe Subtitle Mode (hides teammates' custom incantations). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetStreamerSafeSubtitlesEnabled(bool bEnabled);

	/** Returns the player's persisted skill cast input mode (Voice, NoMicHold, or NoMicTyped). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	EVoiceCastInputMode GetSkillCastMode() const;

	/** Sets the player's persisted skill cast input mode (Voice, NoMicHold, or NoMicTyped). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SetSkillCastMode(EVoiceCastInputMode NewMode);

	// --- Enhanced Input Key Rebinding ---

	/** Returns true when Enhanced Input User Settings are enabled and ready for the given PlayerController. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	bool IsKeyRebindingAvailable(APlayerController* PlayerController) const;

	/** Returns all player-mappable key bindings from the active key profile. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	TArray<FScrubbyKeyBindingEntry> GetRemappableKeyBindings(APlayerController* PlayerController) const;

	/** Returns the currently bound FKey for a player-mappable MappingName and Slot (or Invalid if not found). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	FKey GetCurrentKeyForMapping(
		APlayerController* PlayerController,
		FName MappingName,
		EPlayerMappableKeySlot Slot = EPlayerMappableKeySlot::First) const;

	/** Returns a HUD-friendly localized display label for MappingName (e.g., "LMB", "Shift", "E"). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	FText GetKeyDisplayText(
		APlayerController* PlayerController,
		FName MappingName,
		EPlayerMappableKeySlot Slot = EPlayerMappableKeySlot::First,
		bool bUseShortLabels = true) const;

	/** Formats any FKey into a compact HUD label (when bUseShortLabels is true) or Unreal's full key display name. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	static FText FormatKeyDisplayText(FKey Key, bool bUseShortLabels = true);

	/** Returns any other player-mappable key bindings currently using CandidateKey. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	TArray<FScrubbyKeyBindingEntry> FindConflictingKeyBindings(
		APlayerController* PlayerController,
		FName MappingName,
		FKey CandidateKey) const;

	/** Rebinds a player-mappable key slot (auto-swapping conflicting bindings) and saves Enhanced Input user settings. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	bool RemapKeyBinding(
		APlayerController* PlayerController,
		FName MappingName,
		EPlayerMappableKeySlot Slot,
		FKey NewKey,
		FString& OutFailureReason);

	/** Resets a single mapping row back to its Input Mapping Context default. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	bool ResetKeyBindingToDefault(
		APlayerController* PlayerController,
		FName MappingName,
		EPlayerMappableKeySlot Slot);

	/** Resets all key bindings in the active profile back to their defaults. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	bool ResetAllKeyBindingsToDefault(APlayerController* PlayerController);

	// --- Persistence & Reset ---

	/** Applies display & audio settings and saves all custom settings to GameUserSettings.ini. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings", meta = (WorldContext = "WorldContextObject"))
	void ApplyAndSaveAllSettings(UObject* WorldContextObject = nullptr);

	/** Reloads all settings from GameUserSettings.ini and refreshes live state. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void ReloadSettingsFromDisk();

	/** Resets Display & Graphics settings to defaults and applies them. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void ResetDisplaySettingsToDefaults();

	/** Resets Audio settings to defaults and applies them. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings", meta = (WorldContext = "WorldContextObject"))
	void ResetAudioSettingsToDefaults(UObject* WorldContextObject = nullptr);

	/** Resets Controls settings to defaults and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void ResetControlsSettingsToDefaults();

	/** Resets Accessibility settings to defaults, applies colorblind filter, and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void ResetAccessibilitySettingsToDefaults();

	/** Resets all Display, Audio, Controls, and Accessibility settings to defaults and saves. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings", meta = (WorldContext = "WorldContextObject"))
	void ResetAllSettingsToDefaults(UObject* WorldContextObject = nullptr);

private:
	void LoadFromEngineAndIni();
	void SaveCustomSettingsToIni() const;
	void SyncFromGameUserSettings(const UGameUserSettings* EngineSettings);
	void PushToGameUserSettings(UGameUserSettings* EngineSettings) const;

	void ApplyRuntimeDisplayExtras() const;
	void ApplyUnfocusedAudioRule() const;
	void ApplyColorblindFilter() const;
	void ApplyScalabilityUpdate(bool bSaveAndBroadcast = true);
	void RecomputeOverallQualityPreset();

	void HandlePostWorldInitialization(UWorld* World, const UWorld::InitializationValues IVS);
	void HandleWorldBeginTearDown(UWorld* World);

	UWorld* ResolveTargetWorld(UObject* WorldContextObject) const;
	UScrubbyVoiceChatSubsystem* GetVoiceChatSubsystem() const;
	UVoiceRecognizerSubsystem* GetVoiceRecognizerSubsystem() const;
	UEnhancedInputLocalPlayerSubsystem* GetEnhancedInputSubsystem(APlayerController* PlayerController) const;
	UEnhancedInputUserSettings* GetEnhancedInputUserSettings(APlayerController* PlayerController) const;

	void ResolveAudioAssets(
		USoundMix*& OutMix,
		USoundClass*& OutMaster,
		USoundClass*& OutSFX,
		USoundClass*& OutMusic,
		USoundClass*& OutAmbience,
		USoundClass*& OutVoice) const;

	static EScrubbyWindowMode FromEngineWindowMode(EWindowMode::Type Mode);
	static EWindowMode::Type ToEngineWindowMode(EScrubbyWindowMode Mode);

	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();
	void HandleConsoleDump(const TArray<FString>& Args);
	void HandleConsoleReset(const TArray<FString>& Args);

	FScrubbyDisplaySettings DisplaySettings;
	FScrubbyAudioSettings AudioSettings;
	FScrubbyControlsSettings ControlsSettings;
	FScrubbyAccessibilitySettings AccessibilitySettings;

	FScrubbyDisplaySettings PreApplyDisplaySnapshot;
	bool bHasPreApplyDisplaySnapshot = false;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> OverrideMasterSoundMix = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundClass> OverrideMasterSoundClass = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundClass> OverrideSFXSoundClass = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundClass> OverrideMusicSoundClass = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundClass> OverrideAmbienceSoundClass = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundClass> OverrideVoiceSoundClass = nullptr;

	FDelegateHandle PostWorldInitHandle;
	FDelegateHandle WorldBeginTearDownHandle;
	IConsoleObject* DumpConsoleCmd = nullptr;
	IConsoleObject* ResetConsoleCmd = nullptr;
};
