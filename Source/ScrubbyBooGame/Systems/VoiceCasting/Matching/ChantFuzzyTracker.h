// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"

/**
 * Stateful real-time sliding-window fuzzy tracker comparing incoming partial/final
 * ASR transcripts against a tokenized multilingual incantation.
 * Supports sequential matching with bounded lookahead (K=2), mistake budgets,
 * spell power scaling, and mixed-script EN/TH/JA incantations.
 */
class SCRUBBYBOOGAME_API FChantFuzzyTracker
{
public:
	/** Initializes the tracker for a new target incantation and clears prior state. */
	void StartChant(
		const FString& RawIncantation,
		const FString& InLanguageCode,
		const FVoiceChantMatchConfig& InConfig = FVoiceChantMatchConfig(),
		const FString& OptionalReadingHint = TEXT(""));

	/** Resets all state and clears target tokens. */
	void Reset();

	/**
	 * Processes an incoming cumulative partial or final transcript and appends
	 * discrete state-change events (WordMatched, WordFailed, ChantCompleted, ChantFizzled).
	 */
	void ProcessTranscript(
		const FString& RawTranscript,
		bool bIsFinal,
		TArray<FVoiceChantTrackerEvent>& OutEvents,
		int32 MaxActiveTokenIndexExclusive = INDEX_NONE);

	/** Returns true once StartChant has tokenized a valid non-empty incantation. */
	bool IsActive() const { return Tokens.Num() > 0; }

	/** Returns true once the chant has finished (either Completed or Fizzled). */
	bool IsTerminated() const { return bIsTerminated; }

	/** Returns true if the chant terminated successfully. */
	bool DidSucceed() const { return bSucceeded; }

	const TArray<FVoiceChantToken>& GetTokens() const { return Tokens; }
	int32 GetCommittedTargetIndex() const { return CommittedTargetIdx; }
	int32 GetMatchedCount() const { return MatchedCount; }
	int32 GetFailureCount() const { return FailureCount; }
	float GetCurrentSpellPower() const { return CurrentSpellPower; }
	float GetAccuracyRatio() const;

	/** Formats a compact single-line token progress readout for debug overlays and logs. */
	FString FormatDebugStatusString() const;

private:
	struct FCandidateMatch
	{
		float Similarity = 0.0f;
		int32 StartClusterIdx = 0;
		int32 EndClusterIdx = 0;
		FString SpokenSnippet;
	};

	struct FSpokenWordSpan
	{
		FString NormalizedWord;
		int32 ClusterStart = 0;
		int32 ClusterEnd = 0;
	};

	void ProcessTranscriptInternal(
		const FString& RawTranscript,
		bool bIsFinal,
		TArray<FVoiceChantTrackerEvent>& OutEvents,
		int32 MaxActiveTokenIndexExclusive = INDEX_NONE);

	FCandidateMatch FindBestMatchForToken(
		const FVoiceChantToken& Target,
		const TArray<FSpokenWordSpan>& WordSpans,
		const TArray<FString>& AllClusters,
		int32 MinClusterCursor) const;

	float ScoreTokenAgainstText(const FVoiceChantToken& Target, const FString& CandidateNorm) const;
	float GetEffectiveThreshold(EVoiceScriptKind ScriptKind) const;
	void ApplyUnorderedPartialMatches(
		const TArray<FSpokenWordSpan>& WordSpans,
		const TArray<FString>& AllClusters,
		TArray<FVoiceChantTrackerEvent>& OutEvents,
		int32 MaxTokenExclusive = INDEX_NONE);
	bool TryWholePhraseRescue(const FString& NormTranscript, TArray<FVoiceChantTrackerEvent>& OutEvents);
	void ApplyMatchedPowerBonus(const FVoiceChantToken& Token, float Similarity);
	void FinalizeResolution(bool bForceFizzle, TArray<FVoiceChantTrackerEvent>& OutEvents);

	FVoiceChantMatchConfig Config;
	FString LanguageCode = TEXT("en");
	FString FullNormalizedReading;
	TArray<FVoiceChantToken> Tokens;
	TSet<FString> CreditedUniqueTokens;

	int32 CommittedTargetIdx = 0;
	int32 ConsumedClusterIdx = 0;
	int32 MatchedCount = 0;
	int32 FailureCount = 0;
	float CurrentSpellPower = 1.0f;

	bool bIsTerminated = false;
	bool bSucceeded = false;
};
