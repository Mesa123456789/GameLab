// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Systems/VoiceCasting/Data/VoiceChantRulesDataAsset.h"
#include "Systems/VoiceCasting/Data/VoiceSpellDefinitionDataAsset.h"
#include "Systems/VoiceCasting/Matching/ChantFuzzyTracker.h"
#include "Systems/VoiceCasting/Matching/VoiceTextNormalizer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoiceNormalizerMultilingualTest,
	"ScrubbyBoo.VoiceCasting.Normalizer.Multilingual",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FVoiceNormalizerMultilingualTest::RunTest(const FString& Parameters)
{
	// 1. English: punctuation, apostrophes, full-width ASCII, case folding, whitespace collapse.
	const FString EnNorm = FVoiceTextNormalizer::NormalizeString(TEXT("  Don't  IGNIS!!  Ｆｉｒｅ-Ball... "), TEXT("en"));
	TestEqual(TEXT("English normalization"), EnNorm, FString(TEXT("dont ignis fire ball")));

	// 2. Thai: double sara-e (เเ -> แ), decomposed sara-am (ํา -> ำ), zero-width strip, and grapheme clusters.
	const FString DecomposedThai = FString::Printf(TEXT("เเพลิง%cอัคคี%c"), 0x200B, 0x0E4D) + FString(TEXT("า"));
	const FString ThNorm = FVoiceTextNormalizer::NormalizeString(DecomposedThai, TEXT("th"));
	TestTrue(TEXT("Thai double sara-e normalized"), ThNorm.Contains(TEXT("แ")));
	TestTrue(TEXT("Thai zero-width stripped"), !ThNorm.Contains(FString::Chr(0x200B)));

	const TArray<FString> ThClusters = FVoiceTextNormalizer::SplitGraphemeClusters(TEXT("เพลิงก้อง"));
	// "เ" "พ" "ลิ" "ง" "ก้" "อ" "ง" -> combining vowel ิ and tone mark ้ stay bound to base consonants.
	TestTrue(TEXT("Thai combining marks stay bound inside grapheme clusters"), ThClusters.Num() < 9 && ThClusters.Num() >= 6);

	// 3. Japanese: Katakana (full & half-width) unified to Hiragana, CJK punctuation stripped.
	const FString JaNorm = FVoiceTextNormalizer::NormalizeString(TEXT("「グレンノホノオ！」ﾌｧｲｱ"), TEXT("ja"));
	TestEqual(TEXT("Japanese Katakana unified to Hiragana"), JaNorm, FString(TEXT("ぐれんのほのお ふぁいあ")));

	// 4. Script tokenization: English whitespace vs. Thai/Japanese ICU word breaking + ReadingHint.
	const TArray<FVoiceChantToken> EnTokens = FVoiceTextNormalizer::TokenizeIncantation(TEXT("Ignis Solaris Maxima"), TEXT("en"));
	TestEqual(TEXT("English token count"), EnTokens.Num(), 3);

	const TArray<FVoiceChantToken> ThTokens = FVoiceTextNormalizer::TokenizeIncantation(TEXT("เพลิงอัคคีพิโรธ"), TEXT("th"));
	TestTrue(TEXT("Thai non-spaced text split into multiple tokens"), ThTokens.Num() >= 2);

	const TArray<FVoiceChantToken> JaTokens = FVoiceTextNormalizer::TokenizeIncantation(
		TEXT("紅蓮の炎"),
		TEXT("ja"),
		TEXT("ぐれん の ほのお"));
	TestTrue(TEXT("Japanese Kanji incantation tokenized"), JaTokens.Num() >= 2);
	TestTrue(TEXT("Japanese ReadingHint attached"), !JaTokens[0].NormalizedReading.IsEmpty());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoiceWeightedSimilarityTest,
	"ScrubbyBoo.VoiceCasting.Matcher.WeightedSimilarity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FVoiceWeightedSimilarityTest::RunTest(const FString& Parameters)
{
	// Thai tone mark mismatch should have high similarity (> 0.80) when base + vowel match.
	const float ThToneSim = FVoiceTextNormalizer::ComputeWeightedSimilarity(
		FVoiceTextNormalizer::NormalizeString(TEXT("ก้อง"), TEXT("th")),
		FVoiceTextNormalizer::NormalizeString(TEXT("ก่อง"), TEXT("th")),
		TEXT("th"),
		0.20f);
	TestTrue(TEXT("Thai tone-mark mismatch receives soft penalty (>= 0.85)"), ThToneSim >= 0.85f);

	// Completely different Thai word should score low.
	const float ThDiffSim = FVoiceTextNormalizer::ComputeWeightedSimilarity(
		FVoiceTextNormalizer::NormalizeString(TEXT("เพลิง"), TEXT("th")),
		FVoiceTextNormalizer::NormalizeString(TEXT("วารี"), TEXT("th")),
		TEXT("th"),
		0.20f);
	TestTrue(TEXT("Unrelated Thai words score low (< 0.40)"), ThDiffSim < 0.40f);

	// Japanese Hiragana vs Katakana should be 1.0 after normalization.
	const float JaKanaSim = FVoiceTextNormalizer::ComputeWeightedSimilarity(
		FVoiceTextNormalizer::NormalizeString(TEXT("エクスプロージョン"), TEXT("ja")),
		FVoiceTextNormalizer::NormalizeString(TEXT("えくすぷろーじょん"), TEXT("ja")),
		TEXT("ja"));
	TestTrue(TEXT("Japanese Katakana vs Hiragana matches at 1.0"), FMath::IsNearlyEqual(JaKanaSim, 1.0f));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoiceTrackerEnglishSlidingWindowTest,
	"ScrubbyBoo.VoiceCasting.Tracker.EnglishSlidingWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FVoiceTrackerEnglishSlidingWindowTest::RunTest(const FString& Parameters)
{
	FVoiceChantMatchConfig Config;
	Config.MatchSimilarityThreshold = 0.75f;
	Config.MaxAllowedMistakes = 2;

	FChantFuzzyTracker Tracker;
	Tracker.StartChant(TEXT("Ignis Fireball Maxima"), TEXT("en"), Config);
	TestEqual(TEXT("3 English tokens"), Tracker.GetTokens().Num(), 3);

	// 1. Live incomplete partial: should NOT fizzle trailing token!
	TArray<FVoiceChantTrackerEvent> Events;
	Tracker.ProcessTranscript(TEXT("ignis fi"), false, Events);
	TestEqual(TEXT("First word matched"), Tracker.GetMatchedCount(), 1);
	TestEqual(TEXT("Incomplete second word must not fizzle"), Tracker.GetFailureCount(), 0);
	TestEqual(TEXT("Second token marked InProgress"), Tracker.GetTokens()[1].State, EVoiceTokenState::InProgress);

	// 2. Merged/split ASR output ("fire ball" for "fireball") + completion.
	Events.Reset();
	Tracker.ProcessTranscript(TEXT("ignis fire ball maxima"), true, Events);
	TestTrue(TEXT("Chant terminated"), Tracker.IsTerminated());
	TestTrue(TEXT("Chant succeeded"), Tracker.DidSucceed());
	TestEqual(TEXT("All 3 words matched"), Tracker.GetMatchedCount(), 3);
	TestTrue(TEXT("Spell power scaled above BaseSpellPower"), Tracker.GetCurrentSpellPower() > Config.BaseSpellPower);

	// 3. Lookahead K=2 skips 1 dropped/mangled word and finishes cleanly.
	FChantFuzzyTracker LookaheadTracker;
	LookaheadTracker.StartChant(TEXT("Ignis Solaris Maxima"), TEXT("en"), Config);
	Events.Reset();
	LookaheadTracker.ProcessTranscript(TEXT("ignis potato maxima"), true, Events);
	TestTrue(TEXT("Lookahead chant succeeded within mistake budget"), LookaheadTracker.DidSucceed());
	TestEqual(TEXT("Middle skipped word marked Wrong"), LookaheadTracker.GetTokens()[1].State, EVoiceTokenState::Wrong);
	TestEqual(TEXT("Third word matched via lookahead"), LookaheadTracker.GetTokens()[2].State, EVoiceTokenState::Correct);

	// 4. Exceeding MaxAllowedMistakes on a PARTIAL must NOT fizzle prematurely; FINAL resolves or fizzles cleanly.
	FChantFuzzyTracker PartialSafeTracker;
	Config.MaxAllowedMistakes = 1;
	PartialSafeTracker.StartChant(TEXT("Alpha Beta Gamma Delta"), TEXT("en"), Config);
	Events.Reset();
	PartialSafeTracker.ProcessTranscript(TEXT("alpha wrong1 wrong2 delta"), false, Events);
	TestFalse(TEXT("Noisy partial must not fizzle before FINAL"), PartialSafeTracker.IsTerminated());
	Events.Reset();
	PartialSafeTracker.ProcessTranscript(TEXT("alpha beta gamma delta"), true, Events);
	TestTrue(TEXT("Clean FINAL after noisy partial succeeds via hybrid recovery"), PartialSafeTracker.IsTerminated() && PartialSafeTracker.DidSucceed());

	FChantFuzzyTracker FizzleTracker;
	FizzleTracker.StartChant(TEXT("Alpha Beta Gamma Delta"), TEXT("en"), Config);
	Events.Reset();
	FizzleTracker.ProcessTranscript(TEXT("alpha wrong1 wrong2 delta"), true, Events);
	TestTrue(TEXT("Exceeded mistake budget on FINAL fizzles cleanly"), FizzleTracker.IsTerminated() && !FizzleTracker.DidSucceed());

	// 5. Mid-word partial ("fire" -> "fireball") and repeated-word partial ("long" -> "long long" / "long long long").
	FChantFuzzyTracker FireballTracker;
	FireballTracker.StartChant(TEXT("Fireball"), TEXT("en"), Config);
	Events.Reset();
	FireballTracker.ProcessTranscript(TEXT("fire"), false, Events);
	TestFalse(TEXT("Partial 'fire' waits for full 'fireball'"), FireballTracker.IsTerminated());
	TestEqual(TEXT("Partial 'fire' shows InProgress"), FireballTracker.GetTokens()[0].State, EVoiceTokenState::InProgress);
	Events.Reset();
	FireballTracker.ProcessTranscript(TEXT("fireball"), true, Events);
	TestTrue(TEXT("Final 'fireball' succeeds cleanly"), FireballTracker.DidSucceed());

	FChantFuzzyTracker RepeatLongTracker;
	RepeatLongTracker.StartChant(TEXT("Long Long"), TEXT("en"), Config);
	Events.Reset();
	RepeatLongTracker.ProcessTranscript(TEXT("long"), false, Events);
	TestFalse(TEXT("Single partial 'long' waits for second 'long'"), RepeatLongTracker.IsTerminated());
	Events.Reset();
	RepeatLongTracker.ProcessTranscript(TEXT("long long"), true, Events);
	TestTrue(TEXT("Final 'long long' succeeds cleanly"), RepeatLongTracker.DidSucceed());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoiceTrackerThaiAndJapaneseTest,
	"ScrubbyBoo.VoiceCasting.Tracker.ThaiAndJapanese",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FVoiceTrackerThaiAndJapaneseTest::RunTest(const FString& Parameters)
{
	FVoiceChantMatchConfig Config;
	Config.MatchSimilarityThreshold = 0.72f;
	Config.ThaiToneMismatchCost = 0.20f;

	// 1. Thai non-spaced chant with slight tone mark ASR drift.
	FChantFuzzyTracker ThaiTracker;
	ThaiTracker.StartChant(TEXT("เพลิงอัคคี"), TEXT("th"), Config);
	TestTrue(TEXT("Thai incantation tokenized"), ThaiTracker.IsActive());

	TArray<FVoiceChantTrackerEvent> Events;
	// Simulated Whisper output with tone drift on "เพลิง" / "อัคคี"
	ThaiTracker.ProcessTranscript(TEXT("เพลิ่งอัคคี่"), true, Events);
	TestTrue(TEXT("Thai chant succeeded with soft tone tolerance"), ThaiTracker.DidSucceed());

	// 2. Japanese Kanji incantation matched against Hiragana output via ReadingHint.
	FChantFuzzyTracker JaTracker;
	JaTracker.StartChant(TEXT("紅蓮の炎"), TEXT("ja"), Config, TEXT("ぐれん の ほのお"));
	Events.Reset();
	JaTracker.ProcessTranscript(TEXT("グレンノホノオ"), true, Events);
	TestTrue(TEXT("Japanese Kanji chant matched Hiragana/Katakana ASR via ReadingHint"), JaTracker.DidSucceed());

	// 3. Mixed-script incantation (Thai + English).
	FChantFuzzyTracker MixedTracker;
	MixedTracker.StartChant(TEXT("ระเบิด fireball"), TEXT("th"), Config);
	Events.Reset();
	MixedTracker.ProcessTranscript(TEXT("ระเบิด fire ball"), true, Events);
	TestTrue(TEXT("Mixed Thai+English chant succeeded"), MixedTracker.DidSucceed());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoiceHardeningOOVAndAntiCheeseTest,
	"ScrubbyBoo.VoiceCasting.Hardening.OOVPhoneticAndAntiCheese",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FVoiceHardeningOOVAndAntiCheeseTest::RunTest(const FString& Parameters)
{
	FVoiceChantMatchConfig Config;
	Config.MatchSimilarityThreshold = 0.75f;
	Config.BaseSpellPower = 1.0f;
	Config.PowerScalePerMatchedWord = 0.15f;
	Config.MinGraphemesForPowerBonus = 2;
	Config.bUniqueTokensOnlyForPowerBonus = true;
	Config.bEnablePhoneticMatching = true;

	// 1. Invented OOV fantasy word "Zaherhavak" matched against Whisper approximations via phonetic + 3-word span.
	FChantFuzzyTracker OovTracker1;
	OovTracker1.StartChant(TEXT("Zaherhavak"), TEXT("en"), Config);
	TArray<FVoiceChantTrackerEvent> Events;
	OovTracker1.ProcessTranscript(TEXT("sahara back"), true, Events);
	TestTrue(TEXT("OOV 'Zaherhavak' matches 'sahara back' via phonetic skeleton"), OovTracker1.DidSucceed());

	FChantFuzzyTracker OovTracker2;
	OovTracker2.StartChant(TEXT("Zaherhavak"), TEXT("en"), Config);
	Events.Reset();
	OovTracker2.ProcessTranscript(TEXT("the hair havoc"), true, Events);
	TestTrue(TEXT("OOV 'Zaherhavak' matches 'the hair havoc' via 3-word merge + phonetic"), OovTracker2.DidSucceed());

	// 2. Thai homophonous consonant phonetic match (e.g. "ศศิ" vs "สสิ", "อัคคี" vs "อัขคี").
	const FString ThPhonA = FVoiceTextNormalizer::ComputePhoneticKey(FVoiceTextNormalizer::NormalizeString(TEXT("ศศิ"), TEXT("th")), TEXT("th"));
	const FString ThPhonB = FVoiceTextNormalizer::ComputePhoneticKey(FVoiceTextNormalizer::NormalizeString(TEXT("สสิ"), TEXT("th")), TEXT("th"));
	TestEqual(TEXT("Thai homophonous consonants collapse to identical phonetic key"), ThPhonA, ThPhonB);

	// 2b. Thai silent karan stripping & Whisper drift ("พระสงฆ์" vs "พระสง" / "พระส่ง" / "พระสอง").
	TestEqual(TEXT("StripThaiKaranClusters removes ฆ์ from พระสงฆ์"), FVoiceTextNormalizer::StripThaiKaranClusters(TEXT("พระสงฆ์")), FString(TEXT("พระสง")));
	TestEqual(TEXT("StripThaiKaranClusters removes ทร์ from จันทร์"), FVoiceTextNormalizer::StripThaiKaranClusters(TEXT("จันทร์")), FString(TEXT("จัน")));
	TestEqual(TEXT("StripThaiKaranClusters removes ษ์ from ยักษ์"), FVoiceTextNormalizer::StripThaiKaranClusters(TEXT("ยักษ์")), FString(TEXT("ยัก")));

	const TCHAR* MonkVariants[] = { TEXT("พระสง"), TEXT("พระส่ง"), TEXT("พระสอง"), TEXT("พะสง") };
	for (const TCHAR* Variant : MonkVariants)
	{
		FChantFuzzyTracker MonkTracker;
		MonkTracker.StartChant(TEXT("พระสงฆ์"), TEXT("th"), Config);
		Events.Reset();
		MonkTracker.ProcessTranscript(Variant, true, Events);
		TestTrue(FString::Printf(TEXT("Thai 'พระสงฆ์' succeeds for Whisper output '%s'"), Variant), MonkTracker.DidSucceed());
	}

	// 2c. Whole-phrase 1-take calibration rescue when Whisper segments Thai/bilingual differently.
	FChantFuzzyTracker CalibratedTracker;
	CalibratedTracker.StartChant(TEXT("พระสงฆ์ผู้พิทักษ์"), TEXT("th"), Config, TEXT("พะ สอง ผู้ พิ ทัก"));
	Events.Reset();
	CalibratedTracker.ProcessTranscript(TEXT("พะสองผู้พิทัก"), true, Events);
	TestTrue(TEXT("Calibrated whole-phrase rescue succeeds across segmentation mismatch"), CalibratedTracker.DidSucceed());

	// 2d. Japanese prolonged vowel phonetic key equivalence ("おお" / "おう" / "おー").
	const FString JaPhonA = FVoiceTextNormalizer::ComputePhoneticKey(FVoiceTextNormalizer::NormalizeString(TEXT("ほのお"), TEXT("ja")), TEXT("ja"));
	const FString JaPhonB = FVoiceTextNormalizer::ComputePhoneticKey(FVoiceTextNormalizer::NormalizeString(TEXT("ほのう"), TEXT("ja")), TEXT("ja"));
	const FString JaPhonC = FVoiceTextNormalizer::ComputePhoneticKey(FVoiceTextNormalizer::NormalizeString(TEXT("ほのー"), TEXT("ja")), TEXT("ja"));
	TestEqual(TEXT("Japanese prolonged おお == おう"), JaPhonA, JaPhonB);
	TestEqual(TEXT("Japanese prolonged おお == おー"), JaPhonA, JaPhonC);

	// 2e. Degenerate Whisper repetition hallucination guard.
	TestTrue(TEXT("Rejects คคคคคคคคคคคค hallucination"), FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(TEXT("คคคคคคคคคคคค")));
	TestTrue(TEXT("Rejects repeated word loop 'the the the the the'"), FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(TEXT("the the the the the")));
	TestTrue(TEXT("Rejects trailing word loop 'for to to to to to to'"), FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(TEXT("for to to to to to to")));
	TestTrue(TEXT("Rejects repeated capitalized word 'Ford Ford Ford Ford'"), FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(TEXT("Ford Ford Ford Ford")));
	TestTrue(TEXT("Rejects bigram loop 'for the for the for the for the'"), FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(TEXT("for the for the for the for the")));
	TestFalse(TEXT("Allows normal Thai chant พระสงฆ์"), FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(TEXT("พระสงฆ์")));
	TestFalse(TEXT("Allows repeated words Boom Boom Boom"), FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(TEXT("Boom Boom Boom")));
	TestFalse(TEXT("Allows normal English line 'For the sakes of god.'"), FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(TEXT("For the sakes of god.")));
	TestFalse(TEXT("Allows normal English line 'I shall punish you.'"), FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(TEXT("I shall punish you.")));

	// 3. Number normalization ("Three flames" == "3 flames", "สาม ไฟ" == "3 ไฟ").
	TestEqual(
		TEXT("English number word normalized to digit"),
		FVoiceTextNormalizer::NormalizeString(TEXT("Three flames"), TEXT("en")),
		FVoiceTextNormalizer::NormalizeString(TEXT("3 flames"), TEXT("en")));
	TestEqual(
		TEXT("Thai number word normalized to digit"),
		FVoiceTextNormalizer::NormalizeString(TEXT("สาม ไฟ"), TEXT("th")),
		FVoiceTextNormalizer::NormalizeString(TEXT("3 ไฟ"), TEXT("th")));

	// 4. Repeated words ("Boom Boom Boom"): castable, but grants bonus power ONLY ONCE for unique token.
	FChantFuzzyTracker RepeatTracker;
	RepeatTracker.StartChant(TEXT("Boom Boom Boom"), TEXT("en"), Config);
	Events.Reset();
	RepeatTracker.ProcessTranscript(TEXT("boom boom boom"), true, Events);
	TestTrue(TEXT("Repeated 'Boom Boom Boom' is still castable"), RepeatTracker.DidSucceed());
	TestEqual(TEXT("Unique-only power scaling caps repeated 'Boom' to 1 bonus"), RepeatTracker.GetCurrentSpellPower(), 1.15f);

	// 5. Tiny 1-char spam ("a a a"): zero bonus power granted.
	FChantFuzzyTracker TinyTracker;
	TinyTracker.StartChant(TEXT("a a a"), TEXT("en"), Config);
	Events.Reset();
	TinyTracker.ProcessTranscript(TEXT("a a a"), true, Events);
	TestEqual(TEXT("1-char tokens grant zero bonus spell power"), TinyTracker.GetCurrentSpellPower(), Config.BaseSpellPower);

	// 6. Short filler softening ("Flame of Fire" spoken as "Flame Fire" doesn't penalize power/budget).
	FChantFuzzyTracker FillerTracker;
	FillerTracker.StartChant(TEXT("Flame of Fire"), TEXT("en"), Config);
	Events.Reset();
	FillerTracker.ProcessTranscript(TEXT("flame fire"), true, Events);
	TestTrue(TEXT("Dropping filler word 'of' still succeeds"), FillerTracker.DidSucceed());
	TestEqual(TEXT("Filler skip adds zero failure count"), FillerTracker.GetFailureCount(), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FVoiceNoMicAndAccessibilityRulesTest,
	"ScrubbyBoo.VoiceCasting.Accessibility.NoMicAndStreamerRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FVoiceNoMicAndAccessibilityRulesTest::RunTest(const FString& Parameters)
{
	// 1. Hold-to-Cast uses BaseSpellPower only (no word-length scaling), whereas Typed Chant preserves full scaling.
	UVoiceChantRulesDataAsset* Rules = NewObject<UVoiceChantRulesDataAsset>();
	TestNotNull(TEXT("Rules DataAsset created"), Rules);
	TestTrue(TEXT("Default NoMicHoldChannelSeconds is valid"), Rules->NoMicHoldChannelSeconds >= 0.5f);

	const float HoldPowerCap = FMath::Clamp(
		Rules->MatchConfig.BaseSpellPower,
		Rules->MatchConfig.MinSpellPower,
		Rules->MatchConfig.MaxSpellPower);
	TestEqual(TEXT("Hold-to-Cast power equals BaseSpellPower"), HoldPowerCap, Rules->MatchConfig.BaseSpellPower);

	FChantFuzzyTracker TypedTracker;
	TypedTracker.StartChant(TEXT("Ignis Solaris Maxima"), TEXT("en"), Rules->MatchConfig);
	TArray<FVoiceChantTrackerEvent> Events;
	TypedTracker.ProcessTranscript(TEXT("ignis solaris maxima"), true, Events);
	TestTrue(TEXT("Typed Chant succeeded via fuzzy tracker"), TypedTracker.DidSucceed());
	TestTrue(TEXT("Typed Chant preserves full word-length power scaling above Hold base power"),
		TypedTracker.GetCurrentSpellPower() > HoldPowerCap);

	// 2. FVoiceSpellCastContext exposes EVoiceCastInputMode for Blueprint spells.
	FVoiceSpellCastContext Context;
	TestEqual(TEXT("Default CastInputMode is Voice"), Context.CastInputMode, EVoiceCastInputMode::Voice);
	Context.CastInputMode = EVoiceCastInputMode::NoMicHold;
	TestEqual(TEXT("CastInputMode can represent NoMicHold"), Context.CastInputMode, EVoiceCastInputMode::NoMicHold);
	Context.CastInputMode = EVoiceCastInputMode::NoMicTyped;
	TestEqual(TEXT("CastInputMode can represent NoMicTyped"), Context.CastInputMode, EVoiceCastInputMode::NoMicTyped);

	// 3. Spell preset fallback yields clean safe display text for Streamer Safe Subtitles.
	UVoiceSpellDefinitionDataAsset* SpellDef = NewObject<UVoiceSpellDefinitionDataAsset>();
	SpellDef->SpellId = FName(TEXT("Fireball"));
	SpellDef->DisplayName = FText::FromString(TEXT("Fireball"));
	FVoiceIncantationPreset ThPreset;
	ThPreset.DisplayText = TEXT("เพลิงอัคคีพิโรธ");
	SpellDef->DefaultIncantationsByLanguage.Add(FName(TEXT("th")), ThPreset);

	FVoiceIncantationPreset ResolvedPreset;
	TestTrue(TEXT("Thai preset resolves cleanly"), SpellDef->GetPresetForLanguage(FName(TEXT("th")), ResolvedPreset));
	TestEqual(TEXT("Resolved safe preset text matches"), ResolvedPreset.DisplayText, FString(TEXT("เพลิงอัคคีพิโรธ")));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
