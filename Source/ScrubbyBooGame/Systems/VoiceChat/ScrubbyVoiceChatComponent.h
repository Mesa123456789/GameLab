// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Systems/VoiceChat/ScrubbyVoiceChatTypes.h"
#include "ScrubbyVoiceChatComponent.generated.h"

class APlayerController;
class APlayerState;
class USceneComponent;
class UScrubbyVOIPTalker;
class UScrubbyVoiceChatSubsystem;
class USoundAttenuation;
class USoundEffectSourcePresetChain;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyVoiceSpeakingStateChanged, bool, bIsSpeaking);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyVoiceAmplitudeChanged, float, SmoothedAmplitude);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyVoiceChannelChanged, EScrubbyVoiceChannel, NewChannel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyVoiceSelfMuteChanged, bool, bIsSelfMuted);

/**
 * Modular R.E.P.O.-style 3D Proximity Voice Chat component attachable to BP_PlayerFoundation (AScrubbyPlayerBase).
 *
 * - Spatialized 3D VOIP with wall occlusion (built-in fallback attenuation or Blueprint USoundAttenuation override).
 * - Live smoothed amplitude (GetVoiceAmplitude()) and speaking delegates for ABP_Player mouth/head animation.
 * - Server-authoritative 3-tier Ghost AI hearing integration via AScrubbyGhostCharacter::ReportGhostNoise.
 * - Dead/spectator global 2D channel isolation via GameplayMutePlayer without clobbering user mutes.
 * - Coexists cleanly with local Whisper VoiceCasting (no duplicate OS mic capture, suppresses duplicate Ghost noise while chanting).
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyVoiceChatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyVoiceChatComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// --- Delegates (Bindable in BP_PlayerFoundation / ABP_Player / UMG) ---

	/** Fires on Server and Clients whenever this player starts or stops speaking above threshold. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceChat")
	FOnScrubbyVoiceSpeakingStateChanged OnSpeakingStateChanged;

	/** Fires when smoothed voice amplitude changes (useful if event-driven instead of polling GetVoiceAmplitude). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceChat")
	FOnScrubbyVoiceAmplitudeChanged OnVoiceAmplitudeChanged;

	/** Fires on Server and Clients when this player's VoiceChannel changes (e.g., Alive -> DeadSpectator). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceChat")
	FOnScrubbyVoiceChannelChanged OnVoiceChannelChanged;

	/** Fires on Server and Clients when this player's replicated self-mute state changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceChat")
	FOnScrubbyVoiceSelfMuteChanged OnSelfMuteChanged;

	// --- Blueprint Runtime API ---

	/** Called by local Enhanced Input (Pressed=true, Released=false) when using Push-to-Talk mode. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceChat")
	void SetPushToTalkActive(bool bPressed);

	/** Returns true while the Push-to-Talk input key is currently held on the owning client. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	bool IsPushToTalkHeld() const { return bPushToTalkHeld; }

	/** Returns smoothed live voice amplitude (0.0 - 1.0) for ABP_Player mouth/jaw/head animation. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	float GetVoiceAmplitude() const { return SmoothedAmplitude; }

	/** Returns true when this player is currently speaking above the active indicator threshold. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	bool IsSpeaking() const { return bIsSpeaking; }

	/** Returns the active replicated voice channel (ProximityAlive, DeadSpectator, GlobalLobby). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	EScrubbyVoiceChannel GetVoiceChannel() const { return VoiceChannel; }

	/** Convenience helper returning true when VoiceChannel is DeadSpectator. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	bool IsPlayerDead() const { return VoiceChannel == EScrubbyVoiceChannel::DeadSpectator; }

	/** Returns true if this player has muted their own microphone. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	bool IsSelfMuted() const { return bIsSelfMuted; }

	/** Server-only: switches this player's voice channel and refreshes server GameplayMutePlayer rules. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|VoiceChat")
	void ServerSetVoiceChannel(EScrubbyVoiceChannel NewChannel);

	/** Server-only convenience toggle switching between ProximityAlive and DeadSpectator channels. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|VoiceChat")
	void ServerSetPlayerDead(bool bIsDead);

	/** Returns the underlying custom UVOIPTalker instance (remote players only). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceChat")
	UScrubbyVOIPTalker* GetVOIPTalker() const { return VOIPTalker; }

protected:
	// --- Spatialization & Audio Tuning (Editable in BP_PlayerFoundation) ---

	/** Skeletal mesh socket or bone name where 3D voice audio attaches (falls back to Mesh/Root if missing). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Spatialization")
	FName VoiceAttachSocketName = FName(TEXT("head"));

	/** Optional Blueprint USoundAttenuation asset. When null, a runtime 3D + wall-occlusion attenuation is built automatically. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Spatialization")
	TObjectPtr<USoundAttenuation> ProximityAttenuationSettings;

	/** Optional Source Effect Preset Chain (e.g., room reverb, radio, or compression) applied during Proximity/Lobby speech. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Spatialization")
	TObjectPtr<USoundEffectSourcePresetChain> VoiceSourceEffectChain;

	/** Optional Source Effect Preset Chain applied when a player speaks in DeadSpectator channel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Spatialization")
	TObjectPtr<USoundEffectSourcePresetChain> DeadSpectatorSourceEffectChain;

	/** Inner full-volume sphere radius (cm) used when ProximityAttenuationSettings is unassigned. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Spatialization", meta = (ClampMin = "25.0", ClampMax = "2000.0"))
	float FallbackInnerRadiusCm = 250.0f;

	/** Maximum proximity falloff distance (cm) used when ProximityAttenuationSettings is unassigned. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Spatialization", meta = (ClampMin = "200.0", ClampMax = "10000.0"))
	float FallbackFalloffDistanceCm = 2200.0f;

	/** Enables raycast wall occlusion (muffling through walls) when using fallback attenuation. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Spatialization")
	bool bEnableWallOcclusion = true;

	/** Low-pass filter cutoff frequency (Hz) applied when voice is occluded behind walls (fallback attenuation). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Spatialization", meta = (ClampMin = "200.0", ClampMax = "20000.0"))
	float FallbackOcclusionLPFFreq = 1800.0f;

	/** Volume multiplier applied when voice is occluded behind walls (fallback attenuation). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Spatialization", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FallbackOcclusionVolumeAttenuation = 0.45f;

	// --- Animation & Speaking Threshold Tuning ---

	/** Interpolation speed for smoothing GetVoiceAmplitude() for mouth/head animation. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Animation", meta = (ClampMin = "1.0", ClampMax = "60.0"))
	float AmplitudeInterpSpeed = 16.0f;

	/** Gain multiplier applied to incoming remote UVOIPTalker envelope levels so mouth motion matches local mic range. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Animation", meta = (ClampMin = "0.1", ClampMax = "10.0"))
	float RemoteAmplitudeGain = 2.5f;

	/** Minimum smoothed amplitude required to mark IsSpeaking() = true and fire OnSpeakingStateChanged. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|Animation", meta = (ClampMin = "0.005", ClampMax = "0.5"))
	float SpeakingIndicatorThreshold = 0.04f;

	// --- Ghost AI Hearing Integration ---

	/** When true, speaking loudly in ProximityAlive emits server-authoritative noise to AScrubbyGhostCharacter::ReportGhostNoise. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|GhostAI")
	bool bEnableGhostHearing = true;

	/** When true, suppresses duplicate VoiceChat Ghost-noise pings while UVoiceCastingComponent is actively chanting. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|GhostAI")
	bool bSuppressGhostNoiseDuringVoiceCasting = true;

	/** Minimum interval (seconds) between Ghost AI voice noise reports per talking player. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|GhostAI", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float GhostNoiseReportInterval = 0.4f;

	/** Amplitudes below this value are treated as quiet whispers that do not alert ghosts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|GhostAI", meta = (ClampMin = "0.01", ClampMax = "0.9"))
	float GhostWhisperSafeThreshold = 0.15f;

	/** Amplitudes at or above this value map to Ghost Sprint loudness (>= 0.80); below maps to Ghost Investigate. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|GhostAI", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float GhostSprintAmplitudeThreshold = 0.65f;

	/** Minimum Ghost noise loudness emitted at GhostWhisperSafeThreshold (Ghost MinHearingLoudness default is 0.10). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|GhostAI", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float GhostInvestigateMinLoudness = 0.25f;

	/** Maximum Ghost noise loudness emitted just below GhostSprintAmplitudeThreshold. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|GhostAI", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float GhostInvestigateMaxLoudness = 0.65f;

	/** Minimum Ghost noise loudness emitted when yelling (>= GhostSprintAmplitudeThreshold; Ghost sprint default is 0.80). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|GhostAI", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float GhostSprintMinLoudness = 0.85f;

	/** Maximum Ghost noise loudness emitted at 1.0 voice amplitude. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|GhostAI", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float GhostSprintMaxLoudness = 1.50f;

	/** Optional max hearing range override (cm) passed to ReportGhostNoise (0 = use each ghost's HearingRange). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat|GhostAI", meta = (ClampMin = "0.0", ClampMax = "10000.0"))
	float GhostNoiseMaxRange = 0.0f;

	// --- Replicated State ---

	/** Replicated voice routing channel for this player. */
	UPROPERTY(ReplicatedUsing = OnRep_VoiceChannel, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	EScrubbyVoiceChannel VoiceChannel = EScrubbyVoiceChannel::ProximityAlive;

	/** Replicated self-mute flag so teammates & UMG see when a player muted their mic. */
	UPROPERTY(ReplicatedUsing = OnRep_IsSelfMuted, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	bool bIsSelfMuted = false;

	// --- Blueprint Cosmetic / Debug Hooks ---

	/** Cosmetic Blueprint hook fired when speaking starts or stops (e.g., mic icon, radio glow). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|VoiceChat")
	void BP_OnSpeakingStateChanged(bool bNewIsSpeaking);

	/** Cosmetic Blueprint hook fired when VoiceChannel changes (e.g., apply spectator HUD tint). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|VoiceChat")
	void BP_OnVoiceChannelChanged(EScrubbyVoiceChannel NewChannel);

	/** Server-side Blueprint hook fired whenever this player's voice alerts Ghost AI hearing. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|VoiceChat")
	void BP_OnGhostHeardVoice(float Loudness, bool bTriggeredSprint);

	UFUNCTION()
	void OnRep_VoiceChannel();

	UFUNCTION()
	void OnRep_IsSelfMuted();

	UFUNCTION(Server, Reliable)
	void Server_SetSelfMuted(bool bNewMuted);

	UFUNCTION(Server, Unreliable, WithValidation)
	void Server_ReportVoiceLoudness(float NormalizedAmplitude);

private:
	UFUNCTION()
	void HandleSubsystemSettingsChanged(const FScrubbyVoiceChatUserSettings& NewSettings);

	UFUNCTION()
	void HandleSubsystemPlayerPrefChanged(const FString& TargetNetIdString, bool bMuted, float Volume);

	void CreateVoiceAttachAnchor();
	void TrySetupTalkerAndChannel();
	void RefreshLocalVoiceTransmission(bool bForceApply = false);
	void ApplyRemoteTalkerAudioSettingsAndVolume();
	USoundAttenuation* GetOrCreateFallbackAttenuation();
	void UpdateAmplitudeAndSpeaking(float DeltaTime);
	void UpdateLocalGhostNoiseReporting();
	bool IsVoiceCastingActivelyChanting() const;
	UScrubbyVoiceChatSubsystem* GetVoiceChatSubsystem() const;
	APlayerController* GetLocalOwningController() const;

	static void RefreshAllServerChannelMuteRules(UWorld* World);

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> VoiceAttachAnchor;

	UPROPERTY(Transient)
	TObjectPtr<UScrubbyVOIPTalker> VOIPTalker;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> FallbackAttenuationSettings;

	TWeakObjectPtr<APlayerState> RegisteredPlayerState;
	bool bServerChannelInitDone = false;
	bool bPushToTalkHeld = false;
	bool bLastTransmittingState = false;
	bool bHasAppliedInitialTransmission = false;
	bool bIsSpeaking = false;
	float SmoothedAmplitude = 0.0f;
	float LastBroadcastAmplitude = -1.0f;

	double LastClientLoudnessSendTime = -10.0;
	double LastServerGhostNoiseTime = -10.0;
};
