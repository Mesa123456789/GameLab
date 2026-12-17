// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"

/**
 * Multilingual Unicode text normalizer, script-aware tokenizer, and weighted
 * grapheme-cluster fuzzy similarity engine supporting spaced (English) and
 * non-spaced (Thai, Japanese) scripts as well as mixed-script incantations.
 */
class SCRUBBYBOOGAME_API FVoiceTextNormalizer
{
public:
	/** Classifies a single UTF-16 code unit into its dominant script family. */
	static EVoiceScriptKind DetectCharScript(TCHAR Ch);

	/** Classifies a string by its dominant non-whitespace script. */
	static EVoiceScriptKind DetectDominantScript(const FString& Text, const FString& LanguageHint = TEXT(""));

	/**
	 * Normalizes raw incantation or ASR transcript text:
	 * - Strips zero-width characters and punctuation
	 * - Converts full-width ASCII to half-width and lowercases Latin
	 * - Unifies Japanese Katakana (full & half-width) to Hiragana
	 * - Normalizes Thai decomposed vowel forms (เเ -> แ, ํา -> ำ)
	 */
	static FString NormalizeString(const FString& Input, const FString& LanguageCode = TEXT(""));

	/** Splits normalized text into Unicode grapheme clusters (keeping Thai combining marks with their base consonant). */
	static TArray<FString> SplitGraphemeClusters(const FString& Text);

	/**
	 * Tokenizes a raw incantation into display & normalized tokens.
	 * Uses whitespace splitting for Latin runs and ICU word boundaries for Thai/Japanese runs.
	 * Optionally aligns an explicit Hiragana/phonetic ReadingHint onto tokens for Kanji tolerance.
	 */
	static TArray<FVoiceChantToken> TokenizeIncantation(
		const FString& RawText,
		const FString& LanguageCode,
		const FString& OptionalReadingHint = TEXT(""));

	/**
	 * Tokenizes an incoming ASR transcript into whitespace-separated words (for Latin)
	 * while preserving non-spaced runs intact for sliding-window matching.
	 */
	static TArray<FString> TokenizeSpokenWords(const FString& NormalizedTranscript);

	/**
	 * Computes weighted grapheme-cluster Levenshtein similarity in [0, 1].
	 * Thai base+vowel with mismatched tone mark costs ThaiToneMismatchCost (default 0.20).
	 * Japanese small vs. full kana or prolonged vowel differences carry reduced edit cost.
	 */
	static float ComputeWeightedSimilarity(
		const FString& TargetNormalized,
		const FString& SpokenNormalized,
		const FString& LanguageCode = TEXT(""),
		float ThaiToneMismatchCost = 0.20f);

	/**
	 * Computes partial-prefix similarity against the leading clusters of TargetNormalized
	 * so live incomplete partials show InProgress feedback without premature fizzles.
	 */
	static float ComputePrefixSimilarity(
		const FString& TargetNormalized,
		const FString& PartialSpokenNormalized,
		const FString& LanguageCode = TEXT(""),
		float ThaiToneMismatchCost = 0.20f);

	/**
	 * Computes a language-aware phonetic skeleton key for OOV / invented fantasy words
	 * (e.g. EN "zaherhavak" / "sahara back" -> "sarabak", TH homophonous consonants, JA dakuten softening).
	 */
	static FString ComputePhoneticKey(const FString& NormalizedText, const FString& LanguageCode = TEXT(""));

	/** Returns true for short grammatical filler words ("the", "of", "a", "の", "ที่") that ASR may drop. */
	static bool IsShortFillerToken(const FString& NormalizedToken, const FString& LanguageCode = TEXT(""));

	/** Strips silent Thai karan clusters (e.g. "พระสงฆ์" -> "พระสง", "จันทร์" -> "จัน") for phonetic comparison. */
	static FString StripThaiKaranClusters(const FString& NormalizedThai);

	/** Returns true when Whisper output is a degenerate character-repetition hallucination (e.g. "คคคคคคคค"). */
	static bool IsDegenerateRepetitionHallucination(const FString& RawText);

private:
	static bool IsZeroWidthOrControl(TCHAR Ch);
	static bool IsStrippablePunctuation(TCHAR Ch);
	static FString NormalizeStandaloneNumberToken(const FString& Token, const FString& LanguageCode);
	static FString StripThaiToneMarks(const FString& Cluster);
	static bool AreJapaneseSmallAndLargeKanaEquivalent(const FString& ClusterA, const FString& ClusterB);
	static float ComputeClusterEditCost(
		const FString& ClusterA,
		const FString& ClusterB,
		EVoiceScriptKind ScriptKind,
		float ThaiToneMismatchCost);
};
