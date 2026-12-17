// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/Matching/ChantFuzzyTracker.h"

#include "Systems/VoiceCasting/Matching/VoiceTextNormalizer.h"

void FChantFuzzyTracker::StartChant(
	const FString& RawIncantation,
	const FString& InLanguageCode,
	const FVoiceChantMatchConfig& InConfig,
	const FString& OptionalReadingHint)
{
	Reset();
	Config = InConfig;
	LanguageCode = InLanguageCode.IsEmpty() ? TEXT("en") : InLanguageCode.ToLower();
	CurrentSpellPower = Config.BaseSpellPower;
	Tokens = FVoiceTextNormalizer::TokenizeIncantation(RawIncantation, LanguageCode, OptionalReadingHint);
	FullNormalizedReading = FVoiceTextNormalizer::NormalizeString(OptionalReadingHint, LanguageCode);
}

void FChantFuzzyTracker::Reset()
{
	Tokens.Reset();
	FullNormalizedReading.Reset();
	CreditedUniqueTokens.Reset();
	CommittedTargetIdx = 0;
	ConsumedClusterIdx = 0;
	MatchedCount = 0;
	FailureCount = 0;
	CurrentSpellPower = 1.0f;
	bIsTerminated = false;
	bSucceeded = false;
}

float FChantFuzzyTracker::GetAccuracyRatio() const
{
	if (Tokens.Num() == 0)
	{
		return 0.0f;
	}
	return static_cast<float>(MatchedCount) / static_cast<float>(Tokens.Num());
}

void FChantFuzzyTracker::ProcessTranscript(
	const FString& RawTranscript,
	bool bIsFinal,
	TArray<FVoiceChantTrackerEvent>& OutEvents,
	int32 MaxActiveTokenIndexExclusive)
{
	if (Tokens.Num() == 0 || bIsTerminated)
	{
		return;
	}

	if (!bIsFinal)
	{
		ProcessTranscriptInternal(RawTranscript, false, OutEvents, MaxActiveTokenIndexExclusive);
		return;
	}

	const bool bHadPriorPartialProgress = (CommittedTargetIdx > 0 || MatchedCount > 0);
	TArray<FVoiceChantTrackerEvent> IncrementalEvents;
	ProcessTranscriptInternal(RawTranscript, true, IncrementalEvents, INDEX_NONE);

	// Hybrid recovery: if earlier noisy partials left us short of a clean full match,
	// re-score the authoritative FINAL transcript cleanly from token 0 and adopt it if better.
	if (bHadPriorPartialProgress && (!bSucceeded || FailureCount > 0 || MatchedCount < Tokens.Num()))
	{
		FChantFuzzyTracker CleanTracker = *this;
		CleanTracker.CreditedUniqueTokens.Reset();
		CleanTracker.CommittedTargetIdx = 0;
		CleanTracker.ConsumedClusterIdx = 0;
		CleanTracker.MatchedCount = 0;
		CleanTracker.FailureCount = 0;
		CleanTracker.CurrentSpellPower = Config.BaseSpellPower;
		CleanTracker.bIsTerminated = false;
		CleanTracker.bSucceeded = false;
		for (FVoiceChantToken& Tok : CleanTracker.Tokens)
		{
			Tok.State = EVoiceTokenState::Pending;
			Tok.MatchedSimilarity = 0.0f;
			Tok.MatchedSpokenSnippet.Reset();
		}

		TArray<FVoiceChantTrackerEvent> CleanEvents;
		CleanTracker.ProcessTranscriptInternal(RawTranscript, true, CleanEvents, INDEX_NONE);

		const bool bCleanBetter =
			(CleanTracker.bSucceeded && !bSucceeded) ||
			(CleanTracker.MatchedCount > MatchedCount) ||
			(CleanTracker.MatchedCount == MatchedCount && CleanTracker.FailureCount < FailureCount) ||
			(CleanTracker.MatchedCount == MatchedCount && CleanTracker.FailureCount == FailureCount && CleanTracker.CurrentSpellPower > CurrentSpellPower);

		if (bCleanBetter)
		{
			*this = MoveTemp(CleanTracker);
			OutEvents.Append(MoveTemp(CleanEvents));
			return;
		}
	}

	OutEvents.Append(MoveTemp(IncrementalEvents));
}

void FChantFuzzyTracker::ProcessTranscriptInternal(
	const FString& RawTranscript,
	bool bIsFinal,
	TArray<FVoiceChantTrackerEvent>& OutEvents,
	int32 MaxActiveTokenIndexExclusive)
{
	if (Tokens.Num() == 0 || bIsTerminated)
	{
		return;
	}

	const FString NormTranscript = FVoiceTextNormalizer::NormalizeString(RawTranscript, LanguageCode);
	const TArray<FString> RawWords = FVoiceTextNormalizer::TokenizeSpokenWords(NormTranscript);

	TArray<FSpokenWordSpan> WordSpans;
	TArray<FString> AllClusters;
	WordSpans.Reserve(RawWords.Num());

	for (const FString& Word : RawWords)
	{
		const int32 StartIdx = AllClusters.Num();
		TArray<FString> WordClusters = FVoiceTextNormalizer::SplitGraphemeClusters(Word);
		AllClusters.Append(MoveTemp(WordClusters));
		const int32 EndIdx = AllClusters.Num();

		if (EndIdx > StartIdx)
		{
			FSpokenWordSpan Span;
			Span.NormalizedWord = Word;
			Span.ClusterStart = StartIdx;
			Span.ClusterEnd = EndIdx;
			WordSpans.Add(MoveTemp(Span));
		}
	}

	if (CommittedTargetIdx > 0 && AllClusters.Num() > 0)
	{
		// Re-anchor ConsumedClusterIdx whenever Whisper's sliding audio window shifts forward or shrinks.
		const bool bNextMatchesFromCursor = (CommittedTargetIdx < Tokens.Num())
			&& (ConsumedClusterIdx < AllClusters.Num())
			&& (FindBestMatchForToken(Tokens[CommittedTargetIdx], WordSpans, AllClusters, ConsumedClusterIdx).Similarity >= GetEffectiveThreshold(Tokens[CommittedTargetIdx].ScriptKind));

		if (ConsumedClusterIdx >= AllClusters.Num() || !bNextMatchesFromCursor)
		{
			const float PrevThreshold = GetEffectiveThreshold(Tokens[CommittedTargetIdx - 1].ScriptKind);
			const FCandidateMatch PrevMatch = FindBestMatchForToken(Tokens[CommittedTargetIdx - 1], WordSpans, AllClusters, 0);
			if (PrevMatch.Similarity >= PrevThreshold && PrevMatch.EndClusterIdx < ConsumedClusterIdx)
			{
				ConsumedClusterIdx = PrevMatch.EndClusterIdx;
			}
			else if (ConsumedClusterIdx >= AllClusters.Num() && PrevMatch.Similarity < PrevThreshold)
			{
				ConsumedClusterIdx = 0;
			}
		}
	}

	while (CommittedTargetIdx < Tokens.Num() && !bIsTerminated)
	{
		if (Tokens[CommittedTargetIdx].State == EVoiceTokenState::Correct)
		{
			++CommittedTargetIdx;
			continue;
		}

		FVoiceChantToken& CurrentTarget = Tokens[CommittedTargetIdx];
		const float TargetThreshold = GetEffectiveThreshold(CurrentTarget.ScriptKind);
		const FCandidateMatch PrimaryMatch = FindBestMatchForToken(CurrentTarget, WordSpans, AllClusters, ConsumedClusterIdx);

		if (PrimaryMatch.Similarity >= TargetThreshold)
		{
			if (CurrentTarget.State == EVoiceTokenState::Wrong)
			{
				FailureCount = FMath::Max(0, FailureCount - 1);
			}

			CurrentTarget.State = EVoiceTokenState::Correct;
			CurrentTarget.MatchedSimilarity = PrimaryMatch.Similarity;
			CurrentTarget.MatchedSpokenSnippet = PrimaryMatch.SpokenSnippet;

			ConsumedClusterIdx = FMath::Max(ConsumedClusterIdx, PrimaryMatch.EndClusterIdx);
			++MatchedCount;
			ApplyMatchedPowerBonus(CurrentTarget, PrimaryMatch.Similarity);

			FVoiceChantTrackerEvent Event;
			Event.EventType = EVoiceChantEventType::WordMatched;
			Event.TokenIndex = CommittedTargetIdx;
			Event.TokenText = CurrentTarget.DisplayText;
			Event.SpokenSnippet = PrimaryMatch.SpokenSnippet;
			Event.Similarity = PrimaryMatch.Similarity;
			Event.CurrentSpellPower = FMath::Clamp(CurrentSpellPower, Config.MinSpellPower, Config.MaxSpellPower);
			Event.AccuracyRatio = GetAccuracyRatio();
			Event.TotalFailures = FailureCount;
			OutEvents.Add(MoveTemp(Event));

			++CommittedTargetIdx;
			continue;
		}

		// Apply lookahead skipping on FINAL transcripts, and high-confidence lookahead on PARTIAL transcripts
		// (only when lookahead + following token both match cleanly, scoped within active line on partials).
		{
			int32 FoundLookaheadIdx = INDEX_NONE;
			FCandidateMatch LookaheadMatch;
			const int32 EffectiveLookahead = FMath::Max(Config.LookaheadTokens, 6);
			int32 MaxLookIdx = FMath::Min(Tokens.Num() - 1, CommittedTargetIdx + EffectiveLookahead);
			if (!bIsFinal && MaxActiveTokenIndexExclusive != INDEX_NONE)
			{
				MaxLookIdx = FMath::Min(MaxLookIdx, MaxActiveTokenIndexExclusive - 1);
			}

			for (int32 LookIdx = CommittedTargetIdx + 1; LookIdx <= MaxLookIdx; ++LookIdx)
			{
				const float LookThreshold = GetEffectiveThreshold(Tokens[LookIdx].ScriptKind);
				const float MinPartialLookSim = FMath::Max(LookThreshold, (Tokens[LookIdx].ScriptKind == EVoiceScriptKind::Thai) ? 0.65f : 0.74f);
				const FCandidateMatch Candidate = FindBestMatchForToken(Tokens[LookIdx], WordSpans, AllClusters, ConsumedClusterIdx);
				if (bIsFinal)
				{
					if (Candidate.Similarity >= LookThreshold)
					{
						FoundLookaheadIdx = LookIdx;
						LookaheadMatch = Candidate;
						break;
					}
				}
				else if (Candidate.Similarity >= MinPartialLookSim)
				{
					const bool bConfirmedByNextToken = (LookIdx + 1 < Tokens.Num())
						&& (FindBestMatchForToken(Tokens[LookIdx + 1], WordSpans, AllClusters, Candidate.EndClusterIdx).Similarity >= GetEffectiveThreshold(Tokens[LookIdx + 1].ScriptKind));
					const bool bIsStrongLastToken = (LookIdx == Tokens.Num() - 1) && (Candidate.Similarity >= 0.78f);
					if (bConfirmedByNextToken || bIsStrongLastToken)
					{
						FoundLookaheadIdx = LookIdx;
						LookaheadMatch = Candidate;
						break;
					}
				}
			}

			if (FoundLookaheadIdx != INDEX_NONE)
			{
				for (int32 SkipIdx = CommittedTargetIdx; SkipIdx < FoundLookaheadIdx; ++SkipIdx)
				{
					FVoiceChantToken& Skipped = Tokens[SkipIdx];
					if (Skipped.State == EVoiceTokenState::Correct || Skipped.State == EVoiceTokenState::Wrong)
					{
						continue;
					}

					Skipped.State = EVoiceTokenState::Wrong;
					Skipped.MatchedSimilarity = PrimaryMatch.Similarity;
					Skipped.MatchedSpokenSnippet = PrimaryMatch.SpokenSnippet;

					const bool bSoftFiller = Config.bSoftenShortFillerFailures
						&& FVoiceTextNormalizer::IsShortFillerToken(Skipped.NormalizedText, LanguageCode);
					if (!bSoftFiller)
					{
						++FailureCount;
						CurrentSpellPower -= Config.FizzlePowerPenalty;
					}

					FVoiceChantTrackerEvent FailEvent;
					FailEvent.EventType = EVoiceChantEventType::WordFailed;
					FailEvent.TokenIndex = SkipIdx;
					FailEvent.TokenText = Skipped.DisplayText;
					FailEvent.SpokenSnippet = PrimaryMatch.SpokenSnippet;
					FailEvent.Similarity = PrimaryMatch.Similarity;
					FailEvent.CurrentSpellPower = FMath::Clamp(CurrentSpellPower, Config.MinSpellPower, Config.MaxSpellPower);
					FailEvent.AccuracyRatio = GetAccuracyRatio();
					FailEvent.TotalFailures = FailureCount;
					OutEvents.Add(MoveTemp(FailEvent));

					if (bIsFinal && Config.bFizzleOnMaxMistakes && FailureCount > Config.MaxAllowedMistakes)
					{
						FinalizeResolution(true, OutEvents);
						return;
					}
				}

				FVoiceChantToken& MatchedLookToken = Tokens[FoundLookaheadIdx];
				const bool bWasAlreadyCorrect = (MatchedLookToken.State == EVoiceTokenState::Correct);
				if (MatchedLookToken.State == EVoiceTokenState::Wrong)
				{
					FailureCount = FMath::Max(0, FailureCount - 1);
				}

				MatchedLookToken.State = EVoiceTokenState::Correct;
				MatchedLookToken.MatchedSimilarity = LookaheadMatch.Similarity;
				MatchedLookToken.MatchedSpokenSnippet = LookaheadMatch.SpokenSnippet;

				ConsumedClusterIdx = FMath::Max(ConsumedClusterIdx, LookaheadMatch.EndClusterIdx);
				if (!bWasAlreadyCorrect)
				{
					++MatchedCount;
					ApplyMatchedPowerBonus(MatchedLookToken, LookaheadMatch.Similarity);

					FVoiceChantTrackerEvent MatchEvent;
					MatchEvent.EventType = EVoiceChantEventType::WordMatched;
					MatchEvent.TokenIndex = FoundLookaheadIdx;
					MatchEvent.TokenText = MatchedLookToken.DisplayText;
					MatchEvent.SpokenSnippet = LookaheadMatch.SpokenSnippet;
					MatchEvent.Similarity = LookaheadMatch.Similarity;
					MatchEvent.CurrentSpellPower = FMath::Clamp(CurrentSpellPower, Config.MinSpellPower, Config.MaxSpellPower);
					MatchEvent.AccuracyRatio = GetAccuracyRatio();
					MatchEvent.TotalFailures = FailureCount;
					OutEvents.Add(MoveTemp(MatchEvent));
				}

				CommittedTargetIdx = FoundLookaheadIdx + 1;
				continue;
			}
		}

		// Neither current nor lookahead matched yet: show InProgress on trailing partial without premature fizzle.
		if (!bIsFinal && ConsumedClusterIdx < AllClusters.Num())
		{
			FString TailSnippet;
			const int32 TailEnd = FMath::Min(AllClusters.Num(), ConsumedClusterIdx + 12);
			for (int32 c = ConsumedClusterIdx; c < TailEnd; ++c)
			{
				TailSnippet += AllClusters[c];
			}

			float PrefixSim = FVoiceTextNormalizer::ComputePrefixSimilarity(
				CurrentTarget.NormalizedText,
				TailSnippet,
				LanguageCode,
				Config.ThaiToneMismatchCost);
			if (!CurrentTarget.NormalizedReading.IsEmpty())
			{
				PrefixSim = FMath::Max(
					PrefixSim,
					FVoiceTextNormalizer::ComputePrefixSimilarity(
						CurrentTarget.NormalizedReading,
						TailSnippet,
						LanguageCode,
						Config.ThaiToneMismatchCost));
			}

			if (PrefixSim >= 0.55f || PrimaryMatch.Similarity >= 0.45f)
			{
				CurrentTarget.State = EVoiceTokenState::InProgress;
				CurrentTarget.MatchedSimilarity = FMath::Max(PrefixSim, PrimaryMatch.Similarity);
			}
		}

		break;
	}

	if (Config.bEnableOrderIndependentPartialMatch && !bIsTerminated && AllClusters.Num() > 0)
	{
		ApplyUnorderedPartialMatches(WordSpans, AllClusters, OutEvents, bIsFinal ? INDEX_NONE : MaxActiveTokenIndexExclusive);
	}

	const bool bMistakeBudgetOk = !Config.bFizzleOnMaxMistakes || (FailureCount <= Config.MaxAllowedMistakes);
	const int32 RequiredKeywords = FMath::Min(FMath::Max(1, Config.MinKeywordsToPartialCast), FMath::Max(1, Tokens.Num()));
	const bool bWouldSucceedNow = bMistakeBudgetOk
		&& (MatchedCount > 0)
		&& ((GetAccuracyRatio() >= Config.MinCompletionRatio) || (MatchedCount >= RequiredKeywords && Tokens.Num() <= 4));
	if (!bIsTerminated && CommittedTargetIdx >= Tokens.Num() && (bIsFinal || bWouldSucceedNow))
	{
		FinalizeResolution(false, OutEvents);
	}
	else if (!bIsTerminated && bIsFinal)
	{
		if (TryWholePhraseRescue(NormTranscript, OutEvents))
		{
			return;
		}

		// Final flush: mark remaining unmatched tokens Wrong (preserve out-of-order matches).
		for (int32 RemIdx = CommittedTargetIdx; RemIdx < Tokens.Num(); ++RemIdx)
		{
			FVoiceChantToken& Remaining = Tokens[RemIdx];
			if (Remaining.State == EVoiceTokenState::Correct)
			{
				continue;
			}
			Remaining.State = EVoiceTokenState::Wrong;
			++FailureCount;
			CurrentSpellPower -= Config.FizzlePowerPenalty;

			FVoiceChantTrackerEvent FailEvent;
			FailEvent.EventType = EVoiceChantEventType::WordFailed;
			FailEvent.TokenIndex = RemIdx;
			FailEvent.TokenText = Remaining.DisplayText;
			FailEvent.Similarity = Remaining.MatchedSimilarity;
			FailEvent.CurrentSpellPower = FMath::Clamp(CurrentSpellPower, Config.MinSpellPower, Config.MaxSpellPower);
			FailEvent.AccuracyRatio = GetAccuracyRatio();
			FailEvent.TotalFailures = FailureCount;
			OutEvents.Add(MoveTemp(FailEvent));
		}

		CommittedTargetIdx = Tokens.Num();
		FinalizeResolution(false, OutEvents);
	}
}

FChantFuzzyTracker::FCandidateMatch FChantFuzzyTracker::FindBestMatchForToken(
	const FVoiceChantToken& Target,
	const TArray<FSpokenWordSpan>& WordSpans,
	const TArray<FString>& AllClusters,
	int32 MinClusterCursor) const
{
	FCandidateMatch Best;
	if (MinClusterCursor >= AllClusters.Num())
	{
		return Best;
	}

	if (Target.ScriptKind == EVoiceScriptKind::Latin || Target.ScriptKind == EVoiceScriptKind::Other)
	{
		// Locate first unconsumed word.
		int32 StartWordIdx = WordSpans.Num();
		for (int32 w = 0; w < WordSpans.Num(); ++w)
		{
			if (WordSpans[w].ClusterEnd > MinClusterCursor)
			{
				StartWordIdx = w;
				break;
			}
		}

		const int32 MaxWordStart = FMath::Min(WordSpans.Num() - 1, StartWordIdx + 2);
		for (int32 w = StartWordIdx; w <= MaxWordStart; ++w)
		{
			// 1-word span
			const FString& SingleWord = WordSpans[w].NormalizedWord;
			const float SingleSim = ScoreTokenAgainstText(Target, SingleWord);
			if (SingleSim > Best.Similarity)
			{
				Best.Similarity = SingleSim;
				Best.StartClusterIdx = WordSpans[w].ClusterStart;
				Best.EndClusterIdx = WordSpans[w].ClusterEnd;
				Best.SpokenSnippet = SingleWord;
			}

			// 2-word merged span (handles "fire ball" vs "fireball")
			if (w + 1 < WordSpans.Num())
			{
				const FString Merged = SingleWord + WordSpans[w + 1].NormalizedWord;
				const float MergedSim = ScoreTokenAgainstText(Target, Merged);
				if (MergedSim > Best.Similarity)
				{
					Best.Similarity = MergedSim;
					Best.StartClusterIdx = WordSpans[w].ClusterStart;
					Best.EndClusterIdx = WordSpans[w + 1].ClusterEnd;
					Best.SpokenSnippet = SingleWord + TEXT(" ") + WordSpans[w + 1].NormalizedWord;
				}
			}

			// 3-word merged span for longer/invented words (e.g. "the hair havoc" -> "zaherhavak")
			if (Target.NormalizedText.Len() >= 7 && (w + 2 < WordSpans.Num()))
			{
				const FString Merged3 = SingleWord + WordSpans[w + 1].NormalizedWord + WordSpans[w + 2].NormalizedWord;
				const float Merged3Sim = ScoreTokenAgainstText(Target, Merged3);
				if (Merged3Sim > Best.Similarity)
				{
					Best.Similarity = Merged3Sim;
					Best.StartClusterIdx = WordSpans[w].ClusterStart;
					Best.EndClusterIdx = WordSpans[w + 2].ClusterEnd;
					Best.SpokenSnippet = SingleWord + TEXT(" ") + WordSpans[w + 1].NormalizedWord + TEXT(" ") + WordSpans[w + 2].NormalizedWord;
				}
			}
		}

		return Best;
	}

	// Non-spaced script (Thai / Japanese): sliding grapheme-cluster window over unconsumed tail.
	const int32 SurfaceLen = FVoiceTextNormalizer::SplitGraphemeClusters(Target.NormalizedText).Num();
	const int32 ReadingLen = Target.NormalizedReading.IsEmpty()
		? 0
		: FVoiceTextNormalizer::SplitGraphemeClusters(Target.NormalizedReading).Num();

	auto EvaluateWindowForLength = [&](int32 RefLen)
	{
		if (RefLen <= 0)
		{
			return;
		}
		const int32 MinW = FMath::Max(1, FMath::RoundToInt(0.65f * RefLen));
		const int32 MaxW = FMath::Max(MinW, FMath::RoundToInt(1.45f * RefLen));
		const int32 MaxStart = FMath::Min(AllClusters.Num() - 1, MinClusterCursor + RefLen + 4);

		for (int32 StartC = MinClusterCursor; StartC <= MaxStart; ++StartC)
		{
			const int32 Remaining = AllClusters.Num() - StartC;
			const int32 ClampedMaxW = FMath::Min(MaxW, Remaining);
			for (int32 WinLen = MinW; WinLen <= ClampedMaxW; ++WinLen)
			{
				FString Slice;
				Slice.Reserve(WinLen * 2);
				for (int32 k = 0; k < WinLen; ++k)
				{
					Slice += AllClusters[StartC + k];
				}

				const float Sim = ScoreTokenAgainstText(Target, Slice);
				if (Sim > Best.Similarity || (FMath::IsNearlyEqual(Sim, Best.Similarity) && StartC < Best.StartClusterIdx))
				{
					Best.Similarity = Sim;
					Best.StartClusterIdx = StartC;
					Best.EndClusterIdx = StartC + WinLen;
					Best.SpokenSnippet = MoveTemp(Slice);
				}
			}
		}
	};

	EvaluateWindowForLength(SurfaceLen);
	if (ReadingLen > 0 && ReadingLen != SurfaceLen)
	{
		EvaluateWindowForLength(ReadingLen);
	}

	return Best;
}

float FChantFuzzyTracker::ScoreTokenAgainstText(const FVoiceChantToken& Target, const FString& CandidateNorm) const
{
	float BestSim = FVoiceTextNormalizer::ComputeWeightedSimilarity(
		Target.NormalizedText,
		CandidateNorm,
		LanguageCode,
		Config.ThaiToneMismatchCost);

	if (!Target.NormalizedReading.IsEmpty())
	{
		const float ReadingSim = FVoiceTextNormalizer::ComputeWeightedSimilarity(
			Target.NormalizedReading,
			CandidateNorm,
			LanguageCode,
			Config.ThaiToneMismatchCost);
		BestSim = FMath::Max(BestSim, ReadingSim);
	}

	const int32 TargetClusterCount = FVoiceTextNormalizer::SplitGraphemeClusters(Target.NormalizedText).Num();
	const int32 MinPhoneticClusters = (Target.ScriptKind == EVoiceScriptKind::Thai || Target.ScriptKind == EVoiceScriptKind::Japanese) ? 2 : 3;
	if (Config.bEnablePhoneticMatching && TargetClusterCount >= MinPhoneticClusters)
	{
		const FString TargetPhon = FVoiceTextNormalizer::ComputePhoneticKey(Target.NormalizedText, LanguageCode);
		const FString CandPhon = FVoiceTextNormalizer::ComputePhoneticKey(CandidateNorm, LanguageCode);
		if (!TargetPhon.IsEmpty() && !CandPhon.IsEmpty())
		{
			const float PhonSim = FVoiceTextNormalizer::ComputeWeightedSimilarity(
				TargetPhon,
				CandPhon,
				LanguageCode,
				Config.ThaiToneMismatchCost) * Config.PhoneticMatchWeight;
			BestSim = FMath::Max(BestSim, PhonSim);
		}

		if (!Target.NormalizedReading.IsEmpty())
		{
			const FString ReadingPhon = FVoiceTextNormalizer::ComputePhoneticKey(Target.NormalizedReading, LanguageCode);
			if (!ReadingPhon.IsEmpty() && !CandPhon.IsEmpty())
			{
				const float ReadingPhonSim = FVoiceTextNormalizer::ComputeWeightedSimilarity(
					ReadingPhon,
					CandPhon,
					LanguageCode,
					Config.ThaiToneMismatchCost) * Config.PhoneticMatchWeight;
				BestSim = FMath::Max(BestSim, ReadingPhonSim);
			}
		}
	}

	return BestSim;
}

float FChantFuzzyTracker::GetEffectiveThreshold(EVoiceScriptKind ScriptKind) const
{
	if (ScriptKind == EVoiceScriptKind::Thai)
	{
		return (Config.MatchSimilarityThreshold <= 0.80f)
			? FMath::Clamp(Config.MatchSimilarityThreshold - 0.17f, 0.50f, 0.62f)
			: Config.MatchSimilarityThreshold;
	}

	if (ScriptKind == EVoiceScriptKind::Japanese)
	{
		return (Config.MatchSimilarityThreshold <= 0.80f)
			? FMath::Clamp(Config.MatchSimilarityThreshold - 0.05f, 0.55f, 0.70f)
			: Config.MatchSimilarityThreshold;
	}

	return (Config.MatchSimilarityThreshold <= 0.80f)
		? FMath::Clamp(Config.MatchSimilarityThreshold - 0.03f, 0.60f, 0.72f)
		: Config.MatchSimilarityThreshold;
}

bool FChantFuzzyTracker::TryWholePhraseRescue(const FString& NormTranscript, TArray<FVoiceChantTrackerEvent>& OutEvents)
{
	if (NormTranscript.IsEmpty() || Tokens.Num() == 0)
	{
		return false;
	}

	const EVoiceScriptKind DominantScript = FVoiceTextNormalizer::DetectDominantScript(NormTranscript, LanguageCode);
	const bool bCompactCompare = (DominantScript == EVoiceScriptKind::Thai || DominantScript == EVoiceScriptKind::Japanese);

	auto CompactForCompare = [bCompactCompare](const FString& InStr) -> FString
	{
		return bCompactCompare ? InStr.Replace(TEXT(" "), TEXT("")) : InStr;
	};

	const FString SpokenCmp = CompactForCompare(NormTranscript);
	if (SpokenCmp.IsEmpty())
	{
		return false;
	}

	float BestRescueSim = 0.0f;
	float RequiredSim = 0.80f;

	// 1. Calibrated whole-phrase alias rescue (works across arbitrary Thai/JA/bilingual segmentation).
	if (!FullNormalizedReading.IsEmpty())
	{
		const FString CalibCmp = CompactForCompare(FullNormalizedReading);
		BestRescueSim = FVoiceTextNormalizer::ComputeWeightedSimilarity(
			CalibCmp,
			SpokenCmp,
			LanguageCode,
			Config.ThaiToneMismatchCost);

		if (Config.bEnablePhoneticMatching)
		{
			const FString CalibPhon = FVoiceTextNormalizer::ComputePhoneticKey(CalibCmp, LanguageCode);
			const FString SpokenPhon = FVoiceTextNormalizer::ComputePhoneticKey(SpokenCmp, LanguageCode);
			if (!CalibPhon.IsEmpty() && !SpokenPhon.IsEmpty())
			{
				const float PhonSim = FVoiceTextNormalizer::ComputeWeightedSimilarity(
					CalibPhon,
					SpokenPhon,
					LanguageCode,
					Config.ThaiToneMismatchCost) * Config.PhoneticMatchWeight;
				BestRescueSim = FMath::Max(BestRescueSim, PhonSim);
			}
		}

		RequiredSim = 0.70f;
	}
	else if (Tokens.Num() <= 4)
	{
		// 2. Uncalibrated short-phrase rescue (fixes compound Thai/JA words split differently by ICU vs Whisper).
		FString JoinedTarget;
		for (int32 i = 0; i < Tokens.Num(); ++i)
		{
			if (!bCompactCompare && i > 0)
			{
				JoinedTarget += TEXT(" ");
			}
			JoinedTarget += Tokens[i].NormalizedText;
		}

		if (FVoiceTextNormalizer::SplitGraphemeClusters(JoinedTarget).Num() >= 4)
		{
			BestRescueSim = FVoiceTextNormalizer::ComputeWeightedSimilarity(
				JoinedTarget,
				SpokenCmp,
				LanguageCode,
				Config.ThaiToneMismatchCost);

			if (Config.bEnablePhoneticMatching)
			{
				const FString TargetPhon = FVoiceTextNormalizer::ComputePhoneticKey(JoinedTarget, LanguageCode);
				const FString SpokenPhon = FVoiceTextNormalizer::ComputePhoneticKey(SpokenCmp, LanguageCode);
				if (!TargetPhon.IsEmpty() && !SpokenPhon.IsEmpty())
				{
					const float PhonSim = FVoiceTextNormalizer::ComputeWeightedSimilarity(
						TargetPhon,
						SpokenPhon,
						LanguageCode,
						Config.ThaiToneMismatchCost) * Config.PhoneticMatchWeight;
					BestRescueSim = FMath::Max(BestRescueSim, PhonSim);
				}
			}

			RequiredSim = 0.80f;
		}
	}

	if (BestRescueSim < RequiredSim)
	{
		return false;
	}

	FailureCount = 0;
	CurrentSpellPower = Config.BaseSpellPower;
	CreditedUniqueTokens.Reset();
	MatchedCount = 0;

	for (int32 i = 0; i < Tokens.Num(); ++i)
	{
		FVoiceChantToken& Tok = Tokens[i];
		const bool bWasCorrect = (Tok.State == EVoiceTokenState::Correct);
		const float TokenSim = bWasCorrect ? FMath::Max(Tok.MatchedSimilarity, BestRescueSim) : BestRescueSim;
		Tok.State = EVoiceTokenState::Correct;
		Tok.MatchedSimilarity = TokenSim;
		if (Tok.MatchedSpokenSnippet.IsEmpty())
		{
			Tok.MatchedSpokenSnippet = NormTranscript;
		}

		++MatchedCount;
		ApplyMatchedPowerBonus(Tok, TokenSim);

		if (!bWasCorrect)
		{
			FVoiceChantTrackerEvent MatchEvent;
			MatchEvent.EventType = EVoiceChantEventType::WordMatched;
			MatchEvent.TokenIndex = i;
			MatchEvent.TokenText = Tok.DisplayText;
			MatchEvent.SpokenSnippet = Tok.MatchedSpokenSnippet;
			MatchEvent.Similarity = TokenSim;
			MatchEvent.CurrentSpellPower = FMath::Clamp(CurrentSpellPower, Config.MinSpellPower, Config.MaxSpellPower);
			MatchEvent.AccuracyRatio = GetAccuracyRatio();
			MatchEvent.TotalFailures = 0;
			OutEvents.Add(MoveTemp(MatchEvent));
		}
	}

	CommittedTargetIdx = Tokens.Num();
	FinalizeResolution(false, OutEvents);
	return true;
}

void FChantFuzzyTracker::ApplyUnorderedPartialMatches(
	const TArray<FSpokenWordSpan>& WordSpans,
	const TArray<FString>& AllClusters,
	TArray<FVoiceChantTrackerEvent>& OutEvents,
	int32 MaxTokenExclusive)
{
	const int32 TokenLimit = (MaxTokenExclusive != INDEX_NONE) ? FMath::Min(MaxTokenExclusive, Tokens.Num()) : Tokens.Num();
	for (int32 Idx = 0; Idx < TokenLimit; ++Idx)
	{
		FVoiceChantToken& Tok = Tokens[Idx];
		if (Tok.State == EVoiceTokenState::Correct)
		{
			continue;
		}

		const float Threshold = GetEffectiveThreshold(Tok.ScriptKind);
		const FCandidateMatch Match = FindBestMatchForToken(Tok, WordSpans, AllClusters, 0);
		if (Match.Similarity >= Threshold)
		{
			if (Tok.State == EVoiceTokenState::Wrong)
			{
				FailureCount = FMath::Max(0, FailureCount - 1);
			}

			Tok.State = EVoiceTokenState::Correct;
			Tok.MatchedSimilarity = Match.Similarity;
			Tok.MatchedSpokenSnippet = Match.SpokenSnippet;

			++MatchedCount;
			ApplyMatchedPowerBonus(Tok, Match.Similarity);

			FVoiceChantTrackerEvent MatchEvent;
			MatchEvent.EventType = EVoiceChantEventType::WordMatched;
			MatchEvent.TokenIndex = Idx;
			MatchEvent.TokenText = Tok.DisplayText;
			MatchEvent.SpokenSnippet = Match.SpokenSnippet;
			MatchEvent.Similarity = Match.Similarity;
			MatchEvent.CurrentSpellPower = FMath::Clamp(CurrentSpellPower, Config.MinSpellPower, Config.MaxSpellPower);
			MatchEvent.AccuracyRatio = GetAccuracyRatio();
			MatchEvent.TotalFailures = FailureCount;
			OutEvents.Add(MoveTemp(MatchEvent));
		}
	}

	while (CommittedTargetIdx < Tokens.Num() && Tokens[CommittedTargetIdx].State == EVoiceTokenState::Correct)
	{
		++CommittedTargetIdx;
	}
}

void FChantFuzzyTracker::ApplyMatchedPowerBonus(const FVoiceChantToken& Token, float Similarity)
{
	const int32 GraphemeCount = FVoiceTextNormalizer::SplitGraphemeClusters(Token.NormalizedText).Num();
	if (GraphemeCount < Config.MinGraphemesForPowerBonus)
	{
		return;
	}

	if (Config.bUniqueTokensOnlyForPowerBonus)
	{
		if (CreditedUniqueTokens.Contains(Token.NormalizedText))
		{
			return;
		}
		CreditedUniqueTokens.Add(Token.NormalizedText);
	}

	CurrentSpellPower += Config.PowerScalePerMatchedWord * Similarity;
}

void FChantFuzzyTracker::FinalizeResolution(bool bForceFizzle, TArray<FVoiceChantTrackerEvent>& OutEvents)
{
	bIsTerminated = true;
	CurrentSpellPower = FMath::Clamp(CurrentSpellPower, Config.MinSpellPower, Config.MaxSpellPower);

	const float Accuracy = GetAccuracyRatio();
	const bool bMistakeBudgetOk = !Config.bFizzleOnMaxMistakes || (FailureCount <= Config.MaxAllowedMistakes);
	const int32 RequiredKeywords = FMath::Min(FMath::Max(1, Config.MinKeywordsToPartialCast), FMath::Max(1, Tokens.Num()));
	bSucceeded = !bForceFizzle
		&& bMistakeBudgetOk
		&& (MatchedCount > 0)
		&& ((Accuracy >= Config.MinCompletionRatio) || (MatchedCount >= RequiredKeywords && Tokens.Num() <= 4));

	FVoiceChantTrackerEvent TerminalEvent;
	TerminalEvent.EventType = bSucceeded ? EVoiceChantEventType::ChantCompleted : EVoiceChantEventType::ChantFizzled;
	TerminalEvent.TokenIndex = INDEX_NONE;
	TerminalEvent.CurrentSpellPower = CurrentSpellPower;
	TerminalEvent.AccuracyRatio = Accuracy;
	TerminalEvent.TotalFailures = FailureCount;
	TerminalEvent.bSucceeded = bSucceeded;
	OutEvents.Add(MoveTemp(TerminalEvent));
}

FString FChantFuzzyTracker::FormatDebugStatusString() const
{
	if (Tokens.Num() == 0)
	{
		return TEXT("<no active test chant>");
	}

	FString Result;
	for (int32 i = 0; i < Tokens.Num(); ++i)
	{
		const FVoiceChantToken& Tok = Tokens[i];
		const TCHAR* Tag = TEXT("..");
		switch (Tok.State)
		{
		case EVoiceTokenState::Correct: Tag = TEXT("OK"); break;
		case EVoiceTokenState::Wrong: Tag = TEXT("FAIL"); break;
		case EVoiceTokenState::InProgress: Tag = TEXT(">>"); break;
		case EVoiceTokenState::Pending:
		default: Tag = TEXT(".."); break;
		}

		if (i > 0)
		{
			Result += TEXT(" ");
		}
		Result += FString::Printf(TEXT("[%s]%s"), Tag, *Tok.DisplayText);
	}

	const TCHAR* StateStr = bIsTerminated ? (bSucceeded ? TEXT("CAST!") : TEXT("FIZZLED")) : TEXT("CHANTING");
	Result += FString::Printf(
		TEXT(" | %s | Power: %.2fx | Fails: %d/%d"),
		StateStr,
		CurrentSpellPower,
		FailureCount,
		Config.MaxAllowedMistakes);

	return Result;
}
