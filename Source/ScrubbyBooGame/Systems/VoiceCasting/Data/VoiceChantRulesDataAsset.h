// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include "VoiceChantRulesDataAsset.generated.h"

/**
 * Designer-tunable ruleset controlling fuzzy matching thresholds, spell power scaling,
 * fizzle penalties, VAD/sliding-window timing, and Ghost AI hearing loudness.
 */
UCLASS(BlueprintType)
class SCRUBBYBOOGAME_API UVoiceChantRulesDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Fuzzy matching thresholds, mistake budget, and spell-power scaling rules. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FVoiceChantMatchConfig MatchConfig;

	/** Maximum duration in seconds before the server auto-resolves or fizzles an active chant. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1.5", ClampMax = "60.0"))
	float MaxChantDuration = 8.0f;

	/** Extra seconds added to MaxChantDuration per token in longer incantations. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "3.0"))
	float ExtraDurationPerToken = 0.65f;

	/** Extra server timeout grace buffer (seconds) so final client Whisper flush can finish cleanly near the end of a chant. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "10.0"))
	float ServerFlushGraceSeconds = 2.0f;

	/** Server anti-cheat minimum milliseconds per matched token before a completion is accepted. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "500.0"))
	float MinPlausibleMsPerToken = 90.0f;

	/** Minimum active VAD speech seconds required per matched token (guards against initial_prompt echo in silence). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinSpeechSecondsPerMatchedToken = 0.12f;

	/** Voice Activity Detection sensitivity and pre-roll/hangover timing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FVoiceVADConfig VADConfig;

	/** Default mic activation behavior (PushToChant recommended for co-op voice chat). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceActivationMode DefaultActivationMode = EVoiceActivationMode::PushToChant;

	/** Maximum sliding audio window (seconds) dispatched per live partial inference pass. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1.5", ClampMax = "12.0"))
	float SlidingWindowSeconds = 3.5f;

	/** Interval (seconds) between live partial inference dispatches while speaking. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.1", ClampMax = "1.5"))
	float InferenceStepSeconds = 0.275f;

	/** When true, chanting and casting report noise to nearby AScrubbyGhostAIController listeners. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bEmitGhostNoise = true;

	/** Noise loudness emitted on matched chant steps (0..2). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "3.0"))
	float ChantNoiseLoudness = 0.85f;

	/** Maximum hearing range (cm) for chant/cast noise alerts (0 = unlimited AI hearing range). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "10000.0"))
	float ChantNoiseMaxRange = 2200.0f;

	/** Noise loudness emitted when a spell finishes casting. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "3.0"))
	float CastNoiseLoudness = 1.25f;

	/** Upper loudness ceiling when shouting loudly into the mic (scaled up from guaranteed ChantNoiseLoudness floor). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float MaxShoutNoiseLoudness = 1.65f;

	/** Maximum consecutive identical tokens allowed in a player-authored custom incantation (e.g. 3 allows "Boom Boom Boom"). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1", ClampMax = "6"))
	int32 MaxConsecutiveDuplicateTokens = 3;

	/** Channel duration (seconds) required when using the No-Mic Hold-to-Cast fallback. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.5", ClampMax = "10.0"))
	float NoMicHoldChannelSeconds = 2.0f;

	/** When true, releasing the chant key early fires the spell at whatever syllable tier was matched instead of fizzling. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bAllowEarlyReleaseCast = true;

	/** Minimum matched syllables required for an early-release cast to succeed (default 2 = Short Push tier). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1", ClampMax = "20"))
	int32 MinEarlyReleaseSyllables = 2;

	/** Maximum non-filler mistakes allowed within a single line before that line forfeits its multiplier bonus (soft punish). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0", ClampMax = "10"))
	int32 MaxMistakesPerLine = 2;

	/** Minimum matched syllables required on a line for it to count as a clean line bonus. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1", ClampMax = "12"))
	int32 MinSyllablesPerLine = 3;

	/** Minimum matched words (tokens) required on a line for it to count as a clean line bonus (scoring-only anti-cheese). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1", ClampMax = "10"))
	int32 MinWordsPerLine = 2;

	/** Multiplier step added per clean completed line (Base 1.0x + CleanLines * Step; 8 clean lines = 3.8x). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float LinePowerMultiplierStep = 0.35f;
};
