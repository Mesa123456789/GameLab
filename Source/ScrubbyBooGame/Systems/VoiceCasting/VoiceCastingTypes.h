// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "VoiceCastingTypes.generated.h"

SCRUBBYBOOGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogScrubbyVoiceCasting, Log, All);

/** Target sample rate expected by the local Whisper backend. */
namespace ScrubbyVoiceConstants
{
	inline constexpr int32 WhisperSampleRateHz = 16000;
}

/** Speech recognition backend implementation kind. */
UENUM(BlueprintType)
enum class EVoiceBackendType : uint8
{
	LocalWhisper UMETA(DisplayName = "Local Whisper")
};

/** Input method used to trigger and resolve a spell cast. */
UENUM(BlueprintType)
enum class EVoiceCastInputMode : uint8
{
	/** Standard microphone voice chanting recognized via local Whisper. */
	Voice UMETA(DisplayName = "Voice"),
	/** No-Mic fallback: player holds a cast button to channel base spell power. */
	NoMicHold UMETA(DisplayName = "No-Mic Hold To Cast"),
	/** No-Mic fallback: player types the incantation text with full power scaling. */
	NoMicTyped UMETA(DisplayName = "No-Mic Typed Chant")
};

/** Lifecycle state of a speech recognition backend. */
UENUM(BlueprintType)
enum class EVoiceBackendState : uint8
{
	Uninitialized UMETA(DisplayName = "Uninitialized"),
	Initializing UMETA(DisplayName = "Initializing"),
	Ready UMETA(DisplayName = "Ready"),
	Busy UMETA(DisplayName = "Busy"),
	Degraded UMETA(DisplayName = "Degraded"),
	NotAvailable UMETA(DisplayName = "Not Available"),
	Error UMETA(DisplayName = "Error")
};

/** Voice Activity Detection state for the current chant session. */
UENUM(BlueprintType)
enum class EVoiceVADState : uint8
{
	Silence UMETA(DisplayName = "Silence"),
	Speech UMETA(DisplayName = "Speech"),
	Hangover UMETA(DisplayName = "Hangover")
};

/** Microphone activation mode for voice spellcasting. */
UENUM(BlueprintType)
enum class EVoiceActivationMode : uint8
{
	/** Hold chant input to capture; releasing immediately flushes final transcription. */
	PushToChant UMETA(DisplayName = "Push To Chant"),
	/** Press once to open listening; ends automatically on VAD silence hangover or max duration. */
	ToggleToChant UMETA(DisplayName = "Toggle To Chant")
};

/** Hardware-adaptive quality/latency preset for speech recognition. */
UENUM(BlueprintType)
enum class EVoicePerformanceTier : uint8
{
	/** Defaults to highest quality small-q5_1 (uses GPU when Vulkan is built, CPU otherwise). */
	Auto UMETA(DisplayName = "Auto (Highest Quality)"),
	/** Prefers GPU (if available) + small-q5_1 for highest multilingual accuracy. */
	HighQualityGPU UMETA(DisplayName = "High Quality (small-q5_1)"),
	/** Low-end friendly CPU AVX2 preset using base-q5_1 (~57 MB). */
	BalancedCPU UMETA(DisplayName = "Balanced CPU (base-q5_1)"),
	/** Ultra-fast CPU preset using tiny-q5_1 (~31 MB, primarily English). */
	FastCPU UMETA(DisplayName = "Fast CPU (tiny-q5_1)")
};

/** Descriptor for an available audio capture input device. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceCaptureDeviceEntry
{
	GENERATED_BODY()

	/** Device index passed to StartListening / SetInputDeviceIndex (-1 for OS default). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 DeviceIndex = INDEX_NONE;

	/** Human-readable OS device name. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString DeviceName;

	/** OS device identifier string. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString DeviceId;

	/** Number of capture input channels reported by the device. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 InputChannels = 1;

	/** Native sample rate preferred by the capture device. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 PreferredSampleRate = 48000;
};

/** Tunable Voice Activity Detection and sliding-window chunking parameters. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceVADConfig
{
	GENERATED_BODY()

	/** Minimum RMS energy threshold in dBFS required to consider a frame speech. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "-80.0", ClampMax = "-5.0"))
	float SpeechThresholdDb = -40.0f;

	/** Minimum dB margin above the adaptive ambient noise floor required to trigger speech. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1.0", ClampMax = "30.0"))
	float SnrMarginDb = 8.0f;

	/** Minimum Zero-Crossing Rate (0..1) guard; 0 disables ZCR filtering. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float MinZCR = 0.01f;

	/** Maximum Zero-Crossing Rate (0..1) guard to reject pure hiss/static spikes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float MaxZCR = 0.45f;

	/** Continuous speech duration (ms) needed to transition from Silence to Speech. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "20.0", ClampMax = "500.0"))
	float AttackMs = 60.0f;

	/** Silence tail duration (ms) before Speech transitions back to Silence. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "100.0", ClampMax = "2000.0"))
	float HangoverMs = 420.0f;

	/** Pre-roll audio (ms) prepended before attack onset so initial consonants are preserved. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "600.0"))
	float PreRollMs = 240.0f;

	/** Maximum single-chant utterance buffer duration in seconds (supports long Archer-style chants). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "2.0", ClampMax = "45.0"))
	float MaxUtteranceSeconds = 25.0f;
};

/** Parameters configuring a single recognition session (explicit language + prompt hint). */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceSessionParams
{
	GENERATED_BODY()

	/** Monotonic session identifier assigned by UVoiceRecognizerSubsystem. */
	UPROPERTY(BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	int32 SessionId = 0;

	/** Explicit ISO-639-1 language code ("en", "th", "ja") to avoid cross-language hallucinations. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	FString LanguageCode = TEXT("en");

	/** Optional target incantation prompt hint passed to Whisper initial_prompt. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	FString InitialPrompt;

	/** Activation mode governing VAD end behavior. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceActivationMode ActivationMode = EVoiceActivationMode::PushToChant;

	/** Maximum sliding window length in seconds dispatched per partial inference pass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1.5", ClampMax = "12.0"))
	float SlidingWindowSeconds = 2.5f;

	/** Interval in seconds between sliding-window inference dispatches while speaking. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.1", ClampMax = "1.5"))
	float InferenceStepSeconds = 0.30f;
};

/** Transcript packet emitted back to the Game Thread after an inference pass. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceTranscriptPacket
{
	GENERATED_BODY()

	/** Session id that produced this transcript. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 SessionId = 0;

	/** Monotonic sequence number within the session. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 SequenceNumber = 0;

	/** Raw UTF-16 text decoded from Whisper / Cloud ASR. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString RawText;

	/** Language code used for this transcription pass. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString LanguageCode;

	/** Average token log-probability reported by the recognizer. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float AvgLogProb = -10.0f;

	/** Whisper segment no-speech probability (0..1); high values indicate silence/hallucination. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float NoSpeechProb = 0.0f;

	/** True when this packet came from a final flush (push-to-chant release or VAD end). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bIsFinal = false;

	/** True when the recognizer rejected the output as silence or bracketed noise hallucination. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bRejectedAsSilence = false;

	/** Inference wall-clock duration on the worker thread in milliseconds. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float InferenceMs = 0.0f;
};

/** Rolling performance and status metrics for the active recognizer backend. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceBackendMetrics
{
	GENERATED_BODY()

	/** Active backend type. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceBackendType BackendType = EVoiceBackendType::LocalWhisper;

	/** Current lifecycle state of the backend. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceBackendState State = EVoiceBackendState::Uninitialized;

	/** Rolling average inference time in milliseconds. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float AvgInferenceMs = 0.0f;

	/** Last completed inference time in milliseconds. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float LastInferenceMs = 0.0f;

	/** Real-Time Factor (InferenceTime / AudioDuration); < 1.0 means faster than real-time. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float RealTimeFactor = 0.0f;

	/** Number of pending windows dropped due to latest-wins coalescing. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 DroppedWindowCount = 0;

	/** Active model file name or cloud endpoint identifier. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString ActiveModelName;

	/** Human-readable status or error message. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString StatusMessage;

	/** True when inference is running on GPU (Vulkan); false on CPU AVX2. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bUsingGpu = false;

	/** Active hardware performance preset. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	EVoicePerformanceTier PerformanceTier = EVoicePerformanceTier::Auto;
};

/** Verification state of an individual incantation word/token during chanting. */
UENUM(BlueprintType)
enum class EVoiceTokenState : uint8
{
	Pending UMETA(DisplayName = "Pending"),
	InProgress UMETA(DisplayName = "In Progress"),
	Correct UMETA(DisplayName = "Correct"),
	Wrong UMETA(DisplayName = "Wrong")
};

/** Unicode script category used to route spaced vs. non-spaced tokenization. */
UENUM(BlueprintType)
enum class EVoiceScriptKind : uint8
{
	Latin UMETA(DisplayName = "Latin"),
	Thai UMETA(DisplayName = "Thai"),
	Japanese UMETA(DisplayName = "Japanese"),
	Other UMETA(DisplayName = "Other")
};

/** Event kind emitted by FChantFuzzyTracker as partial/final transcripts arrive. */
UENUM(BlueprintType)
enum class EVoiceChantEventType : uint8
{
	WordMatched UMETA(DisplayName = "Word Matched"),
	WordFailed UMETA(DisplayName = "Word Failed"),
	ChantCompleted UMETA(DisplayName = "Chant Completed"),
	ChantFizzled UMETA(DisplayName = "Chant Fizzled")
};

/** Matching thresholds and spell-power scaling rules for fuzzy incantation tracking. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceChantMatchConfig
{
	GENERATED_BODY()

	/** Minimum normalized similarity (0..1) required to mark a token Correct. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.3", ClampMax = "1.0"))
	float MatchSimilarityThreshold = 0.75f;

	/** Similarity below which a skipped or final token is explicitly considered failed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float FizzleThreshold = 0.40f;

	/** Edit cost (instead of 1.0) when Thai base consonant + vowel match but tone mark differs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ThaiToneMismatchCost = 0.20f;

	/** Number of future target tokens to scan ahead when a spoken word was dropped or mangled. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0", ClampMax = "6"))
	int32 LookaheadTokens = 4;

	/** Maximum Wrong tokens allowed before the entire chant immediately fizzles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0", ClampMax = "10"))
	int32 MaxAllowedMistakes = 2;

	/** Starting spell power multiplier before word scaling or penalties. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float BaseSpellPower = 1.0f;

	/** Spell power added per Correct token (weighted by match similarity). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float PowerScalePerMatchedWord = 0.15f;

	/** Spell power subtracted per Wrong token. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float FizzlePowerPenalty = 0.25f;

	/** Minimum ratio of Correct/Total tokens required at chant end to succeed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.15", ClampMax = "1.0"))
	float MinCompletionRatio = 0.55f;

	/** Allows spoken words to match any remaining incantation word out-of-order (Super Shout Showdown style). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	bool bEnableOrderIndependentPartialMatch = true;

	/** When true, exceeding MaxAllowedMistakes hard-fizzles the chant; when false, mistakes only reduce bonus power. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	bool bFizzleOnMaxMistakes = false;

	/** Minimum number of matched keywords that guarantees a partial cast even on long multi-line chants. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1", ClampMax = "6"))
	int32 MinKeywordsToPartialCast = 2;

	/** Minimum clamped final spell power. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float MinSpellPower = 0.25f;

	/** Maximum clamped final spell power. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.5", ClampMax = "10.0"))
	float MaxSpellPower = 3.0f;

	/** Enables phonetic skeleton matching (helps invented fantasy words like "Zaherhavak" and Thai homophones). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	bool bEnablePhoneticMatching = true;

	/** Weight multiplier applied to phonetic similarity scores (keeps exact spelling preferred over phonetic fallback). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.5", ClampMax = "1.0"))
	float PhoneticMatchWeight = 0.92f;

	/** Minimum grapheme clusters a matched token must have to grant bonus spell power (prevents "a a a" spam). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1", ClampMax = "6"))
	int32 MinGraphemesForPowerBonus = 2;

	/** When true, only unique tokens grant PowerScalePerMatchedWord (prevents "Boom Boom Boom" farming). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	bool bUniqueTokensOnlyForPowerBonus = true;

	/** When true, skipping short filler words ("the", "of", "の", "ที่") marks them Wrong visually without counting toward fizzle budget/penalty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	bool bSoftenShortFillerFailures = true;
};

/** Single normalized token in a player's target incantation. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceChantToken
{
	GENERATED_BODY()

	/** Zero-based position in the incantation sequence. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 Index = 0;

	/** Original user-facing token text for UI chips. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString DisplayText;

	/** Normalized token string used for fuzzy comparison. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString NormalizedText;

	/** Optional normalized phonetic reading (e.g., Hiragana for Japanese Kanji tokens). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString NormalizedReading;

	/** Dominant Unicode script for this token. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceScriptKind ScriptKind = EVoiceScriptKind::Latin;

	/** Live matching state of this token. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceTokenState State = EVoiceTokenState::Pending;

	/** Highest similarity achieved against spoken audio (0..1). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float MatchedSimilarity = 0.0f;

	/** Spoken transcript snippet that matched or failed this token. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString MatchedSpokenSnippet;
};

/** Discrete state-transition event produced by FChantFuzzyTracker. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceChantTrackerEvent
{
	GENERATED_BODY()

	/** Event type emitted. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceChantEventType EventType = EVoiceChantEventType::WordMatched;

	/** Target token index associated with this event (-1 for terminal events). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 TokenIndex = INDEX_NONE;

	/** Target token display text. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString TokenText;

	/** Spoken transcript snippet compared against the token. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString SpokenSnippet;

	/** Normalized similarity score (0..1). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float Similarity = 0.0f;

	/** Current or final spell power multiplier after applying scaling/penalties. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float CurrentSpellPower = 1.0f;

	/** Ratio of Correct tokens to total tokens (0..1). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float AccuracyRatio = 0.0f;

	/** Cumulative count of Wrong tokens so far. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 TotalFailures = 0;

	/** True on ChantCompleted when completion criteria were met. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bSucceeded = false;
};

/** Replicated high-level phase of a player's voice chant lifecycle. */
UENUM(BlueprintType)
enum class EVoiceChantPhase : uint8
{
	Idle UMETA(DisplayName = "Idle"),
	Chanting UMETA(DisplayName = "Chanting"),
	Casting UMETA(DisplayName = "Casting"),
	Fizzled UMETA(DisplayName = "Fizzled"),
	Cooldown UMETA(DisplayName = "Cooldown")
};

/** High-level voice feedback cues for UMG prompts (GDD §07 / §16). */
UENUM(BlueprintType)
enum class EVoiceChantFeedbackReason : uint8
{
	None               UMETA(DisplayName = "None"),
	Detected           UMETA(DisplayName = "Phrase Detected"),
	Casting            UMETA(DisplayName = "Casting"),
	Hoarse             UMETA(DisplayName = "Hoarse (Cannot Repeat Yet)"),
	TooLateToInterrupt UMETA(DisplayName = "Detected Too Late To Interrupt")
};

/** Default or custom language incantation preset with optional phonetic reading (e.g. Japanese Kana). */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceIncantationPreset
{
	GENERATED_BODY()

	/** Display text of the incantation shown in UI and spoken by the player (newlines separate teleprompter lines). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (MultiLine = true))
	FString DisplayText;

	/** Optional phonetic reading (e.g. Hiragana for Kanji spells) matched in parallel with DisplayText. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	FString PhoneticReading;
};

/** Player-authored custom incantation entry replicated across clients for floating arcane subtitles. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceCustomIncantationEntry
{
	GENERATED_BODY()

	/** Target spell identifier matching UVoiceSpellDefinitionDataAsset::SpellId. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	FName SpellId = NAME_None;

	/** Custom incantation written by the player (newlines split lines; capped at 512 chars on server). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting", meta = (MultiLine = true))
	FString CustomText;

	/** Optional phonetic reading hint (e.g. Hiragana for custom Japanese Kanji). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	FString ReadingHint;

	/** Explicit ISO-639-1 language code ("en", "th", "ja"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting")
	FName LanguageCode = FName(TEXT("en"));
};

/** Compact replicated snapshot of a player's active chant state for remote runes, UI, and late joiners. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceChantReplicatedState
{
	GENERATED_BODY()

	/** Monotonic wrapping session identifier distinguishing consecutive chants. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	uint8 SessionId = 0;

	/** Current phase of the chant (Idle, Chanting, Casting, Fizzled, Cooldown). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceChantPhase Phase = EVoiceChantPhase::Idle;

	/** Identifier of the spell currently being chanted or resolved. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FName ActiveSpellId = NAME_None;

	/** Incantation text being chanted (replicated for teammate floating arcane subtitles). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString ActiveIncantationText;

	/** Active language code ("en", "th", "ja"). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FName LanguageCode = FName(TEXT("en"));

	/** Number of matched tokens so far. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	uint8 MatchedCount = 0;

	/** Total tokens in the active incantation. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	uint8 TotalCount = 0;

	/** Number of failed tokens so far. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	uint8 FailedCount = 0;

	/** Quantized normalized charge level (0..255 maps to 0.0..1.0) for remote rune VFX scaling. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	uint8 QuantizedCharge = 0;
};

/** Server-authoritative spell execution context replicated to spawned AScrubbyVoiceSpellBase actors. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceSpellCastContext
{
	GENERATED_BODY()

	/** Spell identifier from UVoiceSpellDefinitionDataAsset. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FName SpellId = NAME_None;

	/** Owning player pawn that cast this spell. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	TObjectPtr<AActor> Caster = nullptr;

	/** Validated world-space origin of the spell cast. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FVector_NetQuantize10 CastOrigin = FVector::ZeroVector;

	/** Normalized world-space aim direction of the spell cast. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FVector_NetQuantizeNormal CastDirection = FVector::ForwardVector;

	/** Server-recomputed final spell power multiplier after word scaling and penalties. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float FinalSpellPower = 1.0f;

	/** Final ratio of matched tokens to total tokens (0..1). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float AccuracyRatio = 1.0f;

	/** Count of matched words. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 MatchedWords = 0;

	/** Total words in the incantation. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 TotalWords = 0;

	/** Count of failed/skipped words. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 FailedWords = 0;

	/** Language used during this cast. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FName LanguageCode = FName(TEXT("en"));

	/** Display text of the spoken incantation. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString SpokenIncantation;

	/** How the spell was cast (Voice, No-Mic Hold, or No-Mic Typed). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceCastInputMode CastInputMode = EVoiceCastInputMode::Voice;

	/** Estimated syllable count of the spoken incantation. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 SyllableCount = 0;

	/** Number of lines completed cleanly (within MaxMistakesPerLine and MinSyllablesPerLine). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 CleanLinesCompleted = 0;

	/** Spell power/range multiplier computed from chant length (or CleanLinesCompleted legacy). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float LinePowerMultiplier = 1.0f;
};

/** Validation summary and predicted chant-length power metrics for a custom incantation. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceIncantationValidationResult
{
	GENERATED_BODY()

	/** True when the custom incantation passed all minimum-length and anti-spam checks. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bIsValid = false;

	/** Human-readable error message explaining why validation failed (empty when valid). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FText ErrorReason;

	/** Non-whitespace Unicode grapheme cluster count of the sanitized incantation. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 GraphemeCount = 0;

	/** Total tokenized words in the sanitized incantation. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 TokenCount = 0;

	/** Count of unique normalized words in the sanitized incantation. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 UniqueTokenCount = 0;

	/** Validated syllable count computed from unique tokens (anti-spam protected). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 ValidatedSyllableCount = 0;

	/** Predicted Push/Spell tier derived from ValidatedSyllableCount (1=Short, 2=Medium, 3=Long, 4=Grand Aria). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 PredictedPowerTier = 1;

	/** Predicted FinalSpellPower multiplier derived from ValidatedSyllableCount. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	float PredictedSpellPower = 1.0f;
};

/** Progress state of a single line inside the full-dialogue teleprompter view. */
UENUM(BlueprintType)
enum class EVoiceChantLineState : uint8
{
	/** Line already spoken earlier in the active chant. */
	Completed UMETA(DisplayName = "Completed"),
	/** Current line the player should speak right now. */
	Active UMETA(DisplayName = "Active"),
	/** Upcoming line later in the active chant. */
	Upcoming UMETA(DisplayName = "Upcoming")
};

/** Single dialogue line entry exposed for full-dialogue teleprompter widgets. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FVoiceChantDialogueLine
{
	GENERATED_BODY()

	/** Zero-based line index inside the chant incantation. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	int32 LineIndex = 0;

	/** Display text for this dialogue line. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FString LineText;

	/** Whether this line is already Completed, currently Active, or Upcoming. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	EVoiceChantLineState State = EVoiceChantLineState::Upcoming;
};
