// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "Systems/VoiceCasting/Audio/VoiceAudioCapture.h"
#include "Systems/VoiceCasting/Audio/VoiceVAD.h"
#include "Systems/VoiceCasting/Matching/ChantFuzzyTracker.h"
#include "Systems/VoiceCasting/Recognition/VoiceRecognizerBackend.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include "VoiceRecognizerSubsystem.generated.h"

class IConsoleObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVoiceTranscriptReceived, const FVoiceTranscriptPacket&, Packet);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnVoiceBackendStatusChanged, EVoiceBackendState, NewState, const FString&, StatusMessage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVoiceVADStateChanged, EVoiceVADState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnVoiceInputDeviceChanged, int32, DeviceIndex, const FString&, DeviceName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVoiceStreamerSafeModeChanged, bool, bEnabled);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVoicePreferredLanguageChanged, FName, NewLanguageCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVoiceCastInputModeChanged, EVoiceCastInputMode, NewInputMode);

/**
 * Persistent GameInstance-scoped speech recognition service owning microphone capture,
 * Voice Activity Detection (VAD), and the off-game-thread Whisper backend.
 * Keeps model weights resident across ServerTravel and Pawn respawns.
 */
UCLASS()
class SCRUBBYBOOGAME_API UVoiceRecognizerSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	UVoiceRecognizerSubsystem();
	virtual ~UVoiceRecognizerSubsystem() override;

	// ~ USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// ~ FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual bool IsTickable() const override;
	virtual bool IsTickableInEditor() const override { return false; }

	/** Fires on the Game Thread whenever a partial or final transcript packet arrives. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceTranscriptReceived OnTranscriptReceived;

	/** Fires on the Game Thread when the recognizer backend changes state (Initializing, Ready, NotAvailable, Error). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceBackendStatusChanged OnBackendStatusChanged;

	/** Fires on the Game Thread whenever VAD transitions between Silence, Speech, and Hangover. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceVADStateChanged OnVADStateChanged;

	/** Fires on the Game Thread when the active microphone capture device changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceInputDeviceChanged OnInputDeviceChanged;

	/** Fires on the Game Thread when Streamer / Safe Subtitle Mode is toggled. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceStreamerSafeModeChanged OnStreamerSafeModeChanged;

	/** Fires on the Game Thread whenever the player's persisted default chant language changes ("en", "th", "ja"). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoicePreferredLanguageChanged OnPreferredLanguageChanged;

	/** Fires on the Game Thread whenever the player's persisted skill cast input mode changes (Voice, NoMicHold, NoMicTyped). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceCastInputModeChanged OnPreferredCastInputModeChanged;

	/** Initializes or reloads the local Whisper backend asynchronously (e.g. "small-q5_1" or full path). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void InitializeBackend(const FString& ModelFileNameOrPath = TEXT("ggml-small-q5_1.bin"));

	/** Sets the hardware performance tier (Auto, HighQualityGPU, BalancedCPU, FastCPU), persists to INI, and reloads backend. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetPerformanceTier(EVoicePerformanceTier NewTier);

	/** Returns the active performance tier preset. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	EVoicePerformanceTier GetPerformanceTier() const { return ActivePerformanceTier; }

	/** Returns true if the loaded Whisper bridge DLL supports Vulkan GPU acceleration. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool IsGpuAccelerationAvailable() const;

	/** Scans Content/ScrubbyBoo/VoiceCasting/Models/ and returns available .bin model filenames for a Settings dropdown. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	TArray<FString> GetAvailableVoiceModels() const;

	/** Selects a specific Whisper model filename (e.g. "ggml-base-q5_1.bin", or empty to follow PerformanceTier), persists to INI, and reloads. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetSelectedVoiceModel(const FString& ModelFileName);

	/** Returns the active or overridden Whisper model filename (e.g. "ggml-base-q5_1.bin"). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FString GetSelectedVoiceModel() const;

	/** Returns the saved manual model override filename (empty when Auto/PerformanceTier decides). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FString GetSelectedVoiceModelOverride() const { return SavedSelectedModelOverride; }

	/** Enables or disables Vulkan GPU acceleration override, persists to INI, and reloads backend (falls back to CPU if unsupported). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetUseGpuAcceleration(bool bEnable);

	/** Returns true if GPU acceleration is currently enabled and supported by the loaded bridge DLL. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool GetUseGpuAcceleration() const;

	/** Enables or disables Streamer / Safe Subtitle Mode (hides teammates' custom incantations in UI, persisted to GameUserSettings.ini). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetStreamerSafeSubtitlesEnabled(bool bEnabled);

	/** Returns true when Streamer / Safe Subtitle Mode is enabled locally. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool IsStreamerSafeSubtitlesEnabled() const { return bStreamerSafeSubtitles; }

	/** Lists available OS microphone capture devices. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	TArray<FVoiceCaptureDeviceEntry> GetAvailableInputDevices();

	/** Selects which input device index (-1 = OS default) will be used, persists preference, and hot-switches if listening. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetInputDeviceIndex(int32 DeviceIndex);

	/** Selects a microphone by stable OS DeviceId (with DeviceName fallback), persists preference, and hot-switches if listening. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool SetInputDeviceById(const FString& DeviceId, const FString& FallbackDeviceName = TEXT(""));

	/** Returns the currently selected input device index (-1 for OS default). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	int32 GetSelectedInputDeviceIndex() const { return SelectedInputDeviceIndex; }

	/** Returns the display name of the active or selected microphone input device. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FString GetActiveInputDeviceName() const;

	/** Returns the persisted OS DeviceId for the player's preferred microphone (empty when using OS default). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FString GetSavedInputDeviceId() const { return SavedInputDeviceId; }

	/** Updates VAD sensitivity and timing thresholds. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void ConfigureVAD(const FVoiceVADConfig& NewConfig);

	/** Starts microphone capture and a recognition session with explicit language pinning. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool StartListening(
		const FString& LanguageCode = TEXT("en"),
		const FString& InitialPrompt = TEXT(""),
		EVoiceActivationMode ActivationMode = EVoiceActivationMode::PushToChant);

	/** Stops listening; when bFlushFinal is true, dispatches any captured speech with bIsFinal = true. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void StopListening(bool bFlushFinal = true);

	/** Immediately cancels the active listening session and discards pending inference. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void CancelListening();

	/** Updates the prompt hint for the next or active session. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetSessionPromptHint(const FString& InitialPrompt);

	/** Enables or disables viewport-focus gating for microphone capture (recommended in multi-window PIE). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetCaptureOnlyWhenViewportFocused(bool bEnable);

	/** Shows or hides the real-time on-screen VoiceCasting debug overlay. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetDebugOverlayEnabled(bool bEnabled);

	/** Enables or disables lightweight mic level metering on the warm capture stream (for Settings UI mic test bar). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetMicTestMeteringEnabled(bool bEnabled);

	/** Returns true if the subsystem is actively capturing microphone audio. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool IsListening() const { return bIsListening; }

	/** Returns true if the recognizer backend is loaded and ready. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool IsBackendReady() const;

	/** Returns current VAD state. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceVADState GetCurrentVADState() const { return LastBroadcastVADState; }

	/** Returns normalized 0..1 microphone input level for HUD meters. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	float GetCurrentMicLevelNormalized() const;

	/** Returns instantaneous microphone RMS level in dBFS. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	float GetCurrentMicDb() const;

	/** Returns duration in seconds of active speech accumulated by VAD for the current utterance. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	float GetActiveUtteranceDurationSeconds() const { return VAD.GetUtteranceDurationSeconds(); }

	/** Returns a snapshot of backend state, model name, and latency/RTF metrics. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FVoiceBackendMetrics GetBackendMetrics() const;

	/** Returns the most recent non-empty transcript received during this session. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	const FVoiceTranscriptPacket& GetLastTranscript() const { return LastTranscript; }

	/** Debug/PIE helper: primes an incantation target for live fuzzy matching in the overlay. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void Debug_StartTestChant(const FString& LanguageCode, const FString& Incantation, const FString& OptionalReadingHint = TEXT(""));

	/** Debug/PIE helper: injects a mock transcript straight into the active test fuzzy tracker (useful without a mic or in 2-window PIE). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void Debug_InjectMockTranscript(const FString& MockText, bool bIsFinal = false);

	/** Persists a player-authored custom incantation across respawns, ServerTravel, and game restarts (GameUserSettings.ini). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SaveCustomIncantationEntry(const FVoiceCustomIncantationEntry& Entry);

	/** Returns all locally persisted custom incantation entries for auto-syncing on Pawn BeginPlay. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	const TArray<FVoiceCustomIncantationEntry>& GetSavedCustomIncantations() const { return SavedCustomIncantations; }

	/** Clears all locally persisted custom incantations from GameUserSettings.ini. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void ClearSavedCustomIncantations();

	/** Persists equipped skill SpellIds and active slot index across Lobby -> Match ServerTravel and restarts. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SaveEquippedSpells(const TArray<FName>& SpellIds, int32 ActiveSlotIndex);

	/** Returns locally persisted equipped skill SpellIds (empty if never saved yet). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	const TArray<FName>& GetSavedEquippedSpells() const { return SavedEquippedSpellIds; }

	/** Returns locally persisted active skill slot index. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	int32 GetSavedActiveSpellSlotIndex() const { return SavedActiveSpellSlotIndex; }

	/** Returns the display labels for supported voice casting languages ("English", "ไทย (Thai)", "日本語 (Japanese)"). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	static TArray<FString> GetSupportedLanguageLabels();

	/** Converts a display label or language string into its canonical ISO-639-1 code ("en", "th", "ja"). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	static FName LanguageLabelToCode(const FString& DisplayLabel);

	/** Converts an ISO-639-1 language code ("en", "th", "ja") into its UI display label. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	static FString LanguageCodeToLabel(FName LanguageCode);

	/** Sets the player's default voice language ("en", "th", "ja"), persists to GameUserSettings.ini, and notifies listeners. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetPreferredLanguageCode(FName LanguageCode);

	/** Sets the player's default voice language from a ComboBoxString display label ("English", "ไทย (Thai)", "日本語 (Japanese)"). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetPreferredLanguageByLabel(const FString& DisplayLabel);

	/** Returns the player's active default ISO-639-1 language code ("en", "th", or "ja"). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FName GetPreferredLanguageCode() const { return PreferredLanguageCode; }

	/** Returns the player's active default language UI display label for ComboBoxString selection. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FString GetPreferredLanguageLabel() const;

	/** Sets the player's persisted skill cast input mode (Voice, NoMicHold, NoMicTyped) and saves to GameUserSettings.ini. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetPreferredCastInputMode(EVoiceCastInputMode NewMode);

	/** Returns the player's persisted skill cast input mode (Voice, NoMicHold, or NoMicTyped). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceCastInputMode GetPreferredCastInputMode() const { return PreferredCastInputMode; }

private:
	void HandleBackendTranscript(const FVoiceTranscriptPacket& Packet);
	void HandleBackendStatus(EVoiceBackendState NewState, const FString& StatusMessage);
	IVoiceRecognizerBackend* GetActiveBackend() const;
	void DispatchWindow(bool bIsFinal);
	void CompleteStopListening(bool bFlushFinal);
	static void NormalizeAndPadAudioForWhisper(TArray<float>& InOutPcm16k);
	bool IsGameViewportFocused() const;
	void DrawDebugOverlay();

	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();
	static UVoiceRecognizerSubsystem* ResolveActiveConsoleTarget();

	void LoadSavedInputDevicePreference();
	void SaveInputDevicePreference(const FString& DeviceId, const FString& DeviceName);
	int32 ResolveDeviceIndexByIdOrName(const FString& DeviceId, const FString& FallbackName, FString& OutResolvedId, FString& OutResolvedName);
	bool ApplyInputDeviceSelection(int32 DeviceIndex, const FString& DeviceId, const FString& DeviceName, bool bPersistPreference);

	void LoadSavedPerformanceTier();
	void SavePerformanceTier(EVoicePerformanceTier Tier);
	void ResolveTierSettings(EVoicePerformanceTier Tier, FString& OutModelFile, bool& OutUseGpu) const;
	void LoadSavedModelAndGpuOverrides();
	void SaveModelAndGpuOverrides();
	void ResolveEffectiveBackendSettings(FString& OutModelFile, bool& OutUseGpu) const;

	void LoadStreamerSafeMode();
	void SaveStreamerSafeMode();

	void LoadSavedCustomIncantations();
	void PersistCustomIncantations();
	void LoadSavedEquippedSpells();
	void LoadSavedPreferredLanguage();
	void SavePreferredLanguage();
	void LoadSavedCastInputMode();
	void SaveCastInputMode();

	TUniquePtr<IVoiceRecognizerBackend> LocalBackend;
	FVoiceAudioCapture AudioCapture;
	FVoiceVAD VAD;
	FVoiceVADConfig ActiveVADConfig;
	FVoiceSessionParams ActiveSession;

	TArray<float> DrainScratchBuffer;
	TArray<float> WindowScratchBuffer;

	bool bIsSubsystemInitialized = false;
	bool bIsListening = false;
	bool bPendingReleaseTailFlush = false;
	bool bDebugOverlayEnabled = false;
	bool bMicTestMeteringEnabled = false;
	bool bCaptureOnlyWhenViewportFocused = true;
	bool bStreamerSafeSubtitles = false;

	EVoicePerformanceTier ActivePerformanceTier = EVoicePerformanceTier::Auto;
	FString SavedSelectedModelOverride;
	int32 SavedUseGpuOverride = INDEX_NONE;
	int32 SelectedInputDeviceIndex = INDEX_NONE;
	FString SavedInputDeviceId;
	FString SavedInputDeviceName;
	TArray<FVoiceCustomIncantationEntry> SavedCustomIncantations;
	TArray<FName> SavedEquippedSpellIds;
	int32 SavedActiveSpellSlotIndex = 0;
	FName PreferredLanguageCode = FName(TEXT("en"));
	EVoiceCastInputMode PreferredCastInputMode = EVoiceCastInputMode::Voice;
	int32 NextSessionId = 1;
	int32 NextSequenceNumber = 1;
	float InferenceStepAccumulator = 0.0f;
	float ActiveChantElapsedSeconds = 0.0f;
	float ReleaseTailRemainingSeconds = 0.0f;
	static constexpr float PushToChantReleaseTailSeconds = 0.20f;
	bool bDispatchedAnySinceSpeechOnset = false;
	bool bDispatchedHangoverPartial = false;

	EVoiceVADState LastBroadcastVADState = EVoiceVADState::Silence;
	FVoiceTranscriptPacket LastTranscript;
	FString LastStatusMessage;

	FChantFuzzyTracker ActiveTestTracker;
	bool bHasActiveTestChant = false;
	FString ActiveTestChantRaw;

	TArray<IConsoleObject*> RegisteredConsoleCommands;
	static TArray<TWeakObjectPtr<UVoiceRecognizerSubsystem>> LiveInstances;
};
