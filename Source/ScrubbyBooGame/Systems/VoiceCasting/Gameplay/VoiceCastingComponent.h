// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Systems/VoiceCasting/Matching/ChantFuzzyTracker.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include "VoiceCastingComponent.generated.h"

class AScrubbyPlayerBase;
class UVoiceChantRulesDataAsset;
class UVoiceRecognizerSubsystem;
class UVoiceSpellDefinitionDataAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnVoiceChantStartedDelegate, FName, SpellId, const TArray<FString>&, DisplayTokens, FName, LanguageCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnVoicePartialTranscriptUpdatedDelegate, const FString&, RawTranscript, const FString&, NormalizedTranscript);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnVoiceWordMatchedDelegate, int32, TokenIndex, const FString&, TokenText, float, Similarity, float, CurrentSpellPower);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnVoiceWordFailedDelegate, int32, TokenIndex, const FString&, ExpectedToken, const FString&, SpokenSnippet, int32, TotalFailures);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnVoiceChantCompletedDelegate, FName, SpellId, bool, bSucceeded, float, FinalSpellPower, float, AccuracyRatio);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVoiceChantPhaseChangedDelegate, EVoiceChantPhase, NewPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVoiceRemoteChantStateUpdatedDelegate, const FVoiceChantReplicatedState&, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnVoiceCustomIncantationsUpdatedDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnVoiceCosmeticWordFeedbackDelegate, int32, TokenIndex, bool, bMatched, float, ChargeAlpha);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnVoiceCosmeticChantResolutionDelegate, bool, bSucceeded, float, FinalSpellPower, FVector, Origin, FVector, Direction);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnVoiceCalibrationCompletedDelegate, FName, SpellId, bool, bSuccess, const FString&, OriginalText, const FString&, CapturedReadingAlias);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVoiceChantFeedbackChangedDelegate, EVoiceChantFeedbackReason, FeedbackReason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FOnVoiceChantLineChangedDelegate, int32, CurrentLineIndex, int32, TotalLines, const FString&, CurrentLineText, const FString&, NextLineText, int32, CurrentTier);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnVoiceChantDialogueLinesUpdatedDelegate, const TArray<FVoiceChantDialogueLine>&, DialogueLines, int32, ActiveLineIndex, int32, CurrentTier);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnVoiceActiveLineTokensUpdatedDelegate, int32, CurrentLineIndex, const TArray<FVoiceChantToken>&, ActiveLineTokens);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnVoiceLiveSpeechActivityDelegate, float, MicLevelNormalized, bool, bIsSpeaking, float, EstimatedLineSpeechAlpha);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnVoiceEquippedSpellsChangedDelegate, const TArray<FName>&, EquippedSpellIds, int32, ActiveSlotIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnVoiceActiveSpellChangedDelegate, int32, ActiveSlotIndex, FName, ActiveSpellId, UVoiceSpellDefinitionDataAsset*, SpellDefinition);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCustomIncantationRejected, FName, SpellId, const FText&, ErrorReason);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnVoiceServerChantResolvedNative, FName /*SpellId*/, bool /*bSucceeded*/);

/**
 * Modular, server-authoritative multiplayer voice-spellcasting component.
 * Attach to BP_PlayerFoundation (AScrubbyPlayerBase) without modifying shared Core/Player files.
 *
 * - Owning Client: runs mic capture, local Whisper recognition, instant fuzzy token tracking, and No-Mic fallbacks.
 * - Server: validates chant timing/steps, recomputes FinalSpellPower, spawns replicated spells,
 *   interrupts on player ragdoll, and reports loudness to Ghost AI hearing.
 * - Remote Clients: receive replicated chant state + unreliable one-shot cosmetic feedback.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UVoiceCastingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVoiceCastingComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Fires on owning client when a chant starts (passes tokenized chips for UMG). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceChantStartedDelegate OnChantStarted;

	/** Fires on owning client as live partial or final ASR text arrives. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoicePartialTranscriptUpdatedDelegate OnPartialTranscriptUpdated;

	/** Fires on owning client when an incantation word matches above threshold. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceWordMatchedDelegate OnWordMatched;

	/** Fires on owning client when an incantation word is skipped or fails. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceWordFailedDelegate OnWordFailed;

	/** Fires on owning client (and listen-server host owner) when the chant finishes or fizzles. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceChantCompletedDelegate OnChantCompleted;

	/** Fires on Server and all Clients whenever ReplicatedChantState.Phase changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceChantPhaseChangedDelegate OnChantPhaseChanged;

	/** Fires on Server and all Clients whenever ReplicatedChantState updates (for floating teammate runes/subtitles). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceRemoteChantStateUpdatedDelegate OnRemoteChantStateUpdated;

	/** Fires on Server and all Clients when player-authored custom incantations replicate. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceCustomIncantationsUpdatedDelegate OnCustomIncantationsUpdated;

	/** Fires on Server and all Clients for one-shot word match/fail VFX & SFX. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceCosmeticWordFeedbackDelegate OnCosmeticWordFeedback;

	/** Fires on Server and all Clients for one-shot cast burst or fizzle smoke VFX & SFX. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceCosmeticChantResolutionDelegate OnCosmeticChantResolution;

	/** Fires on owning client when 1-take Spellbook calibration captures a phonetic alias for an invented/bilingual spell. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceCalibrationCompletedDelegate OnCalibrationCompleted;

	/** Fires on owning client when voice casting emits a UX cue (Detected, Casting, Hoarse, TooLateToInterrupt). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceChantFeedbackChangedDelegate OnVoiceFeedbackChanged;

	/** Fires on owning client whenever the active teleprompter line or matched Push tier advances. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceChantLineChangedDelegate OnChantLineChanged;

	/** Fires on owning client with all dialogue lines (tagged Completed/Active/Upcoming) when chanting starts, switches line, or ends. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceChantDialogueLinesUpdatedDelegate OnChantDialogueLinesUpdated;

	/** Fires on owning client whenever the active teleprompter line or any word state on that line changes (Pending/InProgress/Correct/Wrong). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceActiveLineTokensUpdatedDelegate OnActiveLineTokensUpdated;

	/** Fires at ~20 Hz on the owning client while chanting (Layer 1 instant mic/VAD feedback for glowing runes, HUD pulse, and casting hum). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceLiveSpeechActivityDelegate OnLiveChantSpeechActivity;

	/** Fires on Server and Clients whenever the player's equipped skill loadout changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceEquippedSpellsChangedDelegate OnEquippedSpellsChanged;

	/** Fires on Server and Clients whenever the currently selected active skill slot changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnVoiceActiveSpellChangedDelegate OnActiveSpellChanged;

	/** Fires on owning client when a custom incantation fails minimum-length or anti-spam validation. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|VoiceCasting")
	FOnCustomIncantationRejected OnCustomIncantationRejected;

	/** Native server-only notification fired after a chant resolves (before Cleanup), used by held-item rituals. */
	FOnVoiceServerChantResolvedNative OnServerChantResolved;

	/** Registers an item-provided temporary spell definition (not shown in combat SpellLibrary/slots). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void RegisterAuxiliarySpellDefinition(UVoiceSpellDefinitionDataAsset* SpellDef);

	/** Server-only interruption cancelling an active chant as fizzled (auto-stops the client's mic via replication). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|VoiceCasting")
	void ServerInterruptActiveChant();

	/** Convenience cast entry: begins chanting whichever skill is currently selected in ActiveEquippedSlotIndex. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool BeginActiveSpellChant(FName LanguageCodeOverride = NAME_None);

	/** Returns all spell definitions configured in SpellLibrary for Skill Management UI lists. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	TArray<UVoiceSpellDefinitionDataAsset*> GetAllAvailableSpells() const;

	/** Maximum number of skills a player can equip simultaneously (1 = single skill, >1 = scroll-wheel cycling). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	int32 GetMaxEquippedSkills() const { return MaxEquippedSkills; }

	/** Returns the ordered array of currently equipped skill SpellIds. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	const TArray<FName>& GetEquippedSpellIds() const { return EquippedSpellIds; }

	/** Returns the zero-based active slot index within EquippedSpellIds. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	int32 GetActiveEquippedSlotIndex() const { return ActiveEquippedSlotIndex; }

	/** Returns the SpellId of the currently active equipped skill (or NAME_None if empty). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FName GetActiveEquippedSpellId() const;

	/** Returns the DataAsset of the currently active equipped skill (or nullptr if empty). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	UVoiceSpellDefinitionDataAsset* GetActiveEquippedSpellDefinition() const;

	/** Returns true if SpellId is currently equipped in any slot. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool IsSpellEquipped(FName SpellId) const;

	/** Returns the slot index containing SpellId, or -1 if not equipped. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	int32 GetEquippedSlotIndexForSpell(FName SpellId) const;

	/** Equips SpellId into TargetSlotIndex (or appends/replaces active slot when -1), persists locally, and syncs to server. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool EquipSpell(FName SpellId, int32 TargetSlotIndex = -1);

	/** Unequips SpellId from the player's equipped slots, persists locally, and syncs to server. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool UnequipSpell(FName SpellId);

	/** Selects an equipped slot index directly (used by hotkeys or UI clicks). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool SelectEquippedSpellSlot(int32 SlotIndex);

	/** Cycles forward (+1) or backward (-1) through EquippedSpellIds (for Mouse Wheel up/down skill switching). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool CycleEquippedSpell(int32 Direction = 1);

	/** Begins chanting SpellId on the locally controlled client (uses active language or DefaultLanguageCode). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool BeginChant(FName SpellId, FName LanguageCodeOverride = NAME_None);

	/** Ends Push-to-Chant capture; if bFlushFinal is true, processes final Whisper flush before resolving. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void EndChant(bool bFlushFinal = true);

	/** Immediately cancels the active chant and notifies the server. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void CancelChant();

	/** Starts a No-Mic Hold-to-Cast channel for SpellId (base spell power only, emits normal Ghost AI noise floor). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool BeginNoMicHoldCast(FName SpellId, FName LanguageCodeOverride = NAME_None);

	/** Ends a No-Mic Hold-to-Cast channel; completes if held to target duration, otherwise cancels cleanly. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void EndNoMicHoldCast();

	/** Returns normalized 0..1 channel progress while a No-Mic Hold-to-Cast session is active. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	float GetNoMicHoldProgress() const;

	/** Starts a No-Mic Typed Chant session for SpellId (uses full word-length power scaling and normal Ghost noise floor). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool BeginNoMicTypedChant(FName SpellId, FName LanguageCodeOverride = NAME_None);

	/** Feeds typed text into an active No-Mic Typed Chant session and resolves when complete or final. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SubmitTypedChantText(const FString& TypedText, bool bIsFinal = true);

	/** Convenience 1-step No-Mic Typed Chant cast: starts and submits TypedText immediately with full power scaling. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool CastTypedChantImmediate(FName SpellId, const FString& TypedText, FName LanguageCodeOverride = NAME_None);

	/** Registers or updates a player-authored custom incantation for SpellId (validated and replicated by Server). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetCustomIncantation(const FVoiceCustomIncantationEntry& Entry);

	/** Convenience Spellbook setter taking an array of individual chant lines (joined cleanly with newlines). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SetCustomIncantationLines(FName SpellId, const TArray<FString>& Lines, FName LanguageCodeOverride = NAME_None, const FString& ReadingHint = TEXT(""));

	/**
	 * Starts optional 1-take Spellbook voice calibration so invented words ("Zaherhavak") or bilingual
	 * spells ("อัคคี Fireball") capture Whisper's heard phonetic alias into ReadingHint.
	 */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	bool BeginCalibrateCustomIncantation(FName SpellId, const FString& CustomText, FName LanguageCodeOverride = NAME_None);

	/** Finishes 1-take calibration and optionally saves CustomText + captured ReadingHint to the server. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void EndCalibrateCustomIncantation(bool bSaveToServer = true);

	/** Cancels an active 1-take calibration without saving. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void CancelCalibration();

	/** Pushes locally persisted custom incantations (from UVoiceRecognizerSubsystem) to the server. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void SyncSavedCustomIncantationsToServer();

	/** Returns true while 1-take Spellbook calibration is recording. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool IsCalibrating() const { return bIsCalibrating; }

	/** PIE multiplayer helper: injects a transcript on the owning client without needing a physical mic. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void Debug_InjectTranscript(const FString& MockTranscript, bool bIsFinal = false);

	/** Resolves the effective incantation text and optional phonetic reading for SpellId & LanguageCode. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool GetEffectiveIncantation(FName SpellId, FName LanguageCode, FString& OutText, FString& OutReadingHint) const;

	/**
	 * Returns safe incantation text for SpellId UI. When Streamer Safe Subtitles Mode is enabled locally,
	 * teammates' custom incantations are replaced with the spell's default preset text.
	 */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FString GetDisplayIncantationForUI(FName SpellId, FName LanguageCodeOverride = NAME_None) const;

	/**
	 * Returns replicated chant subtitle text safe for HUD display. When Streamer Safe Subtitles Mode is enabled locally,
	 * teammates' custom incantations are replaced with the spell's default preset text.
	 */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FString GetReplicatedChantDisplayText() const;

	/** Finds the UVoiceSpellDefinitionDataAsset matching SpellId in SpellLibrary. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	UVoiceSpellDefinitionDataAsset* FindSpellDefinition(FName SpellId) const;

	/** Returns the effective rules DataAsset for SpellId (Spell->RulesOverride or DefaultChantRules). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	const UVoiceChantRulesDataAsset* GetEffectiveRules(FName SpellId) const;

	/** Returns the replicated chant snapshot (safe to read on Server, Owning Client, and Remote Proxies). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	const FVoiceChantReplicatedState& GetReplicatedChantState() const { return ReplicatedChantState; }

	/** Returns remaining cooldown seconds on the owning client or server. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	float GetRemainingCooldownSeconds() const;

	/** Returns true while the player's voice is hoarse right after casting (GDD: 2-3s). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool IsHoarse() const;

	/** Returns remaining hoarse seconds on owning client or server. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	float GetRemainingHoarseSeconds() const;

	/** Returns true while actively chanting or casting (used to lock scrubbing). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool IsActivelyChanting() const;

	/** Returns the latest raw transcript heard during the active or most recent chant (for HUD/Spellbook testing). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FString GetLastHeardTranscript() const { return LastLocalTranscriptText; }

	/** Estimates syllable count for EN/TH/JA text to scale Push Spell range (2-4=2m, 5-8=3m, 9-19=5m, 20+=8m). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	static int32 EstimateSyllableCount(const FString& Text, FName LanguageCode = NAME_None);

	/** Validates a custom incantation against minimum-character and anti-spam rules and predicts its chant-length power/tier. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FVoiceIncantationValidationResult ValidateCustomIncantation(
		FName SpellId,
		const FString& CustomText,
		FName LanguageCodeOverride = NAME_None,
		const FString& ReadingHint = TEXT("")) const;

	/** Computes spell power multiplier from validated unique-token syllables (clamped to [MinPower, MaxPower]). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	static float ComputeSpellPowerFromSyllables(int32 ValidatedSyllables, float BasePower = 1.0f, float MinPower = 0.25f, float MaxPower = 3.0f);

	/** Computes Push/Spell power tier index from validated syllable count (1=Short 2-4, 2=Medium 5-8, 3=Long 9-19, 4=Grand Aria 20+). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	static int32 ComputePowerTierFromSyllables(int32 ValidatedSyllables);

	/** Splits a multi-line incantation into clean trimmed lines (for Spellbook & teleprompter UI). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	static TArray<FString> SplitIncantationIntoLines(const FString& IncantationText);

	/** Joins an array of Spellbook UI lines into a single multi-line incantation string. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	static FString JoinIncantationLines(const TArray<FString>& Lines);

	/** Returns the player's (or default) incantation for SpellId split line-by-line for Spellbook UI editing. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	TArray<FString> GetIncantationLinesForUI(FName SpellId, FName LanguageCodeOverride = NAME_None) const;

	/** Returns the currently active teleprompter line index, total lines, current line text, and next line preview. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	void GetActiveChantLineInfo(int32& OutCurrentLineIndex, int32& OutTotalLines, FString& OutCurrentLineText, FString& OutNextLineText) const;

	/** Returns the live word tokens (with Pending/InProgress/Correct/Wrong state) for the currently displayed teleprompter line. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	TArray<FVoiceChantToken> GetActiveLineTokens() const;

	/** Returns the default teleprompter UI color for a token state (White=Pending, Yellow=InProgress, Green=Correct, Red=Wrong). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	static FLinearColor GetTokenStateColor(EVoiceTokenState State);

	/** Returns all lines of the currently active chant with Completed/Active/Upcoming states for full-dialogue UI. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	TArray<FVoiceChantDialogueLine> GetActiveChantDialogueLines() const;

	/** Returns the Clean Spotlight UI color for a full-dialogue line state (Completed/Active/Upcoming). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	static FLinearColor GetDialogueLineStateColor(EVoiceChantLineState State);

	/** Returns current Push Spell tier reached so far during an active chant (0 if <2 syllables, 1=1-2 clean lines, 2=3-4, 3=5-6, 4=7-8). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	int32 GetCurrentMatchedTier() const;

	/** Returns how many chant lines have been cleanly completed so far during the active chant. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	int32 GetCurrentCleanLinesCompleted() const;

	/** Returns the live line-based spell power/range multiplier (1.0 + CleanLines * Step). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	float GetCurrentLinePowerMultiplier() const;

	/** Server-only helper allowing spawned spells to send UX feedback (e.g. TooLateToInterrupt) to the caster. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|VoiceCasting")
	void NotifyChantFeedback(EVoiceChantFeedbackReason Reason);

	/** Returns true if this component's owning Pawn is locally controlled. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool IsOwnerLocallyControlled() const;

	/** Returns the player's active default chant language code ("en", "th", "ja"), synced with VoiceRecognizerSubsystem on local owners. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	FName GetActiveLanguageCode() const;

protected:
	/** Default rules DataAsset used when a spell does not specify RulesOverride. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	TObjectPtr<UVoiceChantRulesDataAsset> DefaultChantRules;

	/** Spells available to this character (assign DA_Spell_* assets in BP_PlayerFoundation). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	TArray<TObjectPtr<UVoiceSpellDefinitionDataAsset>> SpellLibrary;

	/** Default ISO-639-1 language code ("en", "th", "ja") when no override is supplied. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FName DefaultLanguageCode = FName(TEXT("en"));

	/** Maximum number of skills a player can equip at once (1 = single skill; raise to 2-8 to enable scroll-wheel cycling). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1", ClampMax = "8"))
	int32 MaxEquippedSkills = 1;

	/** When true, automatically equips the first spell in SpellLibrary if no saved equipped loadout exists yet. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bAutoEquipDefaultSpell = true;

	/** When true, entering full-body ragdoll on AScrubbyPlayerBase automatically fizzles an active chant. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bInterruptOnRagdoll = true;

	/** Forward offset (cm) from owner camera/pawn when computing default spell cast origin. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "300.0"))
	float CastOriginForwardOffset = 90.0f;

	/** Maximum allowed deviation (cm) between client-reported cast origin and authoritative pawn location. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "50.0", ClampMax = "500.0"))
	float MaxCastOriginDeviationCm = 250.0f;

	/** Duration (seconds) of Hoarse Voice after a successful cast where re-chanting is blocked (GDD: 2-3s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "15.0"))
	float HoarseDurationSeconds = 2.5f;

	/** Minimum cooldown floor (seconds) enforced after casting Push Spell (GDD: 8s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "30.0"))
	float MinimumCastCooldownSeconds = 8.0f;

	/** Pre-advance the teleprompter to the next line when this many tokens remain on the current line (ignored when bRevealLineColorsOnlyOnLineComplete is true). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0", ClampMax = "6"))
	int32 TeleprompterPreAdvanceTokens = 1;

	/** When true, words stay neutral white while speaking and reveal Green/Red only after the whole line finishes. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bRevealLineColorsOnlyOnLineComplete = false;

	/** Seconds to display a completed line's Green/Red word feedback before advancing to the next line. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "1.5"))
	float LineResultHoldDuration = 0.0f;

	/** When true, advances the karaoke teleprompter highlight smoothly with active VAD speech cadence while Whisper grades in the background. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bEnableSpeechCadenceKaraokePacer = false;

	/** Estimated seconds per spoken word used by the karaoke pacer while voice is active. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.15", ClampMax = "1.0"))
	float CadenceSecondsPerWord = 0.34f;

	/** Keeps active line tokens clean neutral white with zero Yellow/Red/Green distraction while Whisper grades silently in the background. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bHidePerWordColorsWhileChanting = true;

	/** Advances to the next line as soon as the player finishes speaking a line and pauses/breathes briefly (never auto-ending on the final line). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bAdvanceLineOnBreathPause = true;

	/** Minimum speech duration (seconds) required on the current line before a breath pause can trigger a line advance. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.15", ClampMax = "2.0"))
	float MinLineSpeechSecondsForBreathAdvance = 0.40f;

	/** Brief silence/breath duration (seconds) after speaking a line before flipping immediately to the next line. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.08", ClampMax = "1.0"))
	float BreathPauseSecondsToAdvanceLine = 0.20f;

	/** Normalized mic level threshold treated as active speech when tracking end-of-line breath pauses. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.01", ClampMax = "0.5"))
	float BreathSpeechMicThreshold = 0.05f;

	/** Advances to the next teleprompter line in real time once spoken syllables from Whisper reach the current line's syllable length (works during continuous speech without pauses). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bAdvanceLineOnSyllablePace = true;

	/** Fraction of the current line's syllables required from live Whisper partials before flipping to the next line. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.4", ClampMax = "1.2"))
	float SyllableAdvanceCompletionRatio = 0.90f;

	/** Minimum active speech duration (seconds per syllable) required before a syllable-paced line flip can occur (prevents noise bursts). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.08", ClampMax = "0.5"))
	float SecondsPerSpokenSyllableMin = 0.26f;

	/** Automatically casts as soon as the final line finishes (last word recognized or final-line syllables/silence completed) without waiting for key release. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bAutoCastOnFinalLineComplete = true;

	/** Brief silence duration (seconds) after speaking on the final line before auto-casting / flushing without waiting for key release. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.10", ClampMax = "1.0"))
	float FinalLineEndSilenceSecondsToAutoCast = 0.25f;

	/** Replicated live chant progress synchronized to all clients. */
	UPROPERTY(ReplicatedUsing = OnRep_ChantState, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FVoiceChantReplicatedState ReplicatedChantState;

	/** Player-authored custom incantations replicated across clients for floating arcane subtitles. */
	UPROPERTY(ReplicatedUsing = OnRep_CustomIncantations, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	TArray<FVoiceCustomIncantationEntry> CustomIncantations;

	/** Server world timestamp when current spell cooldown expires (replicated to owning client). */
	UPROPERTY(ReplicatedUsing = OnRep_CooldownEnd, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float CooldownEndServerTime = 0.0f;

	/** Server world timestamp when Hoarse Voice expires (replicated to owning client). */
	UPROPERTY(ReplicatedUsing = OnRep_HoarseEnd, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float HoarseEndServerTime = 0.0f;

	/** Replicated list of equipped skill SpellIds (length capped at MaxEquippedSkills). */
	UPROPERTY(ReplicatedUsing = OnRep_EquippedSpells, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	TArray<FName> EquippedSpellIds;

	/** Replicated active slot index within EquippedSpellIds. */
	UPROPERTY(ReplicatedUsing = OnRep_ActiveSpellSlot, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 ActiveEquippedSlotIndex = 0;

	UFUNCTION()
	void OnRep_ChantState();

	UFUNCTION()
	void OnRep_CustomIncantations();

	UFUNCTION()
	void OnRep_CooldownEnd();

	UFUNCTION()
	void OnRep_HoarseEnd();

	UFUNCTION()
	void OnRep_EquippedSpells();

	UFUNCTION()
	void OnRep_ActiveSpellSlot();

	UFUNCTION(Client, Unreliable)
	void Client_NotifyChantFeedback(EVoiceChantFeedbackReason Reason);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SetEquippedSpells(const TArray<FName>& NewEquippedSpellIds, int32 NewActiveSlotIndex);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SetActiveSpellSlot(int32 NewActiveSlotIndex);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SetCustomIncantation(const FVoiceCustomIncantationEntry& Entry);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_StartChant(FName SpellId, uint8 ClientSessionId, FName LanguageCode, EVoiceCastInputMode InputMode);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_ReportChantStep(uint8 SessionId, uint8 TokenIndex, EVoiceTokenState StepState, uint8 QuantizedSim, uint8 QuantizedMicPeak);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_CompleteChant(uint8 SessionId, bool bClientSucceeded, FVector_NetQuantize10 ClientOrigin, FVector_NetQuantizeNormal ClientDir);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_CancelChant(uint8 SessionId);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayWordFeedback(uint8 TokenIndex, bool bMatched, uint8 QuantizedCharge);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayChantResolution(bool bSucceeded, float FinalPower, FVector_NetQuantize10 Origin, FVector_NetQuantizeNormal Direction);

private:
	UFUNCTION()
	void HandleSubsystemTranscript(const FVoiceTranscriptPacket& Packet);

	UFUNCTION()
	void HandleSubsystemVADChanged(EVoiceVADState NewState);

	UFUNCTION()
	void HandleOwnerRagdollChanged(bool bNewRagdolled);

	void HandleServerChantTimeout();
	void HandleLocalFlushTimeout();
	void HandleLineResultHoldElapsed();
	void HandleLocalSpeechActivityTick();
	void HandleLocalNoMicHoldComplete();
	void HandleCalibrationTimeout();
	void FinishCalibrationSession(bool bSuccess);
	void BindToRecognizerSubsystem();
	void UnbindFromRecognizerSubsystem();
	void GetOwnerCastTransform(FVector& OutOrigin, FVector& OutDirection) const;
	bool ValidateAndBeginLocalSession(
		FName SpellId,
		FName LanguageCodeOverride,
		EVoiceCastInputMode InputMode,
		FString& OutIncantationText,
		FString& OutReadingHint,
		FName& OutEffectiveLang,
		const UVoiceChantRulesDataAsset*& OutRules);
	void ProcessTrackerEvents(const TArray<FVoiceChantTrackerEvent>& Events, float PeakNormalized, bool bAutoResolveIfTerminated);
	int32 ComputeCurrentMatchedSyllables() const;
	void UpdateLocalChantLineProgress(bool bForceBroadcast = false);
	bool EvaluateLocalEarlyReleaseEligibility() const;
	bool EvaluateLocalChantCompletion(bool& OutReachedFinalLine) const;
	bool TryTriggerFinalLineAutoCast();
	void FinishLocalChantSession(bool bSendCompletionToServer, bool bClientSucceeded);
	void ResolveServerChant(bool bAllowSpellExecution, const FVector& RequestedOrigin, const FVector& RequestedDir);
	void EmitServerGhostNoise(float Loudness, float MaxRange);
	bool IsLocalStreamerSafeModeActive() const;
	FName ResolveEffectiveLanguageCode(FName LanguageCodeOverride) const;
	FString GetDefaultPresetDisplayText(FName SpellId, FName LanguageCode) const;
	static float ComputeIncrementalSpokenSyllables(const FString& PrevNorm, const FString& CurrNorm, FName LanguageCode);
	static int32 ComputeValidatedSyllablesFromTokens(const TArray<FVoiceChantToken>& Tokens, FName LanguageCode);
	static bool HasRepeatedCharacterSpam(const FString& Text, int32 MaxConsecutiveChars);
	static FString SanitizeIncantationText(const FString& Input);
	static FString FormatWhisperPromptHint(const TArray<FVoiceChantToken>& Tokens, const FString& FallbackText);
	static bool ExceedsConsecutiveDuplicateLimit(const TArray<FVoiceChantToken>& Tokens, int32 MaxConsecutive);
	static FString ClampAndBuildLines(
		const FString& InText,
		int32 MaxLines,
		const FString& LangStr,
		TArray<FString>& OutLines,
		TArray<int32>& OutEndTokenIndices);
	static bool CheckPerLineCoverage(
		const TArray<FString>& Lines,
		const TArray<int32>& LineEndTokenIndices,
		const TArray<FVoiceChantToken>& Tokens,
		const TArray<uint8>* ServerFlagsOrNull,
		float MinLineRatio);
	static int32 EvaluateCleanLinesCompleted(
		const TArray<FString>& Lines,
		const TArray<int32>& LineEndTokenIndices,
		const TArray<FVoiceChantToken>& Tokens,
		const TArray<uint8>* ServerFlagsOrNull,
		FName LanguageCode,
		int32 MaxMistakesPerLine,
		int32 MinSyllablesPerLine,
		int32 MinWordsPerLine,
		bool bSoftenShortFillers,
		int32 CommittedTokenCount = INDEX_NONE);

	// Local owning-client state
	FChantFuzzyTracker LocalTracker;
	bool bLocalChantActive = false;
	bool bWaitingForFinalFlush = false;
	bool bProcessingMockTranscript = false;
	EVoiceCastInputMode ActiveLocalInputMode = EVoiceCastInputMode::Voice;
	uint8 LocalSessionCounter = 0;
	uint8 ActiveLocalSessionId = 0;
	FName ActiveLocalSpellId = NAME_None;
	FName ActiveLocalLanguage = FName(TEXT("en"));
	FString LastLocalTranscriptText;
	TArray<FString> ActiveLocalLines;
	TArray<int32> ActiveLocalLineEndTokenIndices;
	int32 ActiveLocalLineIndex = 0;
	int32 HoldingResultLineIndex = INDEX_NONE;
	int32 PendingNextLineIndex = INDEX_NONE;
	int32 LastBroadcastChantTier = 0;
	int32 LastBroadcastActiveLineTokensIndex = INDEX_NONE;
	TArray<EVoiceTokenState> LastBroadcastActiveLineStates;
	float LocalPeakMicNormalized = 0.0f;
	double LocalChantStartTime = 0.0;
	double LocalNoMicHoldStartTime = 0.0;
	float LocalNoMicHoldDuration = 2.0f;
	TWeakObjectPtr<UVoiceRecognizerSubsystem> BoundRecognizerSubsystem;
	FTimerHandle LocalFlushTimeoutHandle;
	FTimerHandle LineResultHoldTimerHandle;
	FTimerHandle LocalSpeechActivityTimerHandle;
	FTimerHandle LocalNoMicHoldTimerHandle;
	FTimerHandle InitialSyncTimerHandle;
	bool bHasSyncedSavedIncantations = false;
	bool bIsLocalVADSpeaking = false;
	float LocalCadenceTokenFloat = 0.0f;
	int32 LastCadenceTokenInt = 0;
	int32 BreathAdvancedLineIndex = 0;
	int32 SyllableAdvancedLineIndex = 0;
	float CurrentLineSpeechSeconds = 0.0f;
	float CurrentLineSilenceAfterSpeechSeconds = 0.0f;
	float CurrentLineSpokenSyllables = 0.0f;
	FString LastPartialNormalizedForDelta;
	TArray<int32> ActiveLocalLineSyllables;

	// Optional 1-take Spellbook calibration state (owning client)
	bool bIsCalibrating = false;
	bool bWaitingForCalibrationFlush = false;
	bool bSaveCalibrationOnComplete = true;
	FName CalibrationSpellId = NAME_None;
	FName CalibrationLanguage = FName(TEXT("en"));
	FString CalibrationCustomText;
	FString LastCalibrationTranscript;
	FTimerHandle CalibrationFlushTimeoutHandle;

	// Server-only authoritative tracking state
	double ServerChantStartTime = 0.0;
	double LastServerNoiseReportTime = -10.0;
	EVoiceCastInputMode ServerActiveInputMode = EVoiceCastInputMode::Voice;
	TArray<uint8> ServerTokenRecordedFlags;
	TArray<FVoiceChantToken> ServerAuthoritativeTokens;
	TArray<FString> ServerActiveLines;
	TArray<int32> ServerActiveLineEndTokenIndices;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UVoiceSpellDefinitionDataAsset>> AuxiliarySpellDefinitions;

	FTimerHandle ServerChantTimeoutHandle;
	EVoiceChantPhase LastObservedPhase = EVoiceChantPhase::Idle;
};
