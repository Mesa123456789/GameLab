// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "DSP/MultithreadedPatching.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Systems/VoiceChat/ScrubbyVoiceChatTypes.h"
#include "ScrubbyVoiceChatSubsystem.generated.h"

class APlayerController;
class APlayerState;
class IConsoleObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyVoiceSettingsChanged, const FScrubbyVoiceChatUserSettings&, NewSettings);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnScrubbyPlayerVoicePrefChanged, const FString&, TargetNetIdString, bool, bMuted, float, Volume);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyLocalMicSpeakingChanged, bool, bIsSpeaking);

/**
 * Persistent GameInstanceSubsystem managing local voice chat preferences (Open Mic vs Push-to-Talk,
 * noise gate, master volume, self-mute), per-player mute/volume persisted to GameUserSettings.ini,
 * UMG player-list queries, and local microphone amplitude metering via IOnlineVoice's audio tap
 * (zero extra OS capture streams, avoiding WASAPI conflicts with VoiceCasting).
 */
UCLASS()
class SCRUBBYBOOGAME_API UScrubbyVoiceChatSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// --- Delegates (Bindable in UMG Settings / Pause Menu / HUD) ---

	/** Fires whenever InputMode, NoiseGateThreshold, MasterVoiceVolume, or bIsSelfMuted changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceChat")
	FOnScrubbyVoiceSettingsChanged OnVoiceSettingsChanged;

	/** Fires whenever a specific remote player's local mute flag or volume multiplier changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceChat")
	FOnScrubbyPlayerVoicePrefChanged OnPlayerMuteOrVolumeChanged;

	/** Fires when the local player's microphone crosses above or falls below the active speaking gate. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceChat")
	FOnScrubbyLocalMicSpeakingChanged OnLocalMicSpeakingChanged;

	// --- Global Voice Settings (Saved to GameUserSettings.ini) ---

	/** Returns the current persisted local voice chat settings. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	const FScrubbyVoiceChatUserSettings& GetVoiceSettings() const { return UserSettings; }

	/** Sets Open Mic vs Push-to-Talk mode, applies immediately, and saves to GameUserSettings.ini. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	void SetVoiceInputMode(EScrubbyVoiceInputMode NewMode);

	/** Returns the active microphone transmission mode. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	EScrubbyVoiceInputMode GetVoiceInputMode() const { return UserSettings.InputMode; }

	/** Toggles between Open Mic and Push-to-Talk and saves to GameUserSettings.ini. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	EScrubbyVoiceInputMode ToggleVoiceInputMode();

	/** Sets the microphone noise gate threshold (0.0 - 0.5), pushes to UVOIPStatics, and saves to GameUserSettings.ini. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	void SetNoiseGateThreshold(float NewThreshold);

	/** Sets the master incoming remote voice volume multiplier (0.0 - 2.0) and saves to GameUserSettings.ini. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	void SetMasterVoiceVolume(float NewVolume);

	/** Mutes or unmutes the local player's own microphone and saves to GameUserSettings.ini. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	void SetSelfMuted(bool bNewSelfMuted);

	/** Toggles the local player's self-mute flag and returns the new muted state. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	bool ToggleSelfMute();

	/** Returns true when the local player has muted their own microphone. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	bool IsSelfMuted() const { return UserSettings.bIsSelfMuted; }

	// --- Per-Player Mute & Volume Controls (Saved to GameUserSettings.ini) ---

	/** Mutes or unmutes a specific player locally (also notifies server PlayerMuteList) and persists to INI. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	void SetPlayerMuted(APlayerState* TargetPlayerState, bool bMuted);

	/** Mutes or unmutes a player by NetIdString locally and persists to INI. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	void SetPlayerMutedByNetId(const FString& NetIdString, bool bMuted);

	/** Returns true if TargetPlayerState is muted locally by this user. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	bool IsPlayerMuted(const APlayerState* TargetPlayerState) const;

	/** Returns true if NetIdString is muted locally by this user. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	bool IsPlayerMutedByNetId(const FString& NetIdString) const;

	/** Sets a per-player incoming voice volume multiplier (0.0 - 2.0) and persists to INI. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	void SetPlayerVolume(APlayerState* TargetPlayerState, float VolumeMultiplier);

	/** Sets a per-player incoming voice volume multiplier (0.0 - 2.0) by NetIdString and persists to INI. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	void SetPlayerVolumeByNetId(const FString& NetIdString, float VolumeMultiplier);

	/** Returns the per-player incoming voice volume multiplier (defaults to 1.0). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	float GetPlayerVolume(const APlayerState* TargetPlayerState) const;

	/** Returns the per-player incoming voice volume multiplier by NetIdString (defaults to 1.0). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	float GetPlayerVolumeByNetId(const FString& NetIdString) const;

	/** Computes final incoming gain (0.0 if muted, else MasterVoiceVolume * PlayerVolume). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	float GetEffectiveVolumeForPlayer(const APlayerState* TargetPlayerState) const;

	// --- Live Metering & Player List Helpers ---

	/** Returns the smoothed local microphone amplitude (0.0 - 1.0) for HUD / Settings mic test bar. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	float GetLocalMicAmplitude() const { return SmoothedLocalMicAmplitude; }

	/** Returns true while the local microphone is currently detecting speech above gate. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	bool IsLocalMicSpeaking() const { return bLocalMicSpeaking; }

	/** Returns the stable UniqueNetId string for a PlayerState (empty if not yet replicated). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	static FString GetPlayerNetIdString(const APlayerState* PlayerState);

	/** Builds a snapshot array of all connected players in the active world for Pause/Scoreboard UMG lists. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat", meta = (WorldContext = "WorldContextObject"))
	TArray<FScrubbyVoicePlayerEntry> GetConnectedVoicePlayers(UObject* WorldContextObject) const;

	/** PIE / single-PC helper: injects a simulated local mic amplitude (0..1) for DurationSeconds. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	void Debug_SetSimulatedLocalAmplitude(float Amplitude, float DurationSeconds = 2.0f);

	/** Applies persisted local mute state for TargetPlayerState on the active local PlayerController. */
	void SyncEngineMuteForPlayer(APlayerState* TargetPlayerState) const;

private:
	struct FPerPlayerVoicePref
	{
		bool bMuted = false;
		float Volume = 1.0f;
	};

	bool HandleTicker(float DeltaTime);
	void UpdateLocalMicMeter(float DeltaTime);
	void EnsureMicrophoneTap();
	void ApplyNoiseGateToEngine() const;

	void LoadSettingsFromIni();
	void SaveSettingsToIni() const;
	void LoadPerPlayerPrefsFromIni();
	void SavePerPlayerPrefsToIni() const;

	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();
	void HandleConsoleStatus(const TArray<FString>& Args);
	void HandleConsoleSimulateAmplitude(const TArray<FString>& Args);

	static FString SanitizeNetIdForIni(const FString& RawNetId);

	FScrubbyVoiceChatUserSettings UserSettings;
	TMap<FString, FPerPlayerVoicePref> PerPlayerPrefs;

	Audio::FPatchOutputStrongPtr MicrophoneOutputPatch;
	float SmoothedLocalMicAmplitude = 0.0f;
	bool bLocalMicSpeaking = false;

	float SimulatedAmplitude = 0.0f;
	double SimulatedAmplitudeEndTime = -1.0;

	FTSTicker::FDelegateHandle TickerHandle;
	IConsoleObject* StatusConsoleCmd = nullptr;
	IConsoleObject* SimulateAmpConsoleCmd = nullptr;
};
