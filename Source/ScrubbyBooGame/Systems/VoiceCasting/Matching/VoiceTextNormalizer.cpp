// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/Matching/VoiceTextNormalizer.h"

#include "Internationalization/BreakIterator.h"
#include "Internationalization/IBreakIterator.h"

namespace
{
	bool IsThaiChar(TCHAR Ch)
	{
		return Ch >= 0x0E00 && Ch <= 0x0E7F;
	}

	bool IsJapaneseOrCjkChar(TCHAR Ch)
	{
		return (Ch >= 0x3040 && Ch <= 0x309F)  // Hiragana
			|| (Ch >= 0x30A0 && Ch <= 0x30FF)  // Katakana
			|| (Ch >= 0x31F0 && Ch <= 0x31FF)  // Katakana Phonetic Extensions
			|| (Ch >= 0xFF66 && Ch <= 0xFF9F)  // Half-width Katakana
			|| (Ch >= 0x4E00 && Ch <= 0x9FFF)  // CJK Unified Ideographs (Kanji)
			|| (Ch >= 0x3400 && Ch <= 0x4DBF); // CJK Extension A
	}

	bool IsThaiToneOrKaranMark(TCHAR Ch)
	{
		// Mai Ek (0E48), Mai Tho (0E49), Mai Tri (0E4A), Mai Chattawa (0E4B), Thanthakhat/Karan (0E4C)
		return Ch >= 0x0E48 && Ch <= 0x0E4C;
	}

	TCHAR ConvertHalfWidthKatakanaToHiragana(TCHAR Ch)
	{
		// Basic half-width katakana map (U+FF66..U+FF9D -> Hiragana equivalents).
		static const TCHAR MapTable[] = {
			0x3092, // FF66 ｦ -> を
			0x3041, 0x3043, 0x3045, 0x3047, 0x3049, // FF67..FF6B ｧｨｩｪｫ -> ぁぃぅぇぉ
			0x3083, 0x3085, 0x3087, // FF6C..FF6E ｬｭｮ -> ゃゅょ
			0x3063, // FF6F ｯ -> っ
			0x30FC, // FF70 ｰ -> ー
			0x3042, 0x3044, 0x3046, 0x3048, 0x304A, // FF71..FF75 ｱｲｳｴｵ
			0x304B, 0x304D, 0x304F, 0x3051, 0x3053, // FF76..FF7A ｶｷｸｹｺ
			0x3055, 0x3057, 0x3059, 0x305B, 0x305D, // FF7B..FF7F ｻｼｽｾｿ
			0x305F, 0x3061, 0x3064, 0x3066, 0x3068, // FF80..FF84 ﾀﾁﾂﾃﾄ
			0x306A, 0x306B, 0x306C, 0x306D, 0x306E, // FF85..FF89 ﾅﾆﾇﾈﾉ
			0x306F, 0x3072, 0x3075, 0x3078, 0x307B, // FF8A..FF8E ﾊﾋﾌﾍﾎ
			0x307E, 0x307F, 0x3080, 0x3081, 0x3082, // FF8F..FF93 ﾏﾐﾑﾒﾓ
			0x3084, 0x3086, 0x3088, // FF94..FF96 ﾔﾕﾖ
			0x3089, 0x308A, 0x308B, 0x308C, 0x308D, // FF97..FF9B ﾗﾘﾙﾚﾛ
			0x308F, // FF9C ﾜ -> わ
			0x3093  // FF9D ﾝ -> ん
		};
		if (Ch >= 0xFF66 && Ch <= 0xFF9D)
		{
			return MapTable[Ch - 0xFF66];
		}
		return Ch;
	}

	TCHAR NormalizeJapaneseSmallKana(TCHAR Ch)
	{
		switch (Ch)
		{
		case 0x3041: return 0x3042; // ぁ -> あ
		case 0x3043: return 0x3044; // ぃ -> い
		case 0x3045: return 0x3046; // ぅ -> う
		case 0x3047: return 0x3048; // ぇ -> え
		case 0x3049: return 0x304A; // ぉ -> お
		case 0x3063: return 0x3064; // っ -> つ
		case 0x3083: return 0x3084; // ゃ -> や
		case 0x3085: return 0x3086; // ゅ -> ゆ
		case 0x3087: return 0x3088; // ょ -> よ
		case 0x308E: return 0x308F; // ゎ -> わ
		default: return Ch;
		}
	}

	void AppendScriptRunTokens(
		const FString& RunText,
		EVoiceScriptKind ScriptKind,
		const FString& LanguageCode,
		TArray<FString>& OutDisplayTokens,
		TArray<EVoiceScriptKind>& OutScripts)
	{
		if (RunText.IsEmpty())
		{
			return;
		}

		if (ScriptKind == EVoiceScriptKind::Latin || ScriptKind == EVoiceScriptKind::Other)
		{
			TArray<FString> Parts;
			RunText.ParseIntoArrayWS(Parts);
			for (const FString& Part : Parts)
			{
				const FString Norm = FVoiceTextNormalizer::NormalizeString(Part, LanguageCode);
				if (!Norm.IsEmpty())
				{
					OutDisplayTokens.Add(Part);
					OutScripts.Add(ScriptKind);
				}
			}
			return;
		}

		// Non-spaced scripts (Thai / Japanese): use UE5 ICU word boundary iterator.
		TSharedRef<IBreakIterator> WordIter = FBreakIterator::CreateWordBreakIterator();
		WordIter->SetString(RunText);

		int32 PrevIdx = WordIter->ResetToBeginning();
		int32 NextIdx = WordIter->MoveToNext();
		while (NextIdx != INDEX_NONE)
		{
			if (NextIdx > PrevIdx)
			{
				FString Slice = RunText.Mid(PrevIdx, NextIdx - PrevIdx);
				Slice.TrimStartAndEndInline();
				const FString Norm = FVoiceTextNormalizer::NormalizeString(Slice, LanguageCode);
				if (!Norm.IsEmpty())
				{
					// If ICU leaves a Japanese Kanji+Kana phrase unsplit (e.g. "紅蓮の炎"), split at Kanji<->Kana boundaries.
					TArray<FString> SubSlices;
					if (ScriptKind == EVoiceScriptKind::Japanese && Slice.Len() >= 3)
					{
						auto IsKanji = [](TCHAR C) { return (C >= 0x4E00 && C <= 0x9FFF) || (C >= 0x3400 && C <= 0x4DBF); };
						FString CurrSub;
						bool bPrevKanji = IsKanji(Slice[0]);
						CurrSub.AppendChar(Slice[0]);
						for (int32 c = 1; c < Slice.Len(); ++c)
						{
							const bool bCurKanji = IsKanji(Slice[c]);
							if (bCurKanji != bPrevKanji)
							{
								SubSlices.Add(MoveTemp(CurrSub));
								CurrSub.Reset();
								bPrevKanji = bCurKanji;
							}
							CurrSub.AppendChar(Slice[c]);
						}
						if (!CurrSub.IsEmpty())
						{
							SubSlices.Add(MoveTemp(CurrSub));
						}
					}
					else
					{
						SubSlices.Add(MoveTemp(Slice));
					}

					for (FString& PartSlice : SubSlices)
					{
						if (FVoiceTextNormalizer::NormalizeString(PartSlice, LanguageCode).IsEmpty())
						{
							continue;
						}
						// Subdivide unusually long unrecognized fantasy runs (>10 graphemes) into ~4-grapheme chunks.
						TArray<FString> Clusters = FVoiceTextNormalizer::SplitGraphemeClusters(PartSlice);
						if (Clusters.Num() > 10)
						{
							constexpr int32 ChunkSize = 4;
							for (int32 Start = 0; Start < Clusters.Num(); Start += ChunkSize)
							{
								const int32 End = FMath::Min(Start + ChunkSize, Clusters.Num());
								FString SubChunk;
								for (int32 k = Start; k < End; ++k)
								{
									SubChunk += Clusters[k];
								}
								if (!FVoiceTextNormalizer::NormalizeString(SubChunk, LanguageCode).IsEmpty())
								{
									OutDisplayTokens.Add(MoveTemp(SubChunk));
									OutScripts.Add(ScriptKind);
								}
							}
						}
						else
						{
							OutDisplayTokens.Add(MoveTemp(PartSlice));
							OutScripts.Add(ScriptKind);
						}
					}
				}
			}
			PrevIdx = NextIdx;
			NextIdx = WordIter->MoveToNext();
		}
	}
}

EVoiceScriptKind FVoiceTextNormalizer::DetectCharScript(TCHAR Ch)
{
	if (IsThaiChar(Ch))
	{
		return EVoiceScriptKind::Thai;
	}
	if (IsJapaneseOrCjkChar(Ch))
	{
		return EVoiceScriptKind::Japanese;
	}
	if ((Ch >= TEXT('A') && Ch <= TEXT('Z')) || (Ch >= TEXT('a') && Ch <= TEXT('z')) || (Ch >= TEXT('0') && Ch <= TEXT('9')))
	{
		return EVoiceScriptKind::Latin;
	}
	return EVoiceScriptKind::Other;
}

EVoiceScriptKind FVoiceTextNormalizer::DetectDominantScript(const FString& Text, const FString& LanguageHint)
{
	int32 ThaiCount = 0;
	int32 JaCount = 0;
	int32 LatinCount = 0;

	for (TCHAR Ch : Text)
	{
		switch (DetectCharScript(Ch))
		{
		case EVoiceScriptKind::Thai: ++ThaiCount; break;
		case EVoiceScriptKind::Japanese: ++JaCount; break;
		case EVoiceScriptKind::Latin: ++LatinCount; break;
		default: break;
		}
	}

	if (ThaiCount > 0 && ThaiCount >= JaCount && ThaiCount >= LatinCount)
	{
		return EVoiceScriptKind::Thai;
	}
	if (JaCount > 0 && JaCount >= ThaiCount && JaCount >= LatinCount)
	{
		return EVoiceScriptKind::Japanese;
	}
	if (LatinCount > 0)
	{
		return EVoiceScriptKind::Latin;
	}

	if (LanguageHint.StartsWith(TEXT("th"), ESearchCase::IgnoreCase))
	{
		return EVoiceScriptKind::Thai;
	}
	if (LanguageHint.StartsWith(TEXT("ja"), ESearchCase::IgnoreCase))
	{
		return EVoiceScriptKind::Japanese;
	}
	return EVoiceScriptKind::Latin;
}

bool FVoiceTextNormalizer::IsZeroWidthOrControl(TCHAR Ch)
{
	return Ch == 0x200B || Ch == 0x200C || Ch == 0x200D || Ch == 0xFEFF || (Ch < 0x0020 && !FChar::IsWhitespace(Ch));
}

bool FVoiceTextNormalizer::IsStrippablePunctuation(TCHAR Ch)
{
	if (FChar::IsPunct(Ch))
	{
		return true;
	}

	switch (Ch)
	{
	case 0x3001: // 、
	case 0x3002: // 。
	case 0x300C: // 「
	case 0x300D: // 」
	case 0x300E: // 『
	case 0x300F: // 』
	case 0x3010: // 【
	case 0x3011: // 】
	case 0x30FB: // ・
	case 0xFF01: // ！
	case 0xFF08: // （
	case 0xFF09: // ）
	case 0xFF0C: // ，
	case 0xFF0E: // ．
	case 0xFF1F: // ？
	case 0x0E2F: // ฯ
	case 0x0E46: // ๆ (keep or strip? keep ๆ unless punctuation; 0E4F/0E5A/0E5B are punctuation)
		return Ch != 0x0E46;
	case 0x0E4F: // ๏
	case 0x0E5A: // ๚
	case 0x0E5B: // ๛
		return true;
	default:
		return false;
	}
}

FString FVoiceTextNormalizer::NormalizeString(const FString& Input, const FString& /*LanguageCode*/)
{
	if (Input.IsEmpty())
	{
		return FString();
	}

	FString Out;
	Out.Reserve(Input.Len());
	bool bPrevWasSpace = true;

	for (int32 i = 0; i < Input.Len(); ++i)
	{
		TCHAR Ch = Input[i];
		if (IsZeroWidthOrControl(Ch))
		{
			continue;
		}

		// Full-width space -> ASCII space
		if (Ch == 0x3000)
		{
			Ch = TEXT(' ');
		}
		// Full-width ASCII variants (!..~) -> half-width ASCII
		else if (Ch >= 0xFF01 && Ch <= 0xFF5E)
		{
			Ch = static_cast<TCHAR>(Ch - 0xFEE0);
		}
		// Full-width Katakana (ァ..ヶ) -> Hiragana (ぁ..ゖ)
		else if (Ch >= 0x30A1 && Ch <= 0x30F6)
		{
			Ch = static_cast<TCHAR>(Ch - 0x0060);
		}
		// Half-width Katakana -> Hiragana (handle voiced dakuten / handakuten marks)
		else if (Ch >= 0xFF66 && Ch <= 0xFF9D)
		{
			TCHAR BaseHira = ConvertHalfWidthKatakanaToHiragana(Ch);
			if (i + 1 < Input.Len())
			{
				if (Input[i + 1] == 0xFF9E) // ﾞ dakuten (+1)
				{
					BaseHira = static_cast<TCHAR>(BaseHira + 1);
					++i;
				}
				else if (Input[i + 1] == 0xFF9F) // ﾟ handakuten (+2 for ha-row)
				{
					BaseHira = static_cast<TCHAR>(BaseHira + 2);
					++i;
				}
			}
			Ch = BaseHira;
		}
		// Thai common double-sara-e typo: เ + เ -> แ
		else if (Ch == 0x0E40 && (i + 1 < Input.Len()) && Input[i + 1] == 0x0E40)
		{
			Ch = 0x0E41;
			++i;
		}
		// Thai decomposed sara-am: ํ + า -> ำ
		else if (Ch == 0x0E4D && (i + 1 < Input.Len()) && Input[i + 1] == 0x0E32)
		{
			Ch = 0x0E33;
			++i;
		}

		if (FChar::IsWhitespace(Ch))
		{
			if (!bPrevWasSpace)
			{
				Out.AppendChar(TEXT(' '));
				bPrevWasSpace = true;
			}
			continue;
		}

		// Strip apostrophes inside English contractions cleanly without inserting a space.
		if (Ch == TEXT('\'') || Ch == 0x2019)
		{
			continue;
		}

		if (IsStrippablePunctuation(Ch))
		{
			// Turn word-separating dashes/sentence punctuation into spaces so "existence—his" / "existence.His" split cleanly.
			const bool bWordSeparatorPunct = (Ch == TEXT('-') || Ch == 0x2013 || Ch == 0x2014
				|| Ch == TEXT('/') || Ch == TEXT('.') || Ch == TEXT(',') || Ch == TEXT(';')
				|| Ch == TEXT(':') || Ch == TEXT('!') || Ch == TEXT('?'));
			if (bWordSeparatorPunct && !bPrevWasSpace && !Out.IsEmpty())
			{
				Out.AppendChar(TEXT(' '));
				bPrevWasSpace = true;
			}
			continue;
		}

		if (Ch >= TEXT('A') && Ch <= TEXT('Z'))
		{
			Ch = FChar::ToLower(Ch);
		}

		Out.AppendChar(Ch);
		bPrevWasSpace = false;
	}

	Out.TrimStartAndEndInline();

	// Normalize standalone number words ("three" -> "3", "สาม" -> "3") per whitespace-delimited token.
	if (!Out.IsEmpty())
	{
		TArray<FString> Parts;
		Out.ParseIntoArrayWS(Parts);
		if (Parts.Num() > 0)
		{
			for (FString& Part : Parts)
			{
				Part = NormalizeStandaloneNumberToken(Part, TEXT(""));
			}
			Out = FString::Join(Parts, TEXT(" "));
		}
	}
	return Out;
}

TArray<FString> FVoiceTextNormalizer::SplitGraphemeClusters(const FString& Text)
{
	TArray<FString> Clusters;
	if (Text.IsEmpty())
	{
		return Clusters;
	}

	TSharedRef<IBreakIterator> CharIter = FBreakIterator::CreateCharacterBoundaryIterator();
	CharIter->SetString(Text);

	int32 PrevIdx = CharIter->ResetToBeginning();
	int32 NextIdx = CharIter->MoveToNext();
	while (NextIdx != INDEX_NONE)
	{
		if (NextIdx > PrevIdx)
		{
			Clusters.Add(Text.Mid(PrevIdx, NextIdx - PrevIdx));
		}
		PrevIdx = NextIdx;
		NextIdx = CharIter->MoveToNext();
	}

	if (Clusters.Num() == 0)
	{
		for (int32 i = 0; i < Text.Len(); ++i)
		{
			Clusters.Add(Text.Mid(i, 1));
		}
	}

	return Clusters;
}

TArray<FVoiceChantToken> FVoiceTextNormalizer::TokenizeIncantation(
	const FString& RawText,
	const FString& LanguageCode,
	const FString& OptionalReadingHint)
{
	TArray<FVoiceChantToken> Tokens;
	const FString Trimmed = RawText.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return Tokens;
	}

	TArray<FString> DisplayTokens;
	TArray<EVoiceScriptKind> TokenScripts;

	// Partition mixed-script strings into contiguous script runs so EN + TH/JA incantations tokenize cleanly.
	FString CurrentRun;
	EVoiceScriptKind CurrentScript = EVoiceScriptKind::Other;

	auto FlushRun = [&]()
	{
		if (!CurrentRun.IsEmpty())
		{
			AppendScriptRunTokens(CurrentRun, CurrentScript, LanguageCode, DisplayTokens, TokenScripts);
			CurrentRun.Reset();
		}
	};

	for (int32 i = 0; i < Trimmed.Len(); ++i)
	{
		const TCHAR Ch = Trimmed[i];
		if (IsZeroWidthOrControl(Ch))
		{
			continue;
		}

		EVoiceScriptKind CharScript = DetectCharScript(Ch);
		if (CharScript == EVoiceScriptKind::Other)
		{
			// Keep spaces/punctuation attached to the active run so words split naturally.
			if (FChar::IsWhitespace(Ch) && (CurrentScript == EVoiceScriptKind::Thai || CurrentScript == EVoiceScriptKind::Japanese))
			{
				FlushRun();
				CurrentScript = EVoiceScriptKind::Other;
			}
			else
			{
				CurrentRun.AppendChar(Ch);
			}
			continue;
		}

		if (CurrentRun.IsEmpty() || CurrentScript == EVoiceScriptKind::Other)
		{
			CurrentScript = CharScript;
			CurrentRun.AppendChar(Ch);
		}
		else if (CharScript != CurrentScript)
		{
			FlushRun();
			CurrentScript = CharScript;
			CurrentRun.AppendChar(Ch);
		}
		else
		{
			CurrentRun.AppendChar(Ch);
		}
	}
	FlushRun();

	// Optional phonetic reading alignment (e.g., Hiragana reading for Japanese Kanji incantations).
	TArray<FString> ReadingTokenNorms;
	const FString NormReadingFull = NormalizeString(OptionalReadingHint, LanguageCode);
	if (!OptionalReadingHint.IsEmpty() && !NormReadingFull.IsEmpty())
	{
		TArray<FString> RawReadingParts;
		OptionalReadingHint.ParseIntoArrayWS(RawReadingParts);
		if (RawReadingParts.Num() == DisplayTokens.Num())
		{
			for (const FString& Part : RawReadingParts)
			{
				ReadingTokenNorms.Add(NormalizeString(Part, LanguageCode));
			}
		}
		else
		{
			TArray<FVoiceChantToken> ReadingSubTokens = TokenizeIncantation(OptionalReadingHint, LanguageCode, TEXT(""));
			if (ReadingSubTokens.Num() == DisplayTokens.Num())
			{
				for (const FVoiceChantToken& Sub : ReadingSubTokens)
				{
					ReadingTokenNorms.Add(Sub.NormalizedText);
				}
			}
		}
	}

	Tokens.Reserve(DisplayTokens.Num());
	int32 TotalNormClusters = 0;
	for (const FString& Disp : DisplayTokens)
	{
		TotalNormClusters += FMath::Max(1, SplitGraphemeClusters(NormalizeString(Disp, LanguageCode)).Num());
	}

	TArray<FString> FullReadingClusters = (!NormReadingFull.IsEmpty() && ReadingTokenNorms.Num() != DisplayTokens.Num())
		? SplitGraphemeClusters(NormReadingFull.Replace(TEXT(" "), TEXT("")))
		: TArray<FString>();

	int32 ReadingClusterCursor = 0;
	for (int32 Idx = 0; Idx < DisplayTokens.Num(); ++Idx)
	{
		FVoiceChantToken Token;
		Token.Index = Idx;
		Token.DisplayText = DisplayTokens[Idx];
		Token.NormalizedText = NormalizeString(DisplayTokens[Idx], LanguageCode);
		Token.ScriptKind = TokenScripts[Idx];
		Token.State = EVoiceTokenState::Pending;

		if (ReadingTokenNorms.IsValidIndex(Idx))
		{
			Token.NormalizedReading = ReadingTokenNorms[Idx];
		}
		else if (FullReadingClusters.Num() > 0 && TotalNormClusters > 0)
		{
			// Proportional fallback slice when reading isn't space-aligned 1:1 with tokens.
			const int32 TokenClusters = FMath::Max(1, SplitGraphemeClusters(Token.NormalizedText).Num());
			const int32 Share = (Idx == DisplayTokens.Num() - 1)
				? (FullReadingClusters.Num() - ReadingClusterCursor)
				: FMath::Max(1, FMath::RoundToInt(static_cast<float>(TokenClusters) / static_cast<float>(TotalNormClusters) * FullReadingClusters.Num()));
			const int32 EndIdx = FMath::Min(ReadingClusterCursor + Share, FullReadingClusters.Num());
			for (int32 c = ReadingClusterCursor; c < EndIdx; ++c)
			{
				Token.NormalizedReading += FullReadingClusters[c];
			}
			ReadingClusterCursor = EndIdx;
		}

		if (!Token.NormalizedText.IsEmpty())
		{
			Tokens.Add(MoveTemp(Token));
		}
	}

	for (int32 i = 0; i < Tokens.Num(); ++i)
	{
		Tokens[i].Index = i;
	}

	return Tokens;
}

TArray<FString> FVoiceTextNormalizer::TokenizeSpokenWords(const FString& NormalizedTranscript)
{
	TArray<FString> Words;
	if (!NormalizedTranscript.IsEmpty())
	{
		NormalizedTranscript.ParseIntoArrayWS(Words);
	}
	return Words;
}

FString FVoiceTextNormalizer::StripThaiToneMarks(const FString& Cluster)
{
	FString Stripped;
	Stripped.Reserve(Cluster.Len());
	for (TCHAR Ch : Cluster)
	{
		if (!IsThaiToneOrKaranMark(Ch))
		{
			Stripped.AppendChar(Ch);
		}
	}
	return Stripped;
}

bool FVoiceTextNormalizer::AreJapaneseSmallAndLargeKanaEquivalent(const FString& ClusterA, const FString& ClusterB)
{
	if (ClusterA.Len() != 1 || ClusterB.Len() != 1)
	{
		return false;
	}
	return NormalizeJapaneseSmallKana(ClusterA[0]) == NormalizeJapaneseSmallKana(ClusterB[0]);
}

float FVoiceTextNormalizer::ComputeClusterEditCost(
	const FString& ClusterA,
	const FString& ClusterB,
	EVoiceScriptKind ScriptKind,
	float ThaiToneMismatchCost)
{
	if (ClusterA == ClusterB)
	{
		return 0.0f;
	}

	if (ScriptKind == EVoiceScriptKind::Thai || (!ClusterA.IsEmpty() && IsThaiChar(ClusterA[0])))
	{
		if (StripThaiToneMarks(ClusterA) == StripThaiToneMarks(ClusterB))
		{
			return FMath::Clamp(ThaiToneMismatchCost, 0.0f, 1.0f);
		}
	}

	if (ScriptKind == EVoiceScriptKind::Japanese || (!ClusterA.IsEmpty() && IsJapaneseOrCjkChar(ClusterA[0])))
	{
		if (AreJapaneseSmallAndLargeKanaEquivalent(ClusterA, ClusterB))
		{
			return 0.25f;
		}
	}

	return 1.0f;
}

float FVoiceTextNormalizer::ComputeWeightedSimilarity(
	const FString& TargetNormalized,
	const FString& SpokenNormalized,
	const FString& LanguageCode,
	float ThaiToneMismatchCost)
{
	if (TargetNormalized.IsEmpty() && SpokenNormalized.IsEmpty())
	{
		return 1.0f;
	}
	if (TargetNormalized.IsEmpty() || SpokenNormalized.IsEmpty())
	{
		return 0.0f;
	}
	if (TargetNormalized == SpokenNormalized)
	{
		return 1.0f;
	}

	const EVoiceScriptKind ScriptKind = DetectDominantScript(TargetNormalized, LanguageCode);
	const TArray<FString> ClustersA = SplitGraphemeClusters(TargetNormalized);
	const TArray<FString> ClustersB = SplitGraphemeClusters(SpokenNormalized);

	const int32 M = ClustersA.Num();
	const int32 N = ClustersB.Num();
	if (M == 0 || N == 0)
	{
		return 0.0f;
	}

	TArray<float> PrevRow;
	TArray<float> CurrRow;
	PrevRow.SetNumUninitialized(N + 1);
	CurrRow.SetNumUninitialized(N + 1);

	for (int32 j = 0; j <= N; ++j)
	{
		PrevRow[j] = static_cast<float>(j);
	}

	for (int32 i = 1; i <= M; ++i)
	{
		CurrRow[0] = static_cast<float>(i);
		for (int32 j = 1; j <= N; ++j)
		{
			const float DelCost = PrevRow[j] + 1.0f;
			const float InsCost = CurrRow[j - 1] + 1.0f;
			const float SubCost = PrevRow[j - 1] + ComputeClusterEditCost(ClustersA[i - 1], ClustersB[j - 1], ScriptKind, ThaiToneMismatchCost);
			CurrRow[j] = FMath::Min3(DelCost, InsCost, SubCost);
		}
		Swap(PrevRow, CurrRow);
	}

	const float Distance = PrevRow[N];
	const float MaxLen = static_cast<float>(FMath::Max(M, N));
	return FMath::Clamp(1.0f - (Distance / MaxLen), 0.0f, 1.0f);
}

float FVoiceTextNormalizer::ComputePrefixSimilarity(
	const FString& TargetNormalized,
	const FString& PartialSpokenNormalized,
	const FString& LanguageCode,
	float ThaiToneMismatchCost)
{
	if (TargetNormalized.IsEmpty() || PartialSpokenNormalized.IsEmpty())
	{
		return 0.0f;
	}

	const TArray<FString> TargetClusters = SplitGraphemeClusters(TargetNormalized);
	const TArray<FString> SpokenClusters = SplitGraphemeClusters(PartialSpokenNormalized);
	if (TargetClusters.Num() == 0 || SpokenClusters.Num() == 0)
	{
		return 0.0f;
	}

	const int32 PrefixLen = FMath::Min(TargetClusters.Num(), SpokenClusters.Num());
	FString TargetPrefix;
	for (int32 i = 0; i < PrefixLen; ++i)
	{
		TargetPrefix += TargetClusters[i];
	}

	return ComputeWeightedSimilarity(TargetPrefix, PartialSpokenNormalized, LanguageCode, ThaiToneMismatchCost);
}

FString FVoiceTextNormalizer::NormalizeStandaloneNumberToken(const FString& Token, const FString& /*LanguageCode*/)
{
	if (Token == TEXT("zero") || Token == TEXT("ศูนย์") || Token == TEXT("ぜろ") || Token == TEXT("れい") || Token == TEXT("零") || Token == TEXT("〇")) return TEXT("0");
	if (Token == TEXT("one") || Token == TEXT("หนึ่ง") || Token == TEXT("一") || Token == TEXT("いち")) return TEXT("1");
	if (Token == TEXT("two") || Token == TEXT("สอง") || Token == TEXT("二")) return TEXT("2");
	if (Token == TEXT("three") || Token == TEXT("สาม") || Token == TEXT("三") || Token == TEXT("さん")) return TEXT("3");
	if (Token == TEXT("four") || Token == TEXT("สี่") || Token == TEXT("四") || Token == TEXT("よん")) return TEXT("4");
	if (Token == TEXT("five") || Token == TEXT("ห้า") || Token == TEXT("五") || Token == TEXT("ご")) return TEXT("5");
	if (Token == TEXT("six") || Token == TEXT("หก") || Token == TEXT("六") || Token == TEXT("ろく")) return TEXT("6");
	if (Token == TEXT("seven") || Token == TEXT("เจ็ด") || Token == TEXT("七") || Token == TEXT("なな")) return TEXT("7");
	if (Token == TEXT("eight") || Token == TEXT("แปด") || Token == TEXT("八") || Token == TEXT("はち")) return TEXT("8");
	if (Token == TEXT("nine") || Token == TEXT("เก้า") || Token == TEXT("九") || Token == TEXT("きゅう")) return TEXT("9");
	if (Token == TEXT("ten") || Token == TEXT("สิบ") || Token == TEXT("十") || Token == TEXT("じゅう")) return TEXT("10");
	return Token;
}

FString FVoiceTextNormalizer::ComputePhoneticKey(const FString& NormalizedText, const FString& LanguageCode)
{
	if (NormalizedText.IsEmpty())
	{
		return FString();
	}

	const EVoiceScriptKind Script = DetectDominantScript(NormalizedText, LanguageCode);
	FString Key;
	Key.Reserve(NormalizedText.Len());

	if (Script == EVoiceScriptKind::Latin)
	{
		auto IsVowel = [](TCHAR C) { return C == 'a' || C == 'e' || C == 'i' || C == 'o' || C == 'u' || C == 'y'; };
		TCHAR LastOut = 0;
		auto AppendCollapsed = [&](TCHAR C)
		{
			if (C != LastOut)
			{
				Key.AppendChar(C);
				LastOut = C;
			}
		};

		for (int32 i = 0; i < NormalizedText.Len(); ++i)
		{
			const TCHAR C = NormalizedText[i];
			if (FChar::IsWhitespace(C))
			{
				continue;
			}
			if (C >= '0' && C <= '9')
			{
				AppendCollapsed(C);
				continue;
			}

			const TCHAR Next = (i + 1 < NormalizedText.Len()) ? NormalizedText[i + 1] : 0;

			// Digraphs
			if (C == 'p' && Next == 'h')
			{
				AppendCollapsed('f');
				++i;
				continue;
			}
			if (C == 'c' && Next == 'k')
			{
				AppendCollapsed('k');
				++i;
				continue;
			}
			if (C == 's' && Next == 'h')
			{
				AppendCollapsed('s');
				++i;
				continue;
			}
			if (C == 't' && Next == 'h')
			{
				AppendCollapsed('t');
				++i;
				continue;
			}

			// Silent/aspirated 'h' dropped in Latin phonetic skeleton so "zaherhavak" == "saharaback".
			if (C == 'h')
			{
				continue;
			}

			if (IsVowel(C))
			{
				AppendCollapsed('a');
				continue;
			}

			TCHAR Mapped = C;
			switch (C)
			{
			case 'z': Mapped = 's'; break;
			case 'c': Mapped = (Next == 'e' || Next == 'i' || Next == 'y') ? 's' : 'k'; break;
			case 'q': Mapped = 'k'; break;
			case 'g': Mapped = (Next == 'e' || Next == 'i' || Next == 'y') ? 'j' : 'k'; break;
			case 'v':
			case 'w': Mapped = 'b'; break;
			case 'd': Mapped = 't'; break;
			case 'x':
				AppendCollapsed('k');
				Mapped = 's';
				break;
			default: break;
			}
			AppendCollapsed(Mapped);
		}
		return Key;
	}

	if (Script == EVoiceScriptKind::Thai)
	{
		const FString KaranStripped = StripThaiKaranClusters(NormalizedText);
		for (int32 i = 0; i < KaranStripped.Len(); ++i)
		{
			TCHAR Ch = KaranStripped[i];
			if (FChar::IsWhitespace(Ch) || IsThaiToneOrKaranMark(Ch) || Ch == 0x0E47) // skip tone marks, karan, mai taikhu
			{
				continue;
			}

			// Drop medial อ (U+0E2D) acting as inherent/open vowel between consonants (e.g. "สอง" == "สง").
			if (Ch == 0x0E2D && i > 0 && (i + 1 < KaranStripped.Len()))
			{
				continue;
			}

			// Drop silent/slurred ร/ล cluster second consonant after stop initials (e.g. "พระ" -> "พะ", "ผลัก" -> "พัก").
			if ((Ch == 0x0E23 || Ch == 0x0E25) && i > 0 && (i + 1 < KaranStripped.Len()))
			{
				const TCHAR Prev = KaranStripped[i - 1];
				const bool bStopInitial = (Prev == 0x0E01 || Prev == 0x0E02 || Prev == 0x0E04 || Prev == 0x0E15
					|| Prev == 0x0E1B || Prev == 0x0E1C || Prev == 0x0E1E || Prev == 0x0E1F);
				if (bStopInitial)
				{
					continue;
				}
			}

			// Soften Thai vowel pairs commonly swapped by Whisper.
			switch (Ch)
			{
			case 0x0E34: Ch = 0x0E35; break; // ิ -> ี
			case 0x0E36: Ch = 0x0E37; break; // ึ -> ื
			case 0x0E38: Ch = 0x0E39; break; // ุ -> ู
			case 0x0E30:
			case 0x0E31: Ch = 0x0E32; break; // ะ, ั -> า
			case 0x0E41: Ch = 0x0E40; break; // แ -> เ
			case 0x0E44: Ch = 0x0E43; break; // ไ -> ใ
			default: break;
			}

			// Collapse Thai homophonous & ASR-swapped consonant stop classes.
			switch (Ch)
			{
			case 0x0E01: case 0x0E02: case 0x0E03: case 0x0E04: case 0x0E05: case 0x0E06: Ch = 0x0E04; break; // กขฃคฅฆ -> ค
			case 0x0E0B: case 0x0E28: case 0x0E29: case 0x0E2A: Ch = 0x0E2A; break; // ซศษส -> ส
			case 0x0E0E: case 0x0E14: case 0x0E0F: case 0x0E15: case 0x0E16: case 0x0E10: case 0x0E11: case 0x0E12: case 0x0E17: case 0x0E18: Ch = 0x0E17; break; // ฎดฏตถฐฑฒทธ -> ท
			case 0x0E1A: case 0x0E1B: case 0x0E1C: case 0x0E1E: case 0x0E20: Ch = 0x0E1E; break; // บปผพภ -> พ
			case 0x0E13: case 0x0E19: Ch = 0x0E19; break; // ณน -> น
			case 0x0E23: case 0x0E25: case 0x0E2C: Ch = 0x0E25; break; // รลฬ -> ล
			case 0x0E08: case 0x0E09: case 0x0E0A: case 0x0E0C: Ch = 0x0E0A; break; // จฉชฌ -> ช
			case 0x0E0D: case 0x0E22: Ch = 0x0E22; break; // ญย -> ย
			case 0x0E1D: case 0x0E1F: Ch = 0x0E1F; break; // ฝฟ -> ฟ
			default: break;
			}
			Key.AppendChar(Ch);
		}
		return Key;
	}

	if (Script == EVoiceScriptKind::Japanese)
	{
		TCHAR LastKana = 0;
		for (int32 i = 0; i < NormalizedText.Len(); ++i)
		{
			TCHAR Ch = NormalizedText[i];
			if (FChar::IsWhitespace(Ch) || Ch == 0x30FC)
			{
				continue;
			}
			if (Ch == 0x3062) Ch = 0x3058; // ぢ -> じ
			else if (Ch == 0x3065) Ch = 0x305A; // づ -> ず
			else if (Ch == 0x3094) Ch = 0x3070; // ゔ -> ば
			Ch = NormalizeJapaneseSmallKana(Ch);

			// Collapse prolonged Japanese vowels ("おう" / "おお" / "おー" -> "お", "えい" / "ええ" -> "え", etc.).
			const bool bPrevIsORow = (LastKana == 0x304A || LastKana == 0x3053 || LastKana == 0x305D || LastKana == 0x3068
				|| LastKana == 0x306E || LastKana == 0x307B || LastKana == 0x3082 || LastKana == 0x3088 || LastKana == 0x308D
				|| LastKana == 0x304C || LastKana == 0x305E || LastKana == 0x3069 || LastKana == 0x307C || LastKana == 0x307D);
			const bool bIsProlongedU = (Ch == 0x3046) && (bPrevIsORow || LastKana == 0x3046);
			const bool bIsProlongedO = (Ch == 0x304A) && (bPrevIsORow || LastKana == 0x304A);
			const bool bIsProlongedI = (Ch == 0x3044) && (LastKana == 0x3048 || LastKana == 0x3051 || LastKana == 0x305B || LastKana == 0x3066
				|| LastKana == 0x306D || LastKana == 0x3078 || LastKana == 0x3081 || LastKana == 0x308C || LastKana == 0x3044);
			if (Ch == LastKana || bIsProlongedU || bIsProlongedO || bIsProlongedI)
			{
				continue;
			}

			Key.AppendChar(Ch);
			LastKana = Ch;
		}
		return Key;
	}

	return NormalizedText;
}

FString FVoiceTextNormalizer::StripThaiKaranClusters(const FString& NormalizedThai)
{
	FString Result;
	Result.Reserve(NormalizedThai.Len());

	for (int32 i = 0; i < NormalizedThai.Len(); ++i)
	{
		const TCHAR Ch = NormalizedThai[i];
		if (Ch != 0x0E4C)
		{
			Result.AppendChar(Ch);
			continue;
		}

		// Skip trailing combining marks attached to the silenced consonant (e.g. "ิ์", "ุ์").
		while (!Result.IsEmpty())
		{
			const TCHAR Tail = Result[Result.Len() - 1];
			if (Tail == 0x0E34 || Tail == 0x0E35 || Tail == 0x0E38 || Tail == 0x0E39 || IsThaiToneOrKaranMark(Tail))
			{
				Result.RemoveAt(Result.Len() - 1, EAllowShrinking::No);
			}
			else
			{
				break;
			}
		}

		// Remove the silenced consonant before ์ (e.g. "ฆ์" in "พระสงฆ์" -> "พระสง").
		if (!Result.IsEmpty() && IsThaiChar(Result[Result.Len() - 1]))
		{
			const TCHAR Silenced = Result[Result.Len() - 1];
			Result.RemoveAt(Result.Len() - 1, EAllowShrinking::No);

			// Handle 2-consonant silent karan clusters like "ทร์" / "ตร์" (e.g. "จันทร์" -> "จัน").
			if ((Silenced == 0x0E23 || Silenced == 0x0E18) && Result.Len() >= 2)
			{
				const TCHAR PrevCons = Result[Result.Len() - 1];
				if (PrevCons == 0x0E17 || PrevCons == 0x0E15)
				{
					Result.RemoveAt(Result.Len() - 1, EAllowShrinking::No);
				}
			}
		}
	}

	return Result;
}

bool FVoiceTextNormalizer::IsShortFillerToken(const FString& NormalizedToken, const FString& /*LanguageCode*/)
{
	if (NormalizedToken.IsEmpty())
	{
		return true;
	}
	return NormalizedToken == TEXT("a")
		|| NormalizedToken == TEXT("an")
		|| NormalizedToken == TEXT("the")
		|| NormalizedToken == TEXT("of")
		|| NormalizedToken == TEXT("to")
		|| NormalizedToken == TEXT("in")
		|| NormalizedToken == TEXT("on")
		|| NormalizedToken == TEXT("and")
		|| NormalizedToken == TEXT("の")
		|| NormalizedToken == TEXT("に")
		|| NormalizedToken == TEXT("を")
		|| NormalizedToken == TEXT("が")
		|| NormalizedToken == TEXT("は")
		|| NormalizedToken == TEXT("よ")
		|| NormalizedToken == TEXT("ね")
		|| NormalizedToken == TEXT("か")
		|| NormalizedToken == TEXT("て")
		|| NormalizedToken == TEXT("で")
		|| NormalizedToken == TEXT("ที่")
		|| NormalizedToken == TEXT("และ")
		|| NormalizedToken == TEXT("ของ")
		|| NormalizedToken == TEXT("นะ")
		|| NormalizedToken == TEXT("ครับ")
		|| NormalizedToken == TEXT("ค่ะ")
		|| NormalizedToken == TEXT("คะ")
		|| NormalizedToken == TEXT("จง")
		|| NormalizedToken == TEXT("ก็");
}

bool FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(const FString& RawText)
{
	if (RawText.IsEmpty())
	{
		return false;
	}

	int32 NonWsCount = 0;
	int32 CurrentRun = 0;
	int32 MaxRun = 0;
	TCHAR PrevChar = 0;
	TMap<TCHAR, int32> CharCounts;

	for (TCHAR Ch : RawText)
	{
		if (FChar::IsWhitespace(Ch) || IsZeroWidthOrControl(Ch))
		{
			continue;
		}

		const TCHAR KeyCh = (Ch >= TEXT('A') && Ch <= TEXT('Z')) ? FChar::ToLower(Ch) : Ch;
		++NonWsCount;
		int32& Count = CharCounts.FindOrAdd(KeyCh);
		++Count;

		if (KeyCh == PrevChar)
		{
			++CurrentRun;
		}
		else
		{
			PrevChar = KeyCh;
			CurrentRun = 1;
		}
		MaxRun = FMath::Max(MaxRun, CurrentRun);
	}

	if (MaxRun >= 6)
	{
		return true;
	}

	if (NonWsCount >= 8)
	{
		for (const TPair<TCHAR, int32>& Pair : CharCounts)
		{
			if (static_cast<float>(Pair.Value) / static_cast<float>(NonWsCount) >= 0.65f)
			{
				return true;
			}
		}
	}

	// Word-level repetition guard (catches greedy loops like "the the the...", "for to to to...", "Ford Ford...").
	TArray<FString> RawTokens;
	RawText.ParseIntoArrayWS(RawTokens);

	TArray<FString> Words;
	Words.Reserve(RawTokens.Num());
	for (const FString& RawTok : RawTokens)
	{
		FString CleanWord;
		CleanWord.Reserve(RawTok.Len());
		for (TCHAR Ch : RawTok)
		{
			if (IsZeroWidthOrControl(Ch)
				|| Ch == TEXT('.') || Ch == TEXT(',') || Ch == TEXT('!') || Ch == TEXT('?')
				|| Ch == TEXT(';') || Ch == TEXT(':') || Ch == TEXT('"') || Ch == TEXT('\'')
				|| Ch == TEXT('(') || Ch == TEXT(')'))
			{
				continue;
			}
			CleanWord.AppendChar((Ch >= TEXT('A') && Ch <= TEXT('Z')) ? FChar::ToLower(Ch) : Ch);
		}
		if (!CleanWord.IsEmpty())
		{
			Words.Add(MoveTemp(CleanWord));
		}
	}

	if (Words.Num() >= 4)
	{
		int32 ConsecutiveWordRun = 1;
		int32 MaxWordRun = 1;
		TMap<FString, int32> WordCounts;
		WordCounts.Add(Words[0], 1);

		for (int32 i = 1; i < Words.Num(); ++i)
		{
			++WordCounts.FindOrAdd(Words[i]);
			if (Words[i] == Words[i - 1])
			{
				++ConsecutiveWordRun;
				MaxWordRun = FMath::Max(MaxWordRun, ConsecutiveWordRun);
			}
			else
			{
				ConsecutiveWordRun = 1;
			}
		}

		if (MaxWordRun >= 4)
		{
			return true;
		}

		if (Words.Num() >= 6)
		{
			for (const TPair<FString, int32>& Pair : WordCounts)
			{
				if ((Pair.Value * 5) >= (Words.Num() * 3))
				{
					return true;
				}
			}
		}

		if (Words.Num() >= 8)
		{
			TMap<FString, int32> BigramCounts;
			for (int32 i = 0; i + 1 < Words.Num(); ++i)
			{
				const FString Bigram = Words[i] + TEXT(" ") + Words[i + 1];
				const int32 Count = ++BigramCounts.FindOrAdd(Bigram);
				if (Count >= 4)
				{
					return true;
				}
			}
		}
	}

	return false;
}
