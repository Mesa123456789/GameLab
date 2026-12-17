// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/Gameplay/VoiceCastingComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/AI/ScrubbyNoblemanBehaviorComponent.h"
#include "Systems/Player/ScrubbyPlayerBase.h"
#include "Systems/VoiceCasting/Data/VoiceChantRulesDataAsset.h"
#include "Systems/VoiceCasting/Data/VoiceSpellDefinitionDataAsset.h"
#include "Systems/VoiceCasting/Gameplay/ScrubbyVoiceSpellBase.h"
#include "Systems/VoiceCasting/Gameplay/VoiceSpellExecutorInterface.h"
#include "Systems/VoiceCasting/Matching/VoiceTextNormalizer.h"
#include "Systems/VoiceCasting/Recognition/VoiceRecognizerSubsystem.h"
#include "TimerManager.h"

namespace
{
	constexpr int32 MaxCustomIncantationChars = 512;

	double GetSyncedWorldTimeSeconds(const UWorld* World)
	{
		if (!World)
		{
			return 0.0;
		}
		if (const AGameStateBase* GS = World->GetGameState())
		{
			return GS->GetServerWorldTimeSeconds();
		}
		return World->GetTimeSeconds();
	}
}

UVoiceCastingComponent::UVoiceCastingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UVoiceCastingComponent::BeginPlay()
{
	Super::BeginPlay();

	if (GetOwnerRole() == ROLE_Authority)
	{
		if (bInterruptOnRagdoll)
		{
			if (AScrubbyPlayerBase* PlayerOwner = Cast<AScrubbyPlayerBase>(GetOwner()))
			{
				PlayerOwner->OnRagdollStateChanged.AddUniqueDynamic(this, &UVoiceCastingComponent::HandleOwnerRagdollChanged);
			}
		}

		if (bAutoEquipDefaultSpell && EquippedSpellIds.IsEmpty())
		{
			for (const TObjectPtr<UVoiceSpellDefinitionDataAsset>& SpellDef : SpellLibrary)
			{
				if (SpellDef && !SpellDef->SpellId.IsNone())
				{
					EquippedSpellIds.Add(SpellDef->SpellId);
					ActiveEquippedSlotIndex = 0;
					break;
				}
			}
		}
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				InitialSyncTimerHandle,
				this,
				&UVoiceCastingComponent::SyncSavedCustomIncantationsToServer,
				0.25f,
				true);
		}
	}
}

void UVoiceCastingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ServerChantTimeoutHandle);
		World->GetTimerManager().ClearTimer(LocalFlushTimeoutHandle);
		World->GetTimerManager().ClearTimer(LineResultHoldTimerHandle);
		World->GetTimerManager().ClearTimer(LocalSpeechActivityTimerHandle);
		World->GetTimerManager().ClearTimer(LocalNoMicHoldTimerHandle);
		World->GetTimerManager().ClearTimer(CalibrationFlushTimeoutHandle);
		World->GetTimerManager().ClearTimer(InitialSyncTimerHandle);
	}
	bIsLocalVADSpeaking = false;
	BreathAdvancedLineIndex = 0;
	CurrentLineSpeechSeconds = 0.0f;
	CurrentLineSilenceAfterSpeechSeconds = 0.0f;

	if (bLocalChantActive || bIsCalibrating)
	{
		if (UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get())
		{
			Subsystem->StopListening(false);
		}
		UnbindFromRecognizerSubsystem();
		bLocalChantActive = false;
		bWaitingForFinalFlush = false;
		bIsCalibrating = false;
		bWaitingForCalibrationFlush = false;
	}

	if (GetOwnerRole() == ROLE_Authority)
	{
		if (AScrubbyPlayerBase* PlayerOwner = Cast<AScrubbyPlayerBase>(GetOwner()))
		{
			PlayerOwner->OnRagdollStateChanged.RemoveDynamic(this, &UVoiceCastingComponent::HandleOwnerRagdollChanged);
		}
	}

	Super::EndPlay(EndPlayReason);
}

void UVoiceCastingComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(UVoiceCastingComponent, ReplicatedChantState, COND_None);
	DOREPLIFETIME_CONDITION(UVoiceCastingComponent, CustomIncantations, COND_None);
	DOREPLIFETIME_CONDITION(UVoiceCastingComponent, CooldownEndServerTime, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UVoiceCastingComponent, HoarseEndServerTime, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UVoiceCastingComponent, EquippedSpellIds, COND_None);
	DOREPLIFETIME_CONDITION(UVoiceCastingComponent, ActiveEquippedSlotIndex, COND_None);
}

bool UVoiceCastingComponent::IsOwnerLocallyControlled() const
{
	if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		return OwnerPawn->IsLocallyControlled();
	}
	return false;
}

float UVoiceCastingComponent::GetRemainingCooldownSeconds() const
{
	if (const UWorld* World = GetWorld())
	{
		return FMath::Max(0.0f, CooldownEndServerTime - static_cast<float>(GetSyncedWorldTimeSeconds(World)));
	}
	return 0.0f;
}

bool UVoiceCastingComponent::IsHoarse() const
{
	return GetRemainingHoarseSeconds() > 0.0f;
}

float UVoiceCastingComponent::GetRemainingHoarseSeconds() const
{
	if (const UWorld* World = GetWorld())
	{
		return FMath::Max(0.0f, HoarseEndServerTime - static_cast<float>(GetSyncedWorldTimeSeconds(World)));
	}
	return 0.0f;
}

bool UVoiceCastingComponent::IsActivelyChanting() const
{
	return ReplicatedChantState.Phase == EVoiceChantPhase::Chanting || ReplicatedChantState.Phase == EVoiceChantPhase::Casting;
}

int32 UVoiceCastingComponent::EstimateSyllableCount(const FString& Text, FName LanguageCode)
{
	const FString Trimmed = Text.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return 0;
	}

	const FString LangLower = LanguageCode.ToString().ToLower();
	if (LangLower == TEXT("ja"))
	{
		// Count non-whitespace Japanese characters (excluding small yoon/sokuon kana).
		int32 KanaCount = 0;
		for (TCHAR Ch : Trimmed)
		{
			if (FChar::IsWhitespace(Ch))
			{
				continue;
			}
			const bool bSmallKana = (Ch == 0x3083 || Ch == 0x3085 || Ch == 0x3087 || Ch == 0x3063
				|| Ch == 0x30E3 || Ch == 0x30E5 || Ch == 0x30E7 || Ch == 0x30C3
				|| Ch == 0x3041 || Ch == 0x3043 || Ch == 0x3045 || Ch == 0x3047 || Ch == 0x3049
				|| Ch == 0x30A1 || Ch == 0x30A3 || Ch == 0x30A5 || Ch == 0x30A7 || Ch == 0x30A9);
			if (!bSmallKana)
			{
				++KanaCount;
			}
		}
		return FMath::Max(1, KanaCount);
	}

	int32 TotalSyllables = 0;
	TArray<FString> Words;
	Trimmed.ParseIntoArrayWS(Words);

	for (const FString& Word : Words)
	{
		bool bHasThai = false;
		bool bHasLatin = false;
		int32 ThaiConsonants = 0;
		int32 ThaiVowels = 0;

		for (TCHAR Ch : Word)
		{
			if (Ch >= 0x0E01 && Ch <= 0x0E2E)
			{
				bHasThai = true;
				++ThaiConsonants;
			}
			else if ((Ch >= 0x0E30 && Ch <= 0x0E3A) || (Ch >= 0x0E40 && Ch <= 0x0E45))
			{
				bHasThai = true;
				++ThaiVowels;
			}
			else if ((Ch >= TEXT('A') && Ch <= TEXT('Z')) || (Ch >= TEXT('a') && Ch <= TEXT('z')))
			{
				bHasLatin = true;
			}
		}

		if (bHasThai)
		{
			TotalSyllables += FMath::Max(1, FMath::Max(ThaiVowels, FMath::DivideAndRoundUp(ThaiConsonants, 2)));
		}

		if (bHasLatin)
		{
			int32 LatinSyllables = 0;
			bool bPrevVowel = false;
			for (TCHAR Ch : Word.ToLower())
			{
				const bool bIsVowel = (Ch == TEXT('a') || Ch == TEXT('e') || Ch == TEXT('i') || Ch == TEXT('o') || Ch == TEXT('u') || Ch == TEXT('y'));
				if (bIsVowel && !bPrevVowel)
				{
					++LatinSyllables;
				}
				bPrevVowel = bIsVowel;
			}
			if (Word.EndsWith(TEXT("e"), ESearchCase::IgnoreCase) && LatinSyllables > 1)
			{
				--LatinSyllables;
			}
			TotalSyllables += FMath::Max(1, LatinSyllables);
		}

		if (!bHasThai && !bHasLatin)
		{
			++TotalSyllables;
		}
	}

	return FMath::Max(1, TotalSyllables);
}

int32 UVoiceCastingComponent::ComputePowerTierFromSyllables(int32 ValidatedSyllables)
{
	if (ValidatedSyllables >= 20)
	{
		return 4;
	}
	if (ValidatedSyllables >= 9)
	{
		return 3;
	}
	if (ValidatedSyllables >= 5)
	{
		return 2;
	}
	return 1;
}

float UVoiceCastingComponent::ComputeSpellPowerFromSyllables(int32 ValidatedSyllables, float BasePower, float MinPower, float MaxPower)
{
	const int32 ClampedSyl = FMath::Max(0, ValidatedSyllables);
	float RawPower = BasePower;

	if (ClampedSyl <= 4)
	{
		RawPower = BasePower;
	}
	else if (ClampedSyl <= 8)
	{
		const float Alpha = static_cast<float>(ClampedSyl - 4) / 4.0f;
		RawPower = FMath::Lerp(BasePower, FMath::Max(BasePower, 1.5f), Alpha);
	}
	else if (ClampedSyl < 20)
	{
		const float Alpha = static_cast<float>(ClampedSyl - 8) / 11.0f;
		RawPower = FMath::Lerp(FMath::Max(BasePower, 1.5f), FMath::Clamp(2.25f, BasePower, MaxPower), Alpha);
	}
	else
	{
		RawPower = MaxPower;
	}

	return FMath::Clamp(RawPower, MinPower, MaxPower);
}

int32 UVoiceCastingComponent::ComputeValidatedSyllablesFromTokens(const TArray<FVoiceChantToken>& Tokens, FName LanguageCode)
{
	if (Tokens.IsEmpty())
	{
		return 0;
	}

	TSet<FString> SeenNormalized;
	FString UniqueDisplayText;
	const bool bAllowSingleCharTokens = (Tokens.Num() == 1);

	for (const FVoiceChantToken& Tok : Tokens)
	{
		const FString& NormKey = Tok.NormalizedText.IsEmpty() ? Tok.DisplayText : Tok.NormalizedText;
		if (NormKey.IsEmpty())
		{
			continue;
		}

		if (!bAllowSingleCharTokens && FVoiceTextNormalizer::SplitGraphemeClusters(NormKey).Num() < 2)
		{
			continue;
		}

		if (SeenNormalized.Contains(NormKey))
		{
			continue;
		}
		SeenNormalized.Add(NormKey);

		if (!UniqueDisplayText.IsEmpty())
		{
			UniqueDisplayText.AppendChar(TEXT(' '));
		}
		UniqueDisplayText.Append(Tok.DisplayText);
	}

	if (UniqueDisplayText.IsEmpty())
	{
		return 0;
	}

	return EstimateSyllableCount(UniqueDisplayText, LanguageCode);
}

bool UVoiceCastingComponent::HasRepeatedCharacterSpam(const FString& Text, int32 MaxConsecutiveChars)
{
	const int32 SafeLimit = FMath::Max(2, MaxConsecutiveChars);
	FString Compact;
	Compact.Reserve(Text.Len());
	for (TCHAR Ch : Text)
	{
		if (!FChar::IsWhitespace(Ch))
		{
			Compact.AppendChar(Ch);
		}
	}

	const TArray<FString> Clusters = FVoiceTextNormalizer::SplitGraphemeClusters(Compact);
	if (Clusters.Num() <= SafeLimit)
	{
		return false;
	}

	int32 RunLength = 1;
	FString PrevLower = Clusters[0].ToLower();
	for (int32 i = 1; i < Clusters.Num(); ++i)
	{
		const FString CurrLower = Clusters[i].ToLower();
		if (CurrLower == PrevLower)
		{
			++RunLength;
			if (RunLength > SafeLimit)
			{
				return true;
			}
		}
		else
		{
			RunLength = 1;
			PrevLower = CurrLower;
		}
	}

	return false;
}

FVoiceIncantationValidationResult UVoiceCastingComponent::ValidateCustomIncantation(
	FName SpellId,
	const FString& CustomText,
	FName LanguageCodeOverride,
	const FString& ReadingHint) const
{
	FVoiceIncantationValidationResult Result;

	const UVoiceSpellDefinitionDataAsset* Spell = FindSpellDefinition(SpellId);
	if (Spell && !Spell->bAllowCustomIncantation)
	{
		Result.ErrorReason = NSLOCTEXT("ScrubbyVoiceCasting", "CustomNotAllowed", "This spell uses a fixed incantation and cannot be customized.");
		return Result;
	}

	const FName EffectiveLang = ResolveEffectiveLanguageCode(LanguageCodeOverride);
	const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(SpellId);
	const FVoiceChantMatchConfig MatchCfg = Rules ? Rules->MatchConfig : FVoiceChantMatchConfig();

	const int32 MaxLines = Spell ? FMath::Clamp(Spell->MaxLineCount, 1, 8) : 8;
	FString CleanText = SanitizeIncantationText(CustomText).Left(MaxCustomIncantationChars);
	const FString CleanReading = SanitizeIncantationText(ReadingHint).Left(MaxCustomIncantationChars);

	TArray<FString> IgnoredLines;
	TArray<int32> IgnoredEndIndices;
	CleanText = ClampAndBuildLines(CleanText, MaxLines, EffectiveLang.ToString(), IgnoredLines, IgnoredEndIndices);

	FString NonWhitespaceText;
	NonWhitespaceText.Reserve(CleanText.Len());
	for (TCHAR Ch : CleanText)
	{
		if (!FChar::IsWhitespace(Ch))
		{
			NonWhitespaceText.AppendChar(Ch);
		}
	}

	Result.GraphemeCount = FVoiceTextNormalizer::SplitGraphemeClusters(NonWhitespaceText).Num();

	const TArray<FVoiceChantToken> Tokens = FVoiceTextNormalizer::TokenizeIncantation(CleanText, EffectiveLang.ToString(), CleanReading);
	Result.TokenCount = Tokens.Num();

	TSet<FString> UniqueKeys;
	for (const FVoiceChantToken& Tok : Tokens)
	{
		const FString& Key = Tok.NormalizedText.IsEmpty() ? Tok.DisplayText : Tok.NormalizedText;
		if (!Key.IsEmpty())
		{
			UniqueKeys.Add(Key);
		}
	}
	Result.UniqueTokenCount = UniqueKeys.Num();
	Result.ValidatedSyllableCount = ComputeValidatedSyllablesFromTokens(Tokens, EffectiveLang);
	Result.PredictedPowerTier = ComputePowerTierFromSyllables(Result.ValidatedSyllableCount);
	Result.PredictedSpellPower = ComputeSpellPowerFromSyllables(
		Result.ValidatedSyllableCount,
		MatchCfg.BaseSpellPower,
		MatchCfg.MinSpellPower,
		MatchCfg.MaxSpellPower);

	const int32 MinChars = Rules ? Rules->MinCustomIncantationChars : 4;
	const int32 MinSyllables = Rules ? Rules->MinCustomIncantationSyllables : 2;
	const int32 MaxRepeatedChars = Rules ? Rules->MaxConsecutiveRepeatedChars : 3;
	const int32 MaxConsecutiveTokens = Rules ? Rules->MaxConsecutiveDuplicateTokens : 2;
	const float MinUniqueRatio = Rules ? Rules->MinUniqueTokenRatio : 0.50f;

	if (Result.GraphemeCount < MinChars)
	{
		Result.ErrorReason = FText::Format(
			NSLOCTEXT("ScrubbyVoiceCasting", "TooFewChars", "Incantation must have at least {0} non-space characters."),
			FText::AsNumber(MinChars));
		return Result;
	}

	if (HasRepeatedCharacterSpam(CleanText, MaxRepeatedChars))
	{
		Result.ErrorReason = NSLOCTEXT("ScrubbyVoiceCasting", "RepeatedCharSpam", "Incantation contains repeated character spam.");
		return Result;
	}

	if (Spell && (Result.TokenCount < Spell->MinTokenCount || Result.TokenCount > Spell->MaxTokenCount))
	{
		Result.ErrorReason = FText::Format(
			NSLOCTEXT("ScrubbyVoiceCasting", "TokenCountOutOfRange", "Incantation word count must be between {0} and {1}."),
			FText::AsNumber(Spell->MinTokenCount),
			FText::AsNumber(Spell->MaxTokenCount));
		return Result;
	}

	if (ExceedsConsecutiveDuplicateLimit(Tokens, MaxConsecutiveTokens))
	{
		Result.ErrorReason = FText::Format(
			NSLOCTEXT("ScrubbyVoiceCasting", "ConsecutiveDuplicateWords", "Too many consecutive repeated words (maximum {0} in a row)."),
			FText::AsNumber(MaxConsecutiveTokens));
		return Result;
	}

	if (Result.TokenCount >= 3)
	{
		const float UniqueRatio = static_cast<float>(Result.UniqueTokenCount) / static_cast<float>(Result.TokenCount);
		if (UniqueRatio < MinUniqueRatio)
		{
			const int32 RequiredPct = FMath::RoundToInt(MinUniqueRatio * 100.0f);
			Result.ErrorReason = FText::Format(
				NSLOCTEXT("ScrubbyVoiceCasting", "LowWordDiversity", "At least {0}% of words must be unique."),
				FText::AsNumber(RequiredPct));
			return Result;
		}
	}

	if (Result.ValidatedSyllableCount < MinSyllables)
	{
		Result.ErrorReason = FText::Format(
			NSLOCTEXT("ScrubbyVoiceCasting", "TooFewSyllables", "Incantation is too short (minimum {0} syllables)."),
			FText::AsNumber(MinSyllables));
		return Result;
	}

	Result.bIsValid = true;
	return Result;
}

void UVoiceCastingComponent::NotifyChantFeedback(EVoiceChantFeedbackReason Reason)
{
	if (GetOwnerRole() != ROLE_Authority)
	{
		return;
	}

	if (IsOwnerLocallyControlled())
	{
		OnVoiceFeedbackChanged.Broadcast(Reason);
	}
	else
	{
		Client_NotifyChantFeedback(Reason);
	}
}

void UVoiceCastingComponent::Client_NotifyChantFeedback_Implementation(EVoiceChantFeedbackReason Reason)
{
	OnVoiceFeedbackChanged.Broadcast(Reason);
}

UVoiceSpellDefinitionDataAsset* UVoiceCastingComponent::FindSpellDefinition(FName SpellId) const
{
	for (const TObjectPtr<UVoiceSpellDefinitionDataAsset>& Spell : SpellLibrary)
	{
		if (Spell && Spell->SpellId == SpellId)
		{
			return Spell.Get();
		}
	}
	for (const TObjectPtr<UVoiceSpellDefinitionDataAsset>& Spell : AuxiliarySpellDefinitions)
	{
		if (Spell && Spell->SpellId == SpellId)
		{
			return Spell.Get();
		}
	}
	return nullptr;
}

void UVoiceCastingComponent::RegisterAuxiliarySpellDefinition(UVoiceSpellDefinitionDataAsset* SpellDef)
{
	if (!SpellDef || SpellDef->SpellId.IsNone())
	{
		return;
	}

	for (int32 Idx = AuxiliarySpellDefinitions.Num() - 1; Idx >= 0; --Idx)
	{
		const UVoiceSpellDefinitionDataAsset* Existing = AuxiliarySpellDefinitions[Idx].Get();
		if (!Existing || Existing->SpellId == SpellDef->SpellId)
		{
			if (Existing == SpellDef)
			{
				return;
			}
			AuxiliarySpellDefinitions.RemoveAtSwap(Idx);
		}
	}

	AuxiliarySpellDefinitions.Add(SpellDef);
}

void UVoiceCastingComponent::ServerInterruptActiveChant()
{
	if (GetOwnerRole() != ROLE_Authority || ReplicatedChantState.Phase != EVoiceChantPhase::Chanting)
	{
		return;
	}

	FVector Origin;
	FVector Dir;
	GetOwnerCastTransform(Origin, Dir);
	ResolveServerChant(false, Origin, Dir);
}

const UVoiceChantRulesDataAsset* UVoiceCastingComponent::GetEffectiveRules(FName SpellId) const
{
	if (const UVoiceSpellDefinitionDataAsset* Spell = FindSpellDefinition(SpellId))
	{
		if (Spell->RulesOverride)
		{
			return Spell->RulesOverride.Get();
		}
	}
	return DefaultChantRules.Get();
}

bool UVoiceCastingComponent::GetEffectiveIncantation(FName SpellId, FName LanguageCode, FString& OutText, FString& OutReadingHint) const
{
	OutText.Reset();
	OutReadingHint.Reset();

	const FName TargetLang = ResolveEffectiveLanguageCode(LanguageCode);
	const UVoiceSpellDefinitionDataAsset* Spell = FindSpellDefinition(SpellId);
	if (!Spell || Spell->bAllowCustomIncantation)
	{
		for (const FVoiceCustomIncantationEntry& Entry : CustomIncantations)
		{
			if (Entry.SpellId == SpellId && !Entry.CustomText.IsEmpty())
			{
				if (Entry.LanguageCode == TargetLang || Entry.LanguageCode.IsNone())
				{
					OutText = Entry.CustomText;
					OutReadingHint = FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(Entry.ReadingHint)
						? FString()
						: Entry.ReadingHint;
					return true;
				}
			}
		}
	}

	if (Spell)
	{
		FVoiceIncantationPreset Preset;
		if (Spell->GetPresetForLanguage(TargetLang, Preset) && !Preset.DisplayText.IsEmpty())
		{
			OutText = Preset.DisplayText;
			OutReadingHint = Preset.PhoneticReading;
			return true;
		}
	}

	return false;
}

bool UVoiceCastingComponent::IsLocalStreamerSafeModeActive() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const UGameInstance* GI = World->GetGameInstance())
		{
			if (const UVoiceRecognizerSubsystem* Subsystem = GI->GetSubsystem<UVoiceRecognizerSubsystem>())
			{
				return Subsystem->IsStreamerSafeSubtitlesEnabled();
			}
		}
	}
	return false;
}

FName UVoiceCastingComponent::GetActiveLanguageCode() const
{
	if (IsOwnerLocallyControlled())
	{
		if (const UWorld* World = GetWorld())
		{
			if (const UGameInstance* GI = World->GetGameInstance())
			{
				if (const UVoiceRecognizerSubsystem* Subsystem = GI->GetSubsystem<UVoiceRecognizerSubsystem>())
				{
					const FName Preferred = Subsystem->GetPreferredLanguageCode();
					if (!Preferred.IsNone())
					{
						return Preferred;
					}
				}
			}
		}
	}
	return DefaultLanguageCode;
}

FName UVoiceCastingComponent::ResolveEffectiveLanguageCode(FName LanguageCodeOverride) const
{
	if (!LanguageCodeOverride.IsNone())
	{
		return FName(*LanguageCodeOverride.ToString().ToLower());
	}
	return GetActiveLanguageCode();
}

FString UVoiceCastingComponent::GetDefaultPresetDisplayText(FName SpellId, FName LanguageCode) const
{
	const FName TargetLang = ResolveEffectiveLanguageCode(LanguageCode);
	if (const UVoiceSpellDefinitionDataAsset* Spell = FindSpellDefinition(SpellId))
	{
		FVoiceIncantationPreset Preset;
		if (Spell->GetPresetForLanguage(TargetLang, Preset) && !Preset.DisplayText.IsEmpty())
		{
			return Preset.DisplayText;
		}
		if (!Spell->DisplayName.IsEmpty())
		{
			return Spell->DisplayName.ToString();
		}
	}
	return SpellId.IsNone() ? FString() : SpellId.ToString();
}

FString UVoiceCastingComponent::GetDisplayIncantationForUI(FName SpellId, FName LanguageCodeOverride) const
{
	const FName EffectiveLang = ResolveEffectiveLanguageCode(LanguageCodeOverride);
	if (!IsOwnerLocallyControlled() && IsLocalStreamerSafeModeActive())
	{
		return GetDefaultPresetDisplayText(SpellId, EffectiveLang);
	}

	FString OutText;
	FString OutReading;
	if (GetEffectiveIncantation(SpellId, EffectiveLang, OutText, OutReading) && !OutText.IsEmpty())
	{
		return OutText;
	}
	return GetDefaultPresetDisplayText(SpellId, EffectiveLang);
}

FString UVoiceCastingComponent::GetReplicatedChantDisplayText() const
{
	if (!IsOwnerLocallyControlled() && IsLocalStreamerSafeModeActive())
	{
		if (ReplicatedChantState.ActiveSpellId.IsNone())
		{
			return FString();
		}
		return GetDefaultPresetDisplayText(ReplicatedChantState.ActiveSpellId, ReplicatedChantState.LanguageCode);
	}
	return ReplicatedChantState.ActiveIncantationText;
}

bool UVoiceCastingComponent::ValidateAndBeginLocalSession(
	FName SpellId,
	FName LanguageCodeOverride,
	EVoiceCastInputMode InputMode,
	FString& OutIncantationText,
	FString& OutReadingHint,
	FName& OutEffectiveLang,
	const UVoiceChantRulesDataAsset*& OutRules)
{
	if (!IsOwnerLocallyControlled())
	{
		return false;
	}

	if (bLocalChantActive || bIsCalibrating || ReplicatedChantState.Phase == EVoiceChantPhase::Chanting)
	{
		return false;
	}

	if (IsHoarse())
	{
		OnVoiceFeedbackChanged.Broadcast(EVoiceChantFeedbackReason::Hoarse);
		return false;
	}

	if (GetRemainingCooldownSeconds() > 0.0f)
	{
		return false;
	}

	if (const AScrubbyPlayerBase* PlayerOwner = Cast<AScrubbyPlayerBase>(GetOwner()))
	{
		if (PlayerOwner->IsRagdolled())
		{
			return false;
		}
	}

	const UVoiceSpellDefinitionDataAsset* Spell = FindSpellDefinition(SpellId);
	if (!Spell)
	{
		UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Chant rejected: SpellId '%s' not found in SpellLibrary."), *SpellId.ToString());
		return false;
	}

	OutEffectiveLang = ResolveEffectiveLanguageCode(LanguageCodeOverride);
	if (!GetEffectiveIncantation(SpellId, OutEffectiveLang, OutIncantationText, OutReadingHint))
	{
		UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Chant rejected: No incantation text found for SpellId '%s' (%s)."),
			*SpellId.ToString(), *OutEffectiveLang.ToString());
		return false;
	}

	const int32 MaxLines = FMath::Clamp(Spell->MaxLineCount, 1, 8);
	OutIncantationText = ClampAndBuildLines(
		OutIncantationText,
		MaxLines,
		OutEffectiveLang.ToString(),
		ActiveLocalLines,
		ActiveLocalLineEndTokenIndices);

	ActiveLocalLineSyllables.Reset(ActiveLocalLines.Num());
	for (const FString& LineText : ActiveLocalLines)
	{
		ActiveLocalLineSyllables.Add(FMath::Max(1, EstimateSyllableCount(LineText, OutEffectiveLang)));
	}

	OutRules = GetEffectiveRules(SpellId);
	const FVoiceChantMatchConfig MatchCfg = OutRules ? OutRules->MatchConfig : FVoiceChantMatchConfig();

	LocalTracker.StartChant(OutIncantationText, OutEffectiveLang.ToString(), MatchCfg, OutReadingHint);
	if (!LocalTracker.IsActive())
	{
		ActiveLocalLines.Reset();
		ActiveLocalLineEndTokenIndices.Reset();
		return false;
	}

	++LocalSessionCounter;
	if (LocalSessionCounter == 0)
	{
		LocalSessionCounter = 1;
	}

	ActiveLocalSessionId = LocalSessionCounter;
	ActiveLocalSpellId = SpellId;
	ActiveLocalLanguage = OutEffectiveLang;
	ActiveLocalInputMode = InputMode;
	bLocalChantActive = true;
	bWaitingForFinalFlush = false;
	LastLocalTranscriptText.Reset();
	LocalPeakMicNormalized = 0.0f;
	LocalChantStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;

	TArray<FString> DisplayTokens;
	DisplayTokens.Reserve(LocalTracker.GetTokens().Num());
	for (const FVoiceChantToken& Tok : LocalTracker.GetTokens())
	{
		DisplayTokens.Add(Tok.DisplayText);
	}

	OnChantStarted.Broadcast(SpellId, DisplayTokens, OutEffectiveLang);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LineResultHoldTimerHandle);
	}

	ActiveLocalLineIndex = 0;
	HoldingResultLineIndex = INDEX_NONE;
	PendingNextLineIndex = INDEX_NONE;
	LastBroadcastChantTier = -1;
	LastBroadcastActiveLineTokensIndex = INDEX_NONE;
	LastBroadcastActiveLineStates.Reset();
	LocalCadenceTokenFloat = 0.0f;
	LastCadenceTokenInt = 0;
	BreathAdvancedLineIndex = 0;
	SyllableAdvancedLineIndex = 0;
	CurrentLineSpeechSeconds = 0.0f;
	CurrentLineSilenceAfterSpeechSeconds = 0.0f;
	CurrentLineSpokenSyllables = 0.0f;
	LastPartialNormalizedForDelta.Reset();
	UpdateLocalChantLineProgress(true);

	Server_StartChant(SpellId, ActiveLocalSessionId, OutEffectiveLang, InputMode);
	return true;
}

bool UVoiceCastingComponent::BeginChant(FName SpellId, FName LanguageCodeOverride)
{
	FString IncantationText;
	FString ReadingHint;
	FName EffectiveLang;
	const UVoiceChantRulesDataAsset* Rules = nullptr;
	if (!ValidateAndBeginLocalSession(SpellId, LanguageCodeOverride, EVoiceCastInputMode::Voice, IncantationText, ReadingHint, EffectiveLang, Rules))
	{
		return false;
	}

	BindToRecognizerSubsystem();
	bIsLocalVADSpeaking = false;
	if (UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get())
	{
		if (Rules)
		{
			Subsystem->ConfigureVAD(Rules->VADConfig);
		}
		const EVoiceActivationMode Mode = Rules ? Rules->DefaultActivationMode : EVoiceActivationMode::PushToChant;
		Subsystem->StartListening(EffectiveLang.ToString(), TEXT(""), Mode);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			LocalSpeechActivityTimerHandle,
			this,
			&UVoiceCastingComponent::HandleLocalSpeechActivityTick,
			0.05f,
			true);
	}

	return true;
}

bool UVoiceCastingComponent::BeginActiveSpellChant(FName LanguageCodeOverride)
{
	const FName ActiveSpell = GetActiveEquippedSpellId();
	if (ActiveSpell.IsNone())
	{
		return false;
	}

	EVoiceCastInputMode CastMode = EVoiceCastInputMode::Voice;
	if (const UWorld* World = GetWorld())
	{
		if (const UGameInstance* GI = World->GetGameInstance())
		{
			if (const UVoiceRecognizerSubsystem* Subsystem = GI->GetSubsystem<UVoiceRecognizerSubsystem>())
			{
				CastMode = Subsystem->GetPreferredCastInputMode();
			}
		}
	}

	switch (CastMode)
	{
	case EVoiceCastInputMode::NoMicHold:
		return BeginNoMicHoldCast(ActiveSpell, LanguageCodeOverride);
	case EVoiceCastInputMode::NoMicTyped:
		return BeginNoMicTypedChant(ActiveSpell, LanguageCodeOverride);
	case EVoiceCastInputMode::Voice:
	default:
		return BeginChant(ActiveSpell, LanguageCodeOverride);
	}
}

TArray<UVoiceSpellDefinitionDataAsset*> UVoiceCastingComponent::GetAllAvailableSpells() const
{
	TArray<UVoiceSpellDefinitionDataAsset*> Result;
	Result.Reserve(SpellLibrary.Num());
	for (const TObjectPtr<UVoiceSpellDefinitionDataAsset>& SpellDef : SpellLibrary)
	{
		if (SpellDef)
		{
			Result.Add(SpellDef.Get());
		}
	}
	return Result;
}

FName UVoiceCastingComponent::GetActiveEquippedSpellId() const
{
	if (EquippedSpellIds.IsValidIndex(ActiveEquippedSlotIndex))
	{
		return EquippedSpellIds[ActiveEquippedSlotIndex];
	}
	if (EquippedSpellIds.Num() > 0)
	{
		return EquippedSpellIds[0];
	}
	return NAME_None;
}

UVoiceSpellDefinitionDataAsset* UVoiceCastingComponent::GetActiveEquippedSpellDefinition() const
{
	const FName ActiveId = GetActiveEquippedSpellId();
	return ActiveId.IsNone() ? nullptr : FindSpellDefinition(ActiveId);
}

bool UVoiceCastingComponent::IsSpellEquipped(FName SpellId) const
{
	return !SpellId.IsNone() && EquippedSpellIds.Contains(SpellId);
}

int32 UVoiceCastingComponent::GetEquippedSlotIndexForSpell(FName SpellId) const
{
	return SpellId.IsNone() ? INDEX_NONE : EquippedSpellIds.Find(SpellId);
}

bool UVoiceCastingComponent::EquipSpell(FName SpellId, int32 TargetSlotIndex)
{
	if ((!IsOwnerLocallyControlled() && GetOwnerRole() != ROLE_Authority) || bLocalChantActive || SpellId.IsNone())
	{
		return false;
	}

	if (!FindSpellDefinition(SpellId))
	{
		UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("EquipSpell rejected: '%s' not found in SpellLibrary."), *SpellId.ToString());
		return false;
	}

	const int32 MaxSlots = FMath::Max(1, MaxEquippedSkills);
	TArray<FName> NextEquipped = EquippedSpellIds;
	int32 NextActiveSlot = ActiveEquippedSlotIndex;

	const int32 ExistingIdx = NextEquipped.Find(SpellId);
	if (ExistingIdx != INDEX_NONE)
	{
		if (TargetSlotIndex >= 0 && TargetSlotIndex < NextEquipped.Num() && TargetSlotIndex != ExistingIdx)
		{
			NextEquipped.Swap(ExistingIdx, TargetSlotIndex);
			NextActiveSlot = TargetSlotIndex;
		}
		else
		{
			NextActiveSlot = ExistingIdx;
		}
	}
	else if (TargetSlotIndex >= 0 && TargetSlotIndex < NextEquipped.Num())
	{
		NextEquipped[TargetSlotIndex] = SpellId;
		NextActiveSlot = TargetSlotIndex;
	}
	else if (NextEquipped.Num() < MaxSlots)
	{
		NextEquipped.Add(SpellId);
		NextActiveSlot = NextEquipped.Num() - 1;
	}
	else
	{
		const int32 ReplaceIdx = FMath::Clamp(ActiveEquippedSlotIndex, 0, MaxSlots - 1);
		if (NextEquipped.IsValidIndex(ReplaceIdx))
		{
			NextEquipped[ReplaceIdx] = SpellId;
			NextActiveSlot = ReplaceIdx;
		}
		else
		{
			NextEquipped.SetNum(1);
			NextEquipped[0] = SpellId;
			NextActiveSlot = 0;
		}
	}

	if (NextEquipped.Num() > MaxSlots)
	{
		NextEquipped.SetNum(MaxSlots);
	}
	NextActiveSlot = NextEquipped.Num() > 0 ? FMath::Clamp(NextActiveSlot, 0, NextEquipped.Num() - 1) : 0;

	if (IsOwnerLocallyControlled())
	{
		if (const UWorld* World = GetWorld())
		{
			if (const UGameInstance* GI = World->GetGameInstance())
			{
				if (UVoiceRecognizerSubsystem* Subsystem = GI->GetSubsystem<UVoiceRecognizerSubsystem>())
				{
					Subsystem->SaveEquippedSpells(NextEquipped, NextActiveSlot);
				}
			}
		}
	}

	if (GetOwnerRole() < ROLE_Authority)
	{
		EquippedSpellIds = NextEquipped;
		ActiveEquippedSlotIndex = NextActiveSlot;
		OnEquippedSpellsChanged.Broadcast(EquippedSpellIds, ActiveEquippedSlotIndex);
		OnActiveSpellChanged.Broadcast(ActiveEquippedSlotIndex, GetActiveEquippedSpellId(), GetActiveEquippedSpellDefinition());
	}

	Server_SetEquippedSpells(NextEquipped, NextActiveSlot);
	return true;
}

bool UVoiceCastingComponent::UnequipSpell(FName SpellId)
{
	if ((!IsOwnerLocallyControlled() && GetOwnerRole() != ROLE_Authority) || bLocalChantActive || SpellId.IsNone())
	{
		return false;
	}

	const int32 RemoveIdx = EquippedSpellIds.Find(SpellId);
	if (RemoveIdx == INDEX_NONE)
	{
		return false;
	}

	TArray<FName> NextEquipped = EquippedSpellIds;
	NextEquipped.RemoveAt(RemoveIdx);
	const int32 NextActiveSlot = NextEquipped.Num() > 0
		? FMath::Clamp(ActiveEquippedSlotIndex >= NextEquipped.Num() ? NextEquipped.Num() - 1 : ActiveEquippedSlotIndex, 0, NextEquipped.Num() - 1)
		: 0;

	if (IsOwnerLocallyControlled())
	{
		if (const UWorld* World = GetWorld())
		{
			if (const UGameInstance* GI = World->GetGameInstance())
			{
				if (UVoiceRecognizerSubsystem* Subsystem = GI->GetSubsystem<UVoiceRecognizerSubsystem>())
				{
					Subsystem->SaveEquippedSpells(NextEquipped, NextActiveSlot);
				}
			}
		}
	}

	if (GetOwnerRole() < ROLE_Authority)
	{
		EquippedSpellIds = NextEquipped;
		ActiveEquippedSlotIndex = NextActiveSlot;
		OnEquippedSpellsChanged.Broadcast(EquippedSpellIds, ActiveEquippedSlotIndex);
		OnActiveSpellChanged.Broadcast(ActiveEquippedSlotIndex, GetActiveEquippedSpellId(), GetActiveEquippedSpellDefinition());
	}

	Server_SetEquippedSpells(NextEquipped, NextActiveSlot);
	return true;
}

bool UVoiceCastingComponent::SelectEquippedSpellSlot(int32 SlotIndex)
{
	if (!IsOwnerLocallyControlled() || bLocalChantActive || !EquippedSpellIds.IsValidIndex(SlotIndex))
	{
		return false;
	}

	if (ActiveEquippedSlotIndex == SlotIndex)
	{
		return true;
	}

	if (const UWorld* World = GetWorld())
	{
		if (const UGameInstance* GI = World->GetGameInstance())
		{
			if (UVoiceRecognizerSubsystem* Subsystem = GI->GetSubsystem<UVoiceRecognizerSubsystem>())
			{
				Subsystem->SaveEquippedSpells(EquippedSpellIds, SlotIndex);
			}
		}
	}

	if (GetOwnerRole() < ROLE_Authority)
	{
		ActiveEquippedSlotIndex = SlotIndex;
		OnEquippedSpellsChanged.Broadcast(EquippedSpellIds, ActiveEquippedSlotIndex);
		OnActiveSpellChanged.Broadcast(ActiveEquippedSlotIndex, GetActiveEquippedSpellId(), GetActiveEquippedSpellDefinition());
	}

	Server_SetActiveSpellSlot(SlotIndex);
	return true;
}

bool UVoiceCastingComponent::CycleEquippedSpell(int32 Direction)
{
	if (!IsOwnerLocallyControlled() || bLocalChantActive || EquippedSpellIds.Num() <= 1)
	{
		return false;
	}

	const int32 Step = (Direction >= 0) ? 1 : -1;
	const int32 Count = EquippedSpellIds.Num();
	const int32 NextIdx = ((ActiveEquippedSlotIndex + Step) % Count + Count) % Count;
	return SelectEquippedSpellSlot(NextIdx);
}

bool UVoiceCastingComponent::BeginNoMicHoldCast(FName SpellId, FName LanguageCodeOverride)
{
	FString IncantationText;
	FString ReadingHint;
	FName EffectiveLang;
	const UVoiceChantRulesDataAsset* Rules = nullptr;
	if (!ValidateAndBeginLocalSession(SpellId, LanguageCodeOverride, EVoiceCastInputMode::NoMicHold, IncantationText, ReadingHint, EffectiveLang, Rules))
	{
		return false;
	}

	UWorld* World = GetWorld();
	LocalNoMicHoldDuration = Rules ? FMath::Max(0.25f, Rules->NoMicHoldChannelSeconds) : 2.0f;
	LocalNoMicHoldStartTime = World ? World->GetTimeSeconds() : 0.0;

	if (World)
	{
		World->GetTimerManager().SetTimer(
			LocalNoMicHoldTimerHandle,
			this,
			&UVoiceCastingComponent::HandleLocalNoMicHoldComplete,
			LocalNoMicHoldDuration,
			false);
	}

	return true;
}

void UVoiceCastingComponent::EndNoMicHoldCast()
{
	if (!IsOwnerLocallyControlled() || !bLocalChantActive || ActiveLocalInputMode != EVoiceCastInputMode::NoMicHold)
	{
		return;
	}

	const UWorld* World = GetWorld();
	const double Elapsed = World ? (World->GetTimeSeconds() - LocalNoMicHoldStartTime) : 0.0;
	if (Elapsed >= (static_cast<double>(LocalNoMicHoldDuration) * 0.95))
	{
		FinishLocalChantSession(true, true);
	}
	else
	{
		CancelChant();
	}
}

void UVoiceCastingComponent::HandleLocalNoMicHoldComplete()
{
	if (!bLocalChantActive || ActiveLocalInputMode != EVoiceCastInputMode::NoMicHold)
	{
		return;
	}

	FinishLocalChantSession(true, true);
}

float UVoiceCastingComponent::GetNoMicHoldProgress() const
{
	if (!bLocalChantActive || ActiveLocalInputMode != EVoiceCastInputMode::NoMicHold)
	{
		return 0.0f;
	}

	const UWorld* World = GetWorld();
	if (!World || LocalNoMicHoldDuration <= 0.0f)
	{
		return 0.0f;
	}

	const float Elapsed = static_cast<float>(World->GetTimeSeconds() - LocalNoMicHoldStartTime);
	return FMath::Clamp(Elapsed / LocalNoMicHoldDuration, 0.0f, 1.0f);
}

bool UVoiceCastingComponent::BeginNoMicTypedChant(FName SpellId, FName LanguageCodeOverride)
{
	FString IncantationText;
	FString ReadingHint;
	FName EffectiveLang;
	const UVoiceChantRulesDataAsset* Rules = nullptr;
	return ValidateAndBeginLocalSession(SpellId, LanguageCodeOverride, EVoiceCastInputMode::NoMicTyped, IncantationText, ReadingHint, EffectiveLang, Rules);
}

void UVoiceCastingComponent::SubmitTypedChantText(const FString& TypedText, bool bIsFinal)
{
	if (!IsOwnerLocallyControlled() || !bLocalChantActive || ActiveLocalInputMode != EVoiceCastInputMode::NoMicTyped || LocalTracker.IsTerminated())
	{
		return;
	}

	LastLocalTranscriptText = TypedText;
	const FString NormText = FVoiceTextNormalizer::NormalizeString(TypedText, ActiveLocalLanguage.ToString());
	OnPartialTranscriptUpdated.Broadcast(TypedText, NormText);

	TArray<FVoiceChantTrackerEvent> Events;
	LocalTracker.ProcessTranscript(TypedText, bIsFinal, Events);
	ProcessTrackerEvents(Events, 0.0f, true);

	if (bLocalChantActive && bIsFinal)
	{
		FinishLocalChantSession(true, LocalTracker.DidSucceed());
	}
}

bool UVoiceCastingComponent::CastTypedChantImmediate(FName SpellId, const FString& TypedText, FName LanguageCodeOverride)
{
	if (!BeginNoMicTypedChant(SpellId, LanguageCodeOverride))
	{
		return false;
	}

	SubmitTypedChantText(TypedText, true);
	return true;
}

void UVoiceCastingComponent::ProcessTrackerEvents(const TArray<FVoiceChantTrackerEvent>& Events, float PeakNormalized, bool bAutoResolveIfTerminated)
{
	const uint8 QuantPeak = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(PeakNormalized * 255.0f), 0, 255));
	for (const FVoiceChantTrackerEvent& Ev : Events)
	{
		if (Ev.EventType == EVoiceChantEventType::WordMatched)
		{
			OnWordMatched.Broadcast(Ev.TokenIndex, Ev.TokenText, Ev.Similarity, Ev.CurrentSpellPower);
			const uint8 QuantSim = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Ev.Similarity * 255.0f), 0, 255));
			Server_ReportChantStep(ActiveLocalSessionId, static_cast<uint8>(Ev.TokenIndex), EVoiceTokenState::Correct, QuantSim, QuantPeak);
		}
		else if (Ev.EventType == EVoiceChantEventType::WordFailed)
		{
			OnWordFailed.Broadcast(Ev.TokenIndex, Ev.TokenText, Ev.SpokenSnippet, Ev.TotalFailures);
			Server_ReportChantStep(ActiveLocalSessionId, static_cast<uint8>(Ev.TokenIndex), EVoiceTokenState::Wrong, 0, 0);
		}
		else if (bAutoResolveIfTerminated && (Ev.EventType == EVoiceChantEventType::ChantCompleted || Ev.EventType == EVoiceChantEventType::ChantFizzled))
		{
			UpdateLocalChantLineProgress(false);
			if (UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get())
			{
				if (Subsystem->IsListening())
				{
					Subsystem->StopListening(false);
				}
			}
			FinishLocalChantSession(true, Ev.bSucceeded);
			return;
		}
	}

	if (bLocalChantActive)
	{
		UpdateLocalChantLineProgress(false);
	}
}

void UVoiceCastingComponent::EndChant(bool bFlushFinal)
{
	if (!IsOwnerLocallyControlled() || !bLocalChantActive)
	{
		return;
	}

	if (ActiveLocalInputMode == EVoiceCastInputMode::NoMicHold)
	{
		EndNoMicHoldCast();
		return;
	}

	if (ActiveLocalInputMode != EVoiceCastInputMode::Voice)
	{
		return;
	}

	if (!bFlushFinal)
	{
		CancelChant();
		return;
	}

	if (LocalTracker.IsTerminated())
	{
		FinishLocalChantSession(false, LocalTracker.DidSucceed());
		return;
	}

	UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get();
	if (Subsystem && Subsystem->IsListening() && Subsystem->IsBackendReady())
	{
		bWaitingForFinalFlush = true;
		Subsystem->StopListening(true);

		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				LocalFlushTimeoutHandle,
				this,
				&UVoiceCastingComponent::HandleLocalFlushTimeout,
				4.5f,
				false);
		}
	}
	else
	{
		if (Subsystem && Subsystem->IsListening())
		{
			Subsystem->StopListening(false);
		}
		TArray<FVoiceChantTrackerEvent> Events;
		LocalTracker.ProcessTranscript(LastLocalTranscriptText, true, Events);
		ProcessTrackerEvents(Events, LocalPeakMicNormalized, false);
		FinishLocalChantSession(true, LocalTracker.DidSucceed());
	}
}

void UVoiceCastingComponent::CancelChant()
{
	if (!IsOwnerLocallyControlled() || !bLocalChantActive)
	{
		return;
	}

	if (UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get())
	{
		Subsystem->CancelListening();
	}

	const uint8 CancelledSession = ActiveLocalSessionId;
	FinishLocalChantSession(false, false);
	Server_CancelChant(CancelledSession);
}

void UVoiceCastingComponent::SetCustomIncantation(const FVoiceCustomIncantationEntry& Entry)
{
	if (!IsOwnerLocallyControlled())
	{
		return;
	}

	FVoiceCustomIncantationEntry CleanEntry = Entry;
	CleanEntry.CustomText = SanitizeIncantationText(Entry.CustomText).Left(MaxCustomIncantationChars);
	CleanEntry.ReadingHint = SanitizeIncantationText(Entry.ReadingHint).Left(MaxCustomIncantationChars);
	if (FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(CleanEntry.ReadingHint))
	{
		CleanEntry.ReadingHint.Reset();
	}
	if (CleanEntry.LanguageCode.IsNone())
	{
		CleanEntry.LanguageCode = GetActiveLanguageCode();
	}

	const FVoiceIncantationValidationResult Validation = ValidateCustomIncantation(
		CleanEntry.SpellId,
		CleanEntry.CustomText,
		CleanEntry.LanguageCode,
		CleanEntry.ReadingHint);
	if (!Validation.bIsValid)
	{
		UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Rejected custom incantation for '%s': %s"),
			*CleanEntry.SpellId.ToString(),
			*Validation.ErrorReason.ToString());
		OnCustomIncantationRejected.Broadcast(CleanEntry.SpellId, Validation.ErrorReason);
		return;
	}

	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UVoiceRecognizerSubsystem* Subsystem = GI->GetSubsystem<UVoiceRecognizerSubsystem>())
			{
				Subsystem->SaveCustomIncantationEntry(CleanEntry);
			}
		}
	}

	Server_SetCustomIncantation(CleanEntry);
}

void UVoiceCastingComponent::SetCustomIncantationLines(FName SpellId, const TArray<FString>& Lines, FName LanguageCodeOverride, const FString& ReadingHint)
{
	const UVoiceSpellDefinitionDataAsset* Spell = FindSpellDefinition(SpellId);
	const int32 MaxLines = Spell ? FMath::Clamp(Spell->MaxLineCount, 1, 8) : 8;

	TArray<FString> CappedLines;
	for (const FString& RawLine : Lines)
	{
		const FString Trimmed = RawLine.TrimStartAndEnd();
		if (!Trimmed.IsEmpty())
		{
			CappedLines.Add(Trimmed);
			if (CappedLines.Num() >= MaxLines)
			{
				break;
			}
		}
	}

	FVoiceCustomIncantationEntry Entry;
	Entry.SpellId = SpellId;
	Entry.CustomText = JoinIncantationLines(CappedLines);
	Entry.ReadingHint = ReadingHint;
	Entry.LanguageCode = ResolveEffectiveLanguageCode(LanguageCodeOverride);

	if (Entry.ReadingHint.IsEmpty())
	{
		for (const FVoiceCustomIncantationEntry& Existing : CustomIncantations)
		{
			if (Existing.SpellId == Entry.SpellId && Existing.LanguageCode == Entry.LanguageCode
				&& Existing.CustomText == Entry.CustomText && !Existing.ReadingHint.IsEmpty())
			{
				Entry.ReadingHint = Existing.ReadingHint;
				break;
			}
		}
	}

	SetCustomIncantation(Entry);
}

TArray<FString> UVoiceCastingComponent::SplitIncantationIntoLines(const FString& IncantationText)
{
	FString Normalized = IncantationText;
	Normalized.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
	Normalized.ReplaceInline(TEXT("\r"), TEXT("\n"));

	TArray<FString> RawLines;
	Normalized.ParseIntoArray(RawLines, TEXT("\n"), false);

	TArray<FString> CleanLines;
	CleanLines.Reserve(RawLines.Num());
	for (FString Line : RawLines)
	{
		Line.TrimStartAndEndInline();
		if (!Line.IsEmpty())
		{
			CleanLines.Add(MoveTemp(Line));
		}
	}
	return CleanLines;
}

FString UVoiceCastingComponent::JoinIncantationLines(const TArray<FString>& Lines)
{
	TArray<FString> CleanLines;
	CleanLines.Reserve(Lines.Num());
	for (FString Line : Lines)
	{
		Line.TrimStartAndEndInline();
		if (!Line.IsEmpty())
		{
			CleanLines.Add(MoveTemp(Line));
		}
	}
	return FString::Join(CleanLines, TEXT("\n"));
}

TArray<FString> UVoiceCastingComponent::GetIncantationLinesForUI(FName SpellId, FName LanguageCodeOverride) const
{
	return SplitIncantationIntoLines(GetDisplayIncantationForUI(SpellId, LanguageCodeOverride));
}

void UVoiceCastingComponent::GetActiveChantLineInfo(int32& OutCurrentLineIndex, int32& OutTotalLines, FString& OutCurrentLineText, FString& OutNextLineText) const
{
	OutTotalLines = ActiveLocalLines.Num();
	if (!bLocalChantActive || OutTotalLines == 0)
	{
		OutCurrentLineIndex = 0;
		OutCurrentLineText.Reset();
		OutNextLineText.Reset();
		return;
	}

	OutCurrentLineIndex = FMath::Clamp(ActiveLocalLineIndex, 0, OutTotalLines - 1);
	OutCurrentLineText = ActiveLocalLines[OutCurrentLineIndex];
	OutNextLineText = ActiveLocalLines.IsValidIndex(OutCurrentLineIndex + 1) ? ActiveLocalLines[OutCurrentLineIndex + 1] : FString();
}

int32 UVoiceCastingComponent::ComputeCurrentMatchedSyllables() const
{
	if (!bLocalChantActive)
	{
		return 0;
	}

	FString MatchedText;
	for (const FVoiceChantToken& Tok : LocalTracker.GetTokens())
	{
		if (Tok.State == EVoiceTokenState::Correct)
		{
			if (!MatchedText.IsEmpty())
			{
				MatchedText.AppendChar(TEXT(' '));
			}
			MatchedText.Append(Tok.DisplayText);
		}
	}

	return EstimateSyllableCount(MatchedText, ActiveLocalLanguage);
}

FString UVoiceCastingComponent::ClampAndBuildLines(
	const FString& InText,
	int32 MaxLines,
	const FString& LangStr,
	TArray<FString>& OutLines,
	TArray<int32>& OutEndTokenIndices)
{
	OutLines = SplitIncantationIntoLines(InText);
	const int32 SafeMaxLines = FMath::Clamp(MaxLines, 1, 8);
	if (OutLines.Num() > SafeMaxLines)
	{
		OutLines.SetNum(SafeMaxLines);
	}

	OutEndTokenIndices.Reset();
	int32 CumulativeTokens = 0;
	for (const FString& Line : OutLines)
	{
		const TArray<FVoiceChantToken> LineTokens = FVoiceTextNormalizer::TokenizeIncantation(Line, LangStr, TEXT(""));
		CumulativeTokens += LineTokens.Num();
		OutEndTokenIndices.Add(CumulativeTokens);
	}

	return JoinIncantationLines(OutLines);
}

int32 UVoiceCastingComponent::EvaluateCleanLinesCompleted(
	const TArray<FString>& Lines,
	const TArray<int32>& LineEndTokenIndices,
	const TArray<FVoiceChantToken>& Tokens,
	const TArray<uint8>* ServerFlagsOrNull,
	FName LanguageCode,
	int32 MaxMistakesPerLine,
	int32 MinSyllablesPerLine,
	int32 MinWordsPerLine,
	bool bSoftenShortFillers,
	int32 CommittedTokenCount)
{
	if (Lines.IsEmpty() || LineEndTokenIndices.Num() != Lines.Num() || Tokens.IsEmpty())
	{
		return 0;
	}

	const int32 FlagCount = ServerFlagsOrNull ? ServerFlagsOrNull->Num() : Tokens.Num();
	int32 LastMatchedIdx = INDEX_NONE;
	for (int32 i = FMath::Min(Tokens.Num(), FlagCount) - 1; i >= 0; --i)
	{
		const bool bMatched = ServerFlagsOrNull
			? ((*ServerFlagsOrNull)[i] == 1)
			: (Tokens[i].State == EVoiceTokenState::Correct);
		if (bMatched)
		{
			LastMatchedIdx = i;
			break;
		}
	}

	if (LastMatchedIdx == INDEX_NONE)
	{
		return 0;
	}

	const FString LangStr = LanguageCode.ToString();
	int32 CleanLines = 0;
	for (int32 LineIdx = 0; LineIdx < Lines.Num(); ++LineIdx)
	{
		const int32 LineStart = (LineIdx > 0) ? LineEndTokenIndices[LineIdx - 1] : 0;
		const int32 LineEnd = FMath::Min(LineEndTokenIndices[LineIdx], FMath::Min(Tokens.Num(), FlagCount));
		const int32 LineTokenCount = LineEnd - LineStart;
		if (LineTokenCount <= 0)
		{
			continue;
		}
		if (CommittedTokenCount != INDEX_NONE && CommittedTokenCount < LineEnd)
		{
			break;
		}

		int32 LineMatchedTokens = 0;
		int32 LineMistakes = 0;
		FString LineMatchedText;

		for (int32 TokIdx = LineStart; TokIdx < LineEnd; ++TokIdx)
		{
			const bool bIsMatched = ServerFlagsOrNull
				? ((*ServerFlagsOrNull)[TokIdx] == 1)
				: (Tokens[TokIdx].State == EVoiceTokenState::Correct);
			const bool bIsWrong = ServerFlagsOrNull
				? ((*ServerFlagsOrNull)[TokIdx] == 2)
				: (Tokens[TokIdx].State == EVoiceTokenState::Wrong);

			if (bIsMatched)
			{
				++LineMatchedTokens;
				if (!LineMatchedText.IsEmpty())
				{
					LineMatchedText.AppendChar(TEXT(' '));
				}
				LineMatchedText.Append(Tokens[TokIdx].DisplayText);
			}
			else if (bIsWrong && TokIdx < LastMatchedIdx)
			{
				const bool bSoftFiller = bSoftenShortFillers
					&& FVoiceTextNormalizer::IsShortFillerToken(Tokens[TokIdx].NormalizedText, LangStr);
				if (!bSoftFiller)
				{
					++LineMistakes;
				}
			}
		}

		const int32 LineSyllables = EstimateSyllableCount(LineMatchedText, LanguageCode);
		const bool bSingleLineOneWordFallback = (Lines.Num() == 1 && LineIdx == 0 && LineTokenCount == 1 && LineMatchedTokens == 1 && LineSyllables >= 2);
		const bool bEnoughWords = bSingleLineOneWordFallback || (LineMatchedTokens >= MinWordsPerLine && (LineMatchedTokens * 4) >= (LineTokenCount * 3));
		const bool bEnoughSyllables = (LineSyllables >= MinSyllablesPerLine) || bSingleLineOneWordFallback;
		if (bEnoughWords && bEnoughSyllables && LineMistakes <= MaxMistakesPerLine)
		{
			++CleanLines;
		}
	}

	return CleanLines;
}

int32 UVoiceCastingComponent::GetCurrentCleanLinesCompleted() const
{
	if (!bLocalChantActive)
	{
		return 0;
	}

	const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(ActiveLocalSpellId);
	const int32 MaxMistakesPerLine = Rules ? Rules->MaxMistakesPerLine : 2;
	const int32 MinSyllablesPerLine = Rules ? Rules->MinSyllablesPerLine : 3;
	const int32 MinWordsPerLine = Rules ? Rules->MinWordsPerLine : 2;
	const bool bSoftenFillers = Rules ? Rules->MatchConfig.bSoftenShortFillerFailures : true;

	const int32 CommittedCount = LocalTracker.IsTerminated() ? INDEX_NONE : LocalTracker.GetCommittedTargetIndex();
	return EvaluateCleanLinesCompleted(
		ActiveLocalLines,
		ActiveLocalLineEndTokenIndices,
		LocalTracker.GetTokens(),
		nullptr,
		ActiveLocalLanguage,
		MaxMistakesPerLine,
		MinSyllablesPerLine,
		MinWordsPerLine,
		bSoftenFillers,
		CommittedCount);
}

float UVoiceCastingComponent::GetCurrentLinePowerMultiplier() const
{
	if (!bLocalChantActive)
	{
		return 1.0f;
	}

	const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(ActiveLocalSpellId);
	const FVoiceChantMatchConfig MatchCfg = Rules ? Rules->MatchConfig : FVoiceChantMatchConfig();
	const int32 ValidatedSyllables = ComputeValidatedSyllablesFromTokens(LocalTracker.GetTokens(), ActiveLocalLanguage);
	return ComputeSpellPowerFromSyllables(
		ValidatedSyllables,
		MatchCfg.BaseSpellPower,
		MatchCfg.MinSpellPower,
		MatchCfg.MaxSpellPower);
}

int32 UVoiceCastingComponent::GetCurrentMatchedTier() const
{
	if (!bLocalChantActive)
	{
		return 0;
	}

	const int32 ValidatedSyllables = ComputeValidatedSyllablesFromTokens(LocalTracker.GetTokens(), ActiveLocalLanguage);
	if (ValidatedSyllables <= 0)
	{
		return 0;
	}

	return ComputePowerTierFromSyllables(ValidatedSyllables);
}

TArray<FVoiceChantToken> UVoiceCastingComponent::GetActiveLineTokens() const
{
	TArray<FVoiceChantToken> OutTokens;
	const int32 DisplayLineIdx = (HoldingResultLineIndex != INDEX_NONE) ? HoldingResultLineIndex : ActiveLocalLineIndex;
	if (!bLocalChantActive || !ActiveLocalLineEndTokenIndices.IsValidIndex(DisplayLineIdx))
	{
		return OutTokens;
	}

	const TArray<FVoiceChantToken>& AllTokens = LocalTracker.GetTokens();
	const int32 LineStart = (DisplayLineIdx > 0) ? ActiveLocalLineEndTokenIndices[DisplayLineIdx - 1] : 0;
	const int32 LineEnd = FMath::Min(ActiveLocalLineEndTokenIndices[DisplayLineIdx], AllTokens.Num());
	if (LineEnd <= LineStart)
	{
		return OutTokens;
	}

	const bool bRevealColors = !bRevealLineColorsOnlyOnLineComplete
		|| (HoldingResultLineIndex != INDEX_NONE)
		|| LocalTracker.IsTerminated();
	const int32 CommittedTargetIdx = LocalTracker.GetCommittedTargetIndex();
	const int32 CadenceCursorIdx = bEnableSpeechCadenceKaraokePacer
		? FMath::Max(CommittedTargetIdx, FMath::FloorToInt(LocalCadenceTokenFloat))
		: CommittedTargetIdx;

	OutTokens.Reserve(LineEnd - LineStart);
	for (int32 Idx = LineStart; Idx < LineEnd; ++Idx)
	{
		FVoiceChantToken TokenCopy = AllTokens[Idx];
		if (bHidePerWordColorsWhileChanting)
		{
			TokenCopy.State = EVoiceTokenState::Pending;
		}
		else if (!bRevealColors)
		{
			TokenCopy.State = EVoiceTokenState::Pending;
		}
		else if (bRevealLineColorsOnlyOnLineComplete)
		{
			TokenCopy.State = (TokenCopy.State == EVoiceTokenState::Correct)
				? EVoiceTokenState::Correct
				: EVoiceTokenState::Wrong;
		}
		else if (bIsLocalVADSpeaking
			&& !LocalTracker.IsTerminated()
			&& TokenCopy.State == EVoiceTokenState::Pending
			&& Idx >= CommittedTargetIdx
			&& Idx <= CadenceCursorIdx)
		{
			TokenCopy.State = EVoiceTokenState::InProgress;
		}
		OutTokens.Add(MoveTemp(TokenCopy));
	}

	return OutTokens;
}

FLinearColor UVoiceCastingComponent::GetTokenStateColor(EVoiceTokenState State)
{
	switch (State)
	{
	case EVoiceTokenState::Correct:
		return FLinearColor(0.20f, 0.92f, 0.35f, 1.0f);
	case EVoiceTokenState::Wrong:
		return FLinearColor(0.95f, 0.22f, 0.22f, 1.0f);
	case EVoiceTokenState::InProgress:
		return FLinearColor(1.0f, 0.85f, 0.25f, 1.0f);
	case EVoiceTokenState::Pending:
	default:
		return FLinearColor(0.92f, 0.92f, 0.92f, 1.0f);
	}
}

TArray<FVoiceChantDialogueLine> UVoiceCastingComponent::GetActiveChantDialogueLines() const
{
	TArray<FVoiceChantDialogueLine> OutLines;
	if (!bLocalChantActive || ActiveLocalLines.IsEmpty())
	{
		return OutLines;
	}

	OutLines.Reserve(ActiveLocalLines.Num());
	const int32 ClampedActiveIdx = FMath::Clamp(ActiveLocalLineIndex, 0, ActiveLocalLines.Num() - 1);
	for (int32 Idx = 0; Idx < ActiveLocalLines.Num(); ++Idx)
	{
		FVoiceChantDialogueLine Entry;
		Entry.LineIndex = Idx;
		Entry.LineText = ActiveLocalLines[Idx];
		if (Idx < ClampedActiveIdx)
		{
			Entry.State = EVoiceChantLineState::Completed;
		}
		else if (Idx == ClampedActiveIdx)
		{
			Entry.State = EVoiceChantLineState::Active;
		}
		else
		{
			Entry.State = EVoiceChantLineState::Upcoming;
		}
		OutLines.Add(MoveTemp(Entry));
	}

	return OutLines;
}

FLinearColor UVoiceCastingComponent::GetDialogueLineStateColor(EVoiceChantLineState State)
{
	switch (State)
	{
	case EVoiceChantLineState::Active:
		return FLinearColor(1.0f, 0.92f, 0.55f, 1.0f);
	case EVoiceChantLineState::Completed:
		return FLinearColor(0.65f, 0.85f, 0.70f, 0.45f);
	case EVoiceChantLineState::Upcoming:
	default:
		return FLinearColor(0.95f, 0.95f, 0.95f, 0.65f);
	}
}

void UVoiceCastingComponent::UpdateLocalChantLineProgress(bool bForceBroadcast)
{
	if (!bLocalChantActive || ActiveLocalLines.IsEmpty())
	{
		return;
	}

	const int32 CommittedIdx = LocalTracker.GetCommittedTargetIndex();
	const int32 DisplayCursorIdx = bEnableSpeechCadenceKaraokePacer
		? FMath::Max(CommittedIdx, FMath::FloorToInt(LocalCadenceTokenFloat))
		: CommittedIdx;
	const int32 SearchStartLine = (HoldingResultLineIndex != INDEX_NONE) ? HoldingResultLineIndex : ActiveLocalLineIndex;
	int32 NewLineIdx = SearchStartLine;
	const UVoiceChantRulesDataAsset* LineRules = GetEffectiveRules(ActiveLocalSpellId);
	const float MinLineRatio = LineRules ? LineRules->MinLineMatchRatioForCompletion : 0.35f;
	const TArray<FVoiceChantToken>& TrackerTokens = LocalTracker.GetTokens();
	while (ActiveLocalLineEndTokenIndices.IsValidIndex(NewLineIdx)
		&& NewLineIdx + 1 < ActiveLocalLines.Num())
	{
		const int32 LineStartToken = (NewLineIdx > 0) ? ActiveLocalLineEndTokenIndices[NewLineIdx - 1] : 0;
		const int32 LineEndToken = ActiveLocalLineEndTokenIndices[NewLineIdx];
		const int32 LineTokenCount = FMath::Max(1, LineEndToken - LineStartToken);
		const int32 EffectivePreAdvance = (bHidePerWordColorsWhileChanting || !bRevealLineColorsOnlyOnLineComplete)
			? FMath::Min(TeleprompterPreAdvanceTokens, FMath::Max(0, LineTokenCount - 1))
			: 0;
		const int32 AdvanceThreshold = LineEndToken - EffectivePreAdvance;

		int32 LineMatched = 0;
		for (int32 i = LineStartToken; i < FMath::Min(LineEndToken, TrackerTokens.Num()); ++i)
		{
			if (TrackerTokens[i].State == EVoiceTokenState::Correct)
			{
				++LineMatched;
			}
		}
		const int32 RequiredLineMatches = (MinLineRatio > 0.0f)
			? FMath::Clamp(FMath::CeilToInt(static_cast<float>(LineTokenCount) * MinLineRatio), 1, LineTokenCount)
			: 0;
		if (DisplayCursorIdx < AdvanceThreshold || LineMatched < RequiredLineMatches)
		{
			break;
		}
		++NewLineIdx;
	}
	const int32 ForcedAdvanceLine = FMath::Max(BreathAdvancedLineIndex, SyllableAdvancedLineIndex);
	NewLineIdx = FMath::Clamp(FMath::Max(NewLineIdx, ForcedAdvanceLine), 0, ActiveLocalLines.Num() - 1);
	if (!bForceBroadcast)
	{
		NewLineIdx = FMath::Min(NewLineIdx, ActiveLocalLineIndex + 1);
	}

	if (HoldingResultLineIndex != INDEX_NONE)
	{
		if (NewLineIdx > HoldingResultLineIndex)
		{
			PendingNextLineIndex = FMath::Max(PendingNextLineIndex, NewLineIdx);
		}
		return;
	}

	if (!bForceBroadcast
		&& !bHidePerWordColorsWhileChanting
		&& bRevealLineColorsOnlyOnLineComplete
		&& LineResultHoldDuration > 0.0f
		&& NewLineIdx > ActiveLocalLineIndex
		&& !LocalTracker.IsTerminated())
	{
		if (UWorld* World = GetWorld())
		{
			HoldingResultLineIndex = ActiveLocalLineIndex;
			PendingNextLineIndex = NewLineIdx;
			World->GetTimerManager().SetTimer(
				LineResultHoldTimerHandle,
				this,
				&UVoiceCastingComponent::HandleLineResultHoldElapsed,
				LineResultHoldDuration,
				false);

			const TArray<FVoiceChantToken> HeldTokens = GetActiveLineTokens();
			LastBroadcastActiveLineTokensIndex = HoldingResultLineIndex;
			LastBroadcastActiveLineStates.Reset(HeldTokens.Num());
			for (const FVoiceChantToken& Tok : HeldTokens)
			{
				LastBroadcastActiveLineStates.Add(Tok.State);
			}
			OnActiveLineTokensUpdated.Broadcast(HoldingResultLineIndex, HeldTokens);
			return;
		}
	}

	const int32 CurrentTier = GetCurrentMatchedTier();
	const bool bLineChanged = (NewLineIdx != ActiveLocalLineIndex);
	const bool bLineOrTierChanged = bForceBroadcast || bLineChanged || CurrentTier != LastBroadcastChantTier;
	ActiveLocalLineIndex = NewLineIdx;
	if (bLineChanged)
	{
		CurrentLineSpeechSeconds = 0.0f;
		CurrentLineSilenceAfterSpeechSeconds = 0.0f;
		CurrentLineSpokenSyllables = 0.0f;
		BreathAdvancedLineIndex = FMath::Max(BreathAdvancedLineIndex, ActiveLocalLineIndex);
		SyllableAdvancedLineIndex = FMath::Max(SyllableAdvancedLineIndex, ActiveLocalLineIndex);
	}
	if (bLineOrTierChanged)
	{
		LastBroadcastChantTier = CurrentTier;

		const FString CurrentLineText = ActiveLocalLines[ActiveLocalLineIndex];
		const FString NextLineText = ActiveLocalLines.IsValidIndex(ActiveLocalLineIndex + 1) ? ActiveLocalLines[ActiveLocalLineIndex + 1] : FString();
		const int32 LineTargetSyl = ActiveLocalLineSyllables.IsValidIndex(ActiveLocalLineIndex) ? ActiveLocalLineSyllables[ActiveLocalLineIndex] : 0;
		UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("[Teleprompter] Line %d/%d | Matched=%d/%d | LineSyl=%d | Mult=%.2fx | Tier=%d | Current='%s'"),
			ActiveLocalLineIndex + 1,
			ActiveLocalLines.Num(),
			LocalTracker.GetMatchedCount(),
			LocalTracker.GetTokens().Num(),
			LineTargetSyl,
			GetCurrentLinePowerMultiplier(),
			CurrentTier,
			*CurrentLineText);
		OnChantLineChanged.Broadcast(ActiveLocalLineIndex, ActiveLocalLines.Num(), CurrentLineText, NextLineText, CurrentTier);
		OnChantDialogueLinesUpdated.Broadcast(GetActiveChantDialogueLines(), ActiveLocalLineIndex, CurrentTier);
	}

	const TArray<FVoiceChantToken> ActiveTokens = GetActiveLineTokens();
	bool bTokensChanged = bForceBroadcast
		|| (ActiveLocalLineIndex != LastBroadcastActiveLineTokensIndex)
		|| (ActiveTokens.Num() != LastBroadcastActiveLineStates.Num());
	if (!bTokensChanged)
	{
		for (int32 Idx = 0; Idx < ActiveTokens.Num(); ++Idx)
		{
			if (ActiveTokens[Idx].State != LastBroadcastActiveLineStates[Idx])
			{
				bTokensChanged = true;
				break;
			}
		}
	}

	if (bTokensChanged)
	{
		LastBroadcastActiveLineTokensIndex = ActiveLocalLineIndex;
		LastBroadcastActiveLineStates.Reset(ActiveTokens.Num());
		for (const FVoiceChantToken& Tok : ActiveTokens)
		{
			LastBroadcastActiveLineStates.Add(Tok.State);
		}
		OnActiveLineTokensUpdated.Broadcast(ActiveLocalLineIndex, ActiveTokens);
	}
}

void UVoiceCastingComponent::HandleLineResultHoldElapsed()
{
	HoldingResultLineIndex = INDEX_NONE;
	if (!bLocalChantActive)
	{
		PendingNextLineIndex = INDEX_NONE;
		return;
	}

	if (PendingNextLineIndex != INDEX_NONE && !ActiveLocalLines.IsEmpty())
	{
		ActiveLocalLineIndex = FMath::Clamp(PendingNextLineIndex, 0, ActiveLocalLines.Num() - 1);
	}
	PendingNextLineIndex = INDEX_NONE;
	UpdateLocalChantLineProgress(true);
}

void UVoiceCastingComponent::SyncSavedCustomIncantationsToServer()
{
	if (bHasSyncedSavedIncantations)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(InitialSyncTimerHandle);
		}
		return;
	}

	if (!IsOwnerLocallyControlled())
	{
		return;
	}

	bHasSyncedSavedIncantations = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(InitialSyncTimerHandle);
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UVoiceRecognizerSubsystem* Subsystem = GI->GetSubsystem<UVoiceRecognizerSubsystem>())
			{
				for (const FVoiceCustomIncantationEntry& Entry : Subsystem->GetSavedCustomIncantations())
				{
					if (FindSpellDefinition(Entry.SpellId))
					{
						Server_SetCustomIncantation(Entry);
					}
				}

				const TArray<FName>& SavedEquipped = Subsystem->GetSavedEquippedSpells();
				TArray<FName> ValidEquipped;
				const int32 MaxSlots = FMath::Max(1, MaxEquippedSkills);
				for (const FName& Id : SavedEquipped)
				{
					if (ValidEquipped.Num() >= MaxSlots)
					{
						break;
					}
					if (!Id.IsNone() && FindSpellDefinition(Id))
					{
						ValidEquipped.AddUnique(Id);
					}
				}

				if (ValidEquipped.Num() > 0)
				{
					const int32 ClampedSlot = FMath::Clamp(Subsystem->GetSavedActiveSpellSlotIndex(), 0, ValidEquipped.Num() - 1);
					Server_SetEquippedSpells(ValidEquipped, ClampedSlot);
				}
				else if (bAutoEquipDefaultSpell && EquippedSpellIds.IsEmpty())
				{
					for (const TObjectPtr<UVoiceSpellDefinitionDataAsset>& SpellDef : SpellLibrary)
					{
						if (SpellDef && !SpellDef->SpellId.IsNone())
						{
							Server_SetEquippedSpells({ SpellDef->SpellId }, 0);
							break;
						}
					}
				}
			}
		}
	}
}

bool UVoiceCastingComponent::BeginCalibrateCustomIncantation(FName SpellId, const FString& CustomText, FName LanguageCodeOverride)
{
	if (!IsOwnerLocallyControlled() || bLocalChantActive || bIsCalibrating)
	{
		return false;
	}

	const UVoiceSpellDefinitionDataAsset* Spell = FindSpellDefinition(SpellId);
	if (!Spell || !Spell->bAllowCustomIncantation)
	{
		return false;
	}

	const FString CleanCustom = SanitizeIncantationText(CustomText).Left(MaxCustomIncantationChars);
	if (CleanCustom.IsEmpty())
	{
		return false;
	}

	const FName EffectiveLang = ResolveEffectiveLanguageCode(LanguageCodeOverride);
	bIsCalibrating = true;
	bWaitingForCalibrationFlush = false;
	bSaveCalibrationOnComplete = true;
	CalibrationSpellId = SpellId;
	CalibrationLanguage = EffectiveLang;
	CalibrationCustomText = CleanCustom;
	LastCalibrationTranscript.Reset();

	BindToRecognizerSubsystem();
	if (UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get())
	{
		if (const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(SpellId))
		{
			Subsystem->ConfigureVAD(Rules->VADConfig);
		}
		// Leave InitialPrompt empty during calibration so Whisper reveals its natural phonetic spelling.
		return Subsystem->StartListening(EffectiveLang.ToString(), TEXT(""), EVoiceActivationMode::PushToChant);
	}

	bIsCalibrating = false;
	return false;
}

void UVoiceCastingComponent::EndCalibrateCustomIncantation(bool bSaveToServer)
{
	if (!IsOwnerLocallyControlled() || !bIsCalibrating)
	{
		return;
	}

	bSaveCalibrationOnComplete = bSaveToServer;
	UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get();
	if (Subsystem && Subsystem->IsListening() && Subsystem->IsBackendReady())
	{
		bWaitingForCalibrationFlush = true;
		Subsystem->StopListening(true);
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				CalibrationFlushTimeoutHandle,
				this,
				&UVoiceCastingComponent::HandleCalibrationTimeout,
				2.5f,
				false);
		}
	}
	else
	{
		FinishCalibrationSession(!LastCalibrationTranscript.IsEmpty());
	}
}

void UVoiceCastingComponent::CancelCalibration()
{
	if (!IsOwnerLocallyControlled() || !bIsCalibrating)
	{
		return;
	}

	if (UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get())
	{
		Subsystem->CancelListening();
	}
	bSaveCalibrationOnComplete = false;
	FinishCalibrationSession(false);
}

void UVoiceCastingComponent::Debug_InjectTranscript(const FString& MockTranscript, bool bIsFinal)
{
	if (!IsOwnerLocallyControlled() || (!bLocalChantActive && !bIsCalibrating))
	{
		return;
	}

	FVoiceTranscriptPacket MockPacket;
	MockPacket.RawText = MockTranscript;
	MockPacket.LanguageCode = bIsCalibrating ? CalibrationLanguage.ToString() : ActiveLocalLanguage.ToString();
	MockPacket.bIsFinal = bIsFinal;
	MockPacket.bRejectedAsSilence = false;

	bProcessingMockTranscript = true;
	HandleSubsystemTranscript(MockPacket);
	bProcessingMockTranscript = false;
}

void UVoiceCastingComponent::BindToRecognizerSubsystem()
{
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UVoiceRecognizerSubsystem* Subsystem = GI->GetSubsystem<UVoiceRecognizerSubsystem>())
			{
				if (BoundRecognizerSubsystem.Get() != Subsystem)
				{
					UnbindFromRecognizerSubsystem();
					Subsystem->OnTranscriptReceived.AddUniqueDynamic(this, &UVoiceCastingComponent::HandleSubsystemTranscript);
					Subsystem->OnVADStateChanged.AddUniqueDynamic(this, &UVoiceCastingComponent::HandleSubsystemVADChanged);
					BoundRecognizerSubsystem = Subsystem;
				}
			}
		}
	}
}

void UVoiceCastingComponent::UnbindFromRecognizerSubsystem()
{
	if (UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get())
	{
		Subsystem->OnTranscriptReceived.RemoveDynamic(this, &UVoiceCastingComponent::HandleSubsystemTranscript);
		Subsystem->OnVADStateChanged.RemoveDynamic(this, &UVoiceCastingComponent::HandleSubsystemVADChanged);
	}
	BoundRecognizerSubsystem.Reset();
}

void UVoiceCastingComponent::HandleSubsystemVADChanged(EVoiceVADState NewState)
{
	bIsLocalVADSpeaking = (NewState == EVoiceVADState::Speech);

	if (bLocalChantActive)
	{
		UpdateLocalChantLineProgress(false);
	}
}

void UVoiceCastingComponent::HandleLocalSpeechActivityTick()
{
	if (!bLocalChantActive || ActiveLocalInputMode != EVoiceCastInputMode::Voice)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(LocalSpeechActivityTimerHandle);
		}
		return;
	}

	const UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get();
	const float MicLevel = Subsystem ? Subsystem->GetCurrentMicLevelNormalized() : 0.0f;
	const bool bSpeakingNow = bIsLocalVADSpeaking || (MicLevel >= BreathSpeechMicThreshold);

	if (!LocalTracker.IsTerminated() && !bWaitingForFinalFlush)
	{
		if (MicLevel >= BreathSpeechMicThreshold)
		{
			CurrentLineSpeechSeconds += 0.05f;
			CurrentLineSilenceAfterSpeechSeconds = 0.0f;
		}
		else if (CurrentLineSpeechSeconds > 0.0f)
		{
			CurrentLineSilenceAfterSpeechSeconds += 0.05f;
		}

		if (bAdvanceLineOnBreathPause && (ActiveLocalLineIndex + 1 < ActiveLocalLines.Num()))
		{
			int32 LineTokenCount = 2;
			if (ActiveLocalLineEndTokenIndices.IsValidIndex(ActiveLocalLineIndex))
			{
				const int32 LineStart = (ActiveLocalLineIndex > 0) ? ActiveLocalLineEndTokenIndices[ActiveLocalLineIndex - 1] : 0;
				const int32 LineEnd = FMath::Min(ActiveLocalLineEndTokenIndices[ActiveLocalLineIndex], LocalTracker.GetTokens().Num());
				LineTokenCount = FMath::Max(1, LineEnd - LineStart);
			}

			const float RequiredSpeechSec = FMath::Clamp(
				MinLineSpeechSecondsForBreathAdvance + (static_cast<float>(FMath::Max(0, LineTokenCount - 2)) * 0.12f),
				MinLineSpeechSecondsForBreathAdvance,
				1.10f);

			if (CurrentLineSpeechSeconds >= RequiredSpeechSec && CurrentLineSilenceAfterSpeechSeconds >= BreathPauseSecondsToAdvanceLine)
			{
				BreathAdvancedLineIndex = FMath::Max(BreathAdvancedLineIndex, ActiveLocalLineIndex + 1);
				CurrentLineSpeechSeconds = 0.0f;
				CurrentLineSilenceAfterSpeechSeconds = 0.0f;
				UpdateLocalChantLineProgress(false);
			}
		}
		else if (bAutoCastOnFinalLineComplete && !ActiveLocalLines.IsEmpty() && (ActiveLocalLineIndex == ActiveLocalLines.Num() - 1))
		{
			const int32 TargetFinalSyl = ActiveLocalLineSyllables.IsValidIndex(ActiveLocalLineIndex)
				? FMath::Max(2, ActiveLocalLineSyllables[ActiveLocalLineIndex])
				: 4;
			const float MinFinalSpeechSec = FMath::Clamp(static_cast<float>(TargetFinalSyl) * 0.16f, 0.35f, 1.20f);
			if (CurrentLineSpeechSeconds >= MinFinalSpeechSec && CurrentLineSilenceAfterSpeechSeconds >= FinalLineEndSilenceSecondsToAutoCast)
			{
				bool bReachedFinal = false;
				if (EvaluateLocalChantCompletion(bReachedFinal))
				{
					UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("[VoiceCasting] Auto-casting on final line end-of-sentence silence (Speech=%.2fs Silence=%.2fs)."),
						CurrentLineSpeechSeconds, CurrentLineSilenceAfterSpeechSeconds);
					if (UVoiceRecognizerSubsystem* MutableSubsystem = BoundRecognizerSubsystem.Get())
					{
						if (MutableSubsystem->IsListening())
						{
							MutableSubsystem->StopListening(false);
						}
					}
					FinishLocalChantSession(true, true);
					return;
				}
				else if (LocalTracker.GetMatchedCount() > 0)
				{
					UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("[VoiceCasting] Triggering final flush on final line silence (Speech=%.2fs Matched=%d/%d)."),
						CurrentLineSpeechSeconds, LocalTracker.GetMatchedCount(), LocalTracker.GetTokens().Num());
					EndChant(true);
					return;
				}
			}
		}
	}

	const int32 CommittedIdx = LocalTracker.GetCommittedTargetIndex();
	LocalCadenceTokenFloat = FMath::Max(LocalCadenceTokenFloat, static_cast<float>(CommittedIdx));

	if (bEnableSpeechCadenceKaraokePacer && bIsLocalVADSpeaking && !LocalTracker.IsTerminated())
	{
		const float StepWords = 0.05f / FMath::Max(CadenceSecondsPerWord, 0.15f);
		const float MaxLeadFloat = FMath::Min(
			static_cast<float>(LocalTracker.GetTokens().Num()),
			static_cast<float>(CommittedIdx) + 6.0f);
		LocalCadenceTokenFloat = FMath::Min(LocalCadenceTokenFloat + StepWords, MaxLeadFloat);

		const int32 NewCadenceInt = FMath::FloorToInt(LocalCadenceTokenFloat);
		if (NewCadenceInt != LastCadenceTokenInt)
		{
			LastCadenceTokenInt = NewCadenceInt;
			UpdateLocalChantLineProgress(false);
		}
	}

	float EstimatedLineSpeechAlpha = 0.0f;
	if (ActiveLocalLineEndTokenIndices.IsValidIndex(ActiveLocalLineIndex))
	{
		const int32 LineStart = (ActiveLocalLineIndex > 0) ? ActiveLocalLineEndTokenIndices[ActiveLocalLineIndex - 1] : 0;
		const int32 LineEnd = FMath::Min(ActiveLocalLineEndTokenIndices[ActiveLocalLineIndex], LocalTracker.GetTokens().Num());
		const int32 LineTokenCount = FMath::Max(1, LineEnd - LineStart);
		const float SmoothCursor = FMath::Max(static_cast<float>(CommittedIdx), LocalCadenceTokenFloat);
		const float SmoothInLine = FMath::Clamp(SmoothCursor - static_cast<float>(LineStart), 0.0f, static_cast<float>(LineTokenCount));
		EstimatedLineSpeechAlpha = FMath::Clamp(SmoothInLine / static_cast<float>(LineTokenCount), 0.0f, 1.0f);
	}

	OnLiveChantSpeechActivity.Broadcast(MicLevel, bSpeakingNow, EstimatedLineSpeechAlpha);
}

void UVoiceCastingComponent::HandleSubsystemTranscript(const FVoiceTranscriptPacket& Packet)
{
	if (bIsCalibrating)
	{
		if (!Packet.bRejectedAsSilence && !Packet.RawText.IsEmpty())
		{
			LastCalibrationTranscript = SanitizeIncantationText(Packet.RawText).Left(MaxCustomIncantationChars);
		}
		if (bWaitingForCalibrationFlush && Packet.bIsFinal)
		{
			FinishCalibrationSession(!LastCalibrationTranscript.IsEmpty());
		}
		return;
	}

	if (!bLocalChantActive || LocalTracker.IsTerminated())
	{
		return;
	}

	if (UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get())
	{
		LocalPeakMicNormalized = FMath::Max(LocalPeakMicNormalized, Subsystem->GetCurrentMicLevelNormalized());

		// Guard against initial_prompt echo in silence before any speech begins; do not scale by MatchedCount
		// because GetActiveUtteranceDurationSeconds() resets between breaths on long multi-line chants.
		if (!bProcessingMockTranscript && LocalTracker.GetMatchedCount() == 0)
		{
			const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(ActiveLocalSpellId);
			const float MinSpeechPerToken = Rules ? Rules->MinSpeechSecondsPerMatchedToken : 0.12f;
			const float RequiredSec = FMath::Max(0.15f, MinSpeechPerToken);
			if (Subsystem->GetActiveUtteranceDurationSeconds() < RequiredSec)
			{
				if (bWaitingForFinalFlush && Packet.bIsFinal)
				{
					TArray<FVoiceChantTrackerEvent> Events;
					LocalTracker.ProcessTranscript(LastLocalTranscriptText, true, Events);
					FinishLocalChantSession(true, LocalTracker.DidSucceed());
				}
				return;
			}
		}
	}

	if (bWaitingForFinalFlush && !Packet.bIsFinal)
	{
		// Wait for the authoritative FINAL flush (after the release tail) instead of resolving on an in-flight partial.
		return;
	}

	if (Packet.bRejectedAsSilence || Packet.RawText.IsEmpty())
	{
		if (bWaitingForFinalFlush && Packet.bIsFinal)
		{
			TArray<FVoiceChantTrackerEvent> Events;
			LocalTracker.ProcessTranscript(LastLocalTranscriptText, true, Events);
			FinishLocalChantSession(true, LocalTracker.DidSucceed());
		}
		return;
	}

	LastLocalTranscriptText = Packet.RawText;
	const FString NormText = FVoiceTextNormalizer::NormalizeString(Packet.RawText, ActiveLocalLanguage.ToString());
	OnPartialTranscriptUpdated.Broadcast(Packet.RawText, NormText);

	if (!Packet.bIsFinal)
	{
		if (CurrentLineSpeechSeconds >= 0.10f)
		{
			CurrentLineSpokenSyllables += ComputeIncrementalSpokenSyllables(LastPartialNormalizedForDelta, NormText, ActiveLocalLanguage);
		}
		LastPartialNormalizedForDelta = NormText;
	}

	int32 MaxActiveTokenEnd = INDEX_NONE;
	if (!Packet.bIsFinal && ActiveLocalLineEndTokenIndices.IsValidIndex(ActiveLocalLineIndex))
	{
		MaxActiveTokenEnd = FMath::Min(LocalTracker.GetTokens().Num(), ActiveLocalLineEndTokenIndices[ActiveLocalLineIndex] + 1);
	}

	TArray<FVoiceChantTrackerEvent> Events;
	LocalTracker.ProcessTranscript(Packet.RawText, Packet.bIsFinal, Events, MaxActiveTokenEnd);
	ProcessTrackerEvents(Events, LocalPeakMicNormalized, true);

	if (bLocalChantActive && !LocalTracker.IsTerminated() && !Packet.bIsFinal)
	{
		if (bAdvanceLineOnSyllablePace && (ActiveLocalLineIndex + 1 < ActiveLocalLines.Num()))
		{
			const int32 TargetLineSyl = ActiveLocalLineSyllables.IsValidIndex(ActiveLocalLineIndex)
				? FMath::Max(2, ActiveLocalLineSyllables[ActiveLocalLineIndex])
				: 4;
			const float RequiredSyl = FMath::Max(2.0f, static_cast<float>(TargetLineSyl) * SyllableAdvanceCompletionRatio);
			const float RequiredSpeechSec = FMath::Clamp(static_cast<float>(TargetLineSyl) * SecondsPerSpokenSyllableMin, 0.45f, 1.80f);
			if (CurrentLineSpokenSyllables >= RequiredSyl && CurrentLineSpeechSeconds >= RequiredSpeechSec)
			{
				SyllableAdvancedLineIndex = FMath::Max(SyllableAdvancedLineIndex, ActiveLocalLineIndex + 1);
				UpdateLocalChantLineProgress(false);
			}
		}

		if (bAutoCastOnFinalLineComplete && !LocalTracker.IsTerminated())
		{
			TryTriggerFinalLineAutoCast();
		}
	}
}

float UVoiceCastingComponent::ComputeIncrementalSpokenSyllables(const FString& PrevNorm, const FString& CurrNorm, FName LanguageCode)
{
	auto StripWSAndSplit = [](const FString& InStr) -> TArray<FString>
	{
		FString Compact;
		Compact.Reserve(InStr.Len());
		for (TCHAR Ch : InStr)
		{
			if (!FChar::IsWhitespace(Ch))
			{
				Compact.AppendChar(Ch);
			}
		}
		return FVoiceTextNormalizer::SplitGraphemeClusters(Compact);
	};

	const TArray<FString> CurrClusters = StripWSAndSplit(CurrNorm);
	if (CurrClusters.IsEmpty())
	{
		return 0.0f;
	}

	const TArray<FString> PrevClusters = StripWSAndSplit(PrevNorm);

	auto FindBestSuffixPrefixOverlap = [](const TArray<FString>& SuffixSource, int32 SourceLen, const TArray<FString>& PrefixTarget) -> int32
	{
		const int32 MaxOverlap = FMath::Min(SourceLen, PrefixTarget.Num());
		for (int32 Len = MaxOverlap; Len >= 2; --Len)
		{
			bool bMatches = true;
			const int32 SrcStart = SourceLen - Len;
			for (int32 k = 0; k < Len; ++k)
			{
				if (SuffixSource[SrcStart + k] != PrefixTarget[k])
				{
					bMatches = false;
					break;
				}
			}
			if (bMatches)
			{
				return Len;
			}
		}
		return 0;
	};

	int32 StartNewClusterIdx = 0;
	if (!PrevClusters.IsEmpty())
	{
		int32 Overlap = FindBestSuffixPrefixOverlap(PrevClusters, PrevClusters.Num(), CurrClusters);
		if (PrevClusters.Num() >= 3)
		{
			// Also tolerate 1-cluster tail revision jitter ("กังอันคิด" <-> "กางอันคิด") without double-counting.
			const int32 TailTrimOverlap = FindBestSuffixPrefixOverlap(PrevClusters, PrevClusters.Num() - 1, CurrClusters);
			Overlap = FMath::Max(Overlap, TailTrimOverlap);
		}

		if (Overlap >= 2)
		{
			StartNewClusterIdx = Overlap;
		}
		else if (CurrClusters.Num() <= PrevClusters.Num() + 2)
		{
			// Window re-interpreted roughly the same length of audio with no suffix/prefix match: count growth only.
			StartNewClusterIdx = FMath::Min(CurrClusters.Num(), PrevClusters.Num());
		}
		else
		{
			// Completely shifted to a fresh, longer utterance window.
			StartNewClusterIdx = 0;
		}
	}

	const int32 NewClusterCount = CurrClusters.Num() - StartNewClusterIdx;
	if (NewClusterCount <= 0)
	{
		return 0.0f;
	}

	if (NewClusterCount == 1)
	{
		return 0.5f;
	}

	FString NewSlice;
	NewSlice.Reserve(NewClusterCount * 2);
	for (int32 i = StartNewClusterIdx; i < CurrClusters.Num(); ++i)
	{
		NewSlice += CurrClusters[i];
	}

	// Cap per-partial increment so a single 150ms packet can never skip an entire multi-line chant.
	return FMath::Clamp(static_cast<float>(EstimateSyllableCount(NewSlice, LanguageCode)), 0.5f, 4.0f);
}

bool UVoiceCastingComponent::TryTriggerFinalLineAutoCast()
{
	if (!bLocalChantActive
		|| ActiveLocalInputMode != EVoiceCastInputMode::Voice
		|| ActiveLocalLines.IsEmpty()
		|| ActiveLocalLineIndex < ActiveLocalLines.Num() - 1)
	{
		return false;
	}

	const TArray<FVoiceChantToken>& Tokens = LocalTracker.GetTokens();
	if (Tokens.IsEmpty())
	{
		return false;
	}

	const bool bLastTokenMatched = (Tokens.Last().State == EVoiceTokenState::Correct);

	const int32 FinalLineIdx = ActiveLocalLines.Num() - 1;
	const int32 TargetFinalSyl = ActiveLocalLineSyllables.IsValidIndex(FinalLineIdx)
		? FMath::Max(2, ActiveLocalLineSyllables[FinalLineIdx])
		: 4;
	const float RequiredFinalSyl = FMath::Max(2.0f, static_cast<float>(TargetFinalSyl) * 0.85f);
	const float RequiredFinalSpeechSec = FMath::Clamp(static_cast<float>(TargetFinalSyl) * SecondsPerSpokenSyllableMin, 0.45f, 1.80f);
	const bool bFinalLineSyllablesDone = (CurrentLineSpokenSyllables >= RequiredFinalSyl) && (CurrentLineSpeechSeconds >= RequiredFinalSpeechSec);

	if (!bLastTokenMatched && !bFinalLineSyllablesDone)
	{
		return false;
	}

	bool bReachedFinalLine = false;
	if (!EvaluateLocalChantCompletion(bReachedFinalLine))
	{
		return false;
	}

	UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("[VoiceCasting] Auto-casting on final line completion (LastTokenMatched=%d FinalLineSyl=%.1f/%d)."),
		bLastTokenMatched ? 1 : 0, CurrentLineSpokenSyllables, TargetFinalSyl);

	if (UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get())
	{
		if (Subsystem->IsListening())
		{
			Subsystem->StopListening(false);
		}
	}
	FinishLocalChantSession(true, true);
	return true;
}

void UVoiceCastingComponent::HandleLocalFlushTimeout()
{
	if (!bLocalChantActive || !bWaitingForFinalFlush)
	{
		return;
	}

	TArray<FVoiceChantTrackerEvent> Events;
	LocalTracker.ProcessTranscript(LastLocalTranscriptText, true, Events);
	ProcessTrackerEvents(Events, LocalPeakMicNormalized, false);
	FinishLocalChantSession(true, LocalTracker.DidSucceed());
}

void UVoiceCastingComponent::HandleCalibrationTimeout()
{
	if (bIsCalibrating && bWaitingForCalibrationFlush)
	{
		FinishCalibrationSession(!LastCalibrationTranscript.IsEmpty());
	}
}

void UVoiceCastingComponent::FinishCalibrationSession(bool bSuccess)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CalibrationFlushTimeoutHandle);
	}

	bIsCalibrating = false;
	bWaitingForCalibrationFlush = false;
	UnbindFromRecognizerSubsystem();

	const FString CapturedAlias = bSuccess ? LastCalibrationTranscript : TEXT("");
	if (bSuccess && bSaveCalibrationOnComplete && !CapturedAlias.IsEmpty())
	{
		FVoiceCustomIncantationEntry Entry;
		Entry.SpellId = CalibrationSpellId;
		Entry.CustomText = CalibrationCustomText;
		Entry.ReadingHint = CapturedAlias;
		Entry.LanguageCode = CalibrationLanguage;
		SetCustomIncantation(Entry);
	}

	OnCalibrationCompleted.Broadcast(CalibrationSpellId, bSuccess, CalibrationCustomText, CapturedAlias);
}

bool UVoiceCastingComponent::EvaluateLocalEarlyReleaseEligibility() const
{
	if (!bLocalChantActive || ActiveLocalInputMode == EVoiceCastInputMode::NoMicHold)
	{
		return false;
	}

	const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(ActiveLocalSpellId);
	const bool bAllowEarlyRelease = Rules ? Rules->bAllowEarlyReleaseCast : false;
	const int32 MinSyllables = Rules ? Rules->MinEarlyReleaseSyllables : 2;

	if (!bAllowEarlyRelease)
	{
		return false;
	}

	return (LocalTracker.GetMatchedCount() > 0 && ComputeCurrentMatchedSyllables() >= MinSyllables);
}

bool UVoiceCastingComponent::CheckPerLineCoverage(
	const TArray<FString>& Lines,
	const TArray<int32>& LineEndTokenIndices,
	const TArray<FVoiceChantToken>& Tokens,
	const TArray<uint8>* ServerFlagsOrNull,
	float MinLineRatio)
{
	if (Lines.Num() <= 1 || LineEndTokenIndices.Num() != Lines.Num() || Tokens.IsEmpty() || MinLineRatio <= 0.0f)
	{
		return true;
	}

	const int32 FlagCount = ServerFlagsOrNull ? ServerFlagsOrNull->Num() : Tokens.Num();
	for (int32 LineIdx = 0; LineIdx < Lines.Num(); ++LineIdx)
	{
		const int32 LineStart = (LineIdx > 0) ? LineEndTokenIndices[LineIdx - 1] : 0;
		const int32 LineEnd = FMath::Min(LineEndTokenIndices[LineIdx], FMath::Min(Tokens.Num(), FlagCount));
		const int32 LineTokenCount = LineEnd - LineStart;
		if (LineTokenCount <= 0)
		{
			continue;
		}

		int32 LineMatched = 0;
		for (int32 i = LineStart; i < LineEnd; ++i)
		{
			const bool bMatched = ServerFlagsOrNull
				? ((*ServerFlagsOrNull)[i] == 1)
				: (Tokens[i].State == EVoiceTokenState::Correct);
			if (bMatched)
			{
				++LineMatched;
			}
		}

		const int32 RequiredOnLine = FMath::Clamp(FMath::CeilToInt(static_cast<float>(LineTokenCount) * MinLineRatio), 1, LineTokenCount);
		if (LineMatched < RequiredOnLine)
		{
			return false;
		}
	}

	return true;
}

bool UVoiceCastingComponent::EvaluateLocalChantCompletion(bool& OutReachedFinalLine) const
{
	OutReachedFinalLine = false;
	if (!bLocalChantActive || ActiveLocalInputMode == EVoiceCastInputMode::NoMicHold)
	{
		return false;
	}

	const TArray<FVoiceChantToken>& Tokens = LocalTracker.GetTokens();
	const int32 Total = Tokens.Num();
	if (Total <= 0)
	{
		return false;
	}

	int32 Matched = 0;
	for (const FVoiceChantToken& Tok : Tokens)
	{
		if (Tok.State == EVoiceTokenState::Correct)
		{
			++Matched;
		}
	}

	if (Matched <= 0)
	{
		return false;
	}

	const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(ActiveLocalSpellId);
	const FVoiceChantMatchConfig MatchCfg = Rules ? Rules->MatchConfig : FVoiceChantMatchConfig();
	const float CompleteRatio = Rules ? Rules->CompleteChantMatchRatio : 0.55f;
	const float ForgivingRatio = Rules ? Rules->FinalLineForgivingMatchRatio : 0.50f;
	const float MinLineRatio = Rules ? Rules->MinLineMatchRatioForCompletion : 0.35f;
	const float MinSecPerSyl = Rules ? Rules->MinPlausibleSecondsPerSyllable : 0.14f;

	const float Accuracy = static_cast<float>(Matched) / static_cast<float>(Total);
	const bool bMistakeBudgetOk = !MatchCfg.bFizzleOnMaxMistakes || (LocalTracker.GetFailureCount() <= MatchCfg.MaxAllowedMistakes);
	if (!bMistakeBudgetOk)
	{
		return false;
	}

	if (!CheckPerLineCoverage(ActiveLocalLines, ActiveLocalLineEndTokenIndices, Tokens, nullptr, MinLineRatio))
	{
		return false;
	}

	if (ActiveLocalInputMode == EVoiceCastInputMode::Voice && !bProcessingMockTranscript && MinSecPerSyl > 0.0f)
	{
		const UWorld* World = GetWorld();
		const double ElapsedSec = World ? (World->GetTimeSeconds() - LocalChantStartTime) : 0.0;
		const int32 ValidatedSyl = ComputeValidatedSyllablesFromTokens(Tokens, ActiveLocalLanguage);
		const float RequiredDurationSec = FMath::Min(static_cast<float>(ValidatedSyl) * MinSecPerSyl, 12.0f);
		if (ElapsedSec < static_cast<double>(RequiredDurationSec))
		{
			return false;
		}
	}

	if (ActiveLocalLines.Num() > 1 && ActiveLocalLineEndTokenIndices.Num() == ActiveLocalLines.Num())
	{
		const int32 FinalLineStart = ActiveLocalLineEndTokenIndices[ActiveLocalLines.Num() - 2];
		for (int32 i = FMath::Max(0, FinalLineStart); i < Total; ++i)
		{
			if (Tokens[i].State == EVoiceTokenState::Correct)
			{
				OutReachedFinalLine = true;
				break;
			}
		}
		if (!OutReachedFinalLine && ActiveLocalLineIndex >= ActiveLocalLines.Num() - 1 && Matched >= 2)
		{
			OutReachedFinalLine = true;
		}
	}
	else
	{
		OutReachedFinalLine = (Matched >= FMath::Min(2, Total));
	}

	return (Accuracy >= CompleteRatio) || (OutReachedFinalLine && Accuracy >= ForgivingRatio);
}

void UVoiceCastingComponent::FinishLocalChantSession(bool bSendCompletionToServer, bool bClientSucceeded)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LocalFlushTimeoutHandle);
		World->GetTimerManager().ClearTimer(LineResultHoldTimerHandle);
		World->GetTimerManager().ClearTimer(LocalSpeechActivityTimerHandle);
		World->GetTimerManager().ClearTimer(LocalNoMicHoldTimerHandle);
	}
	bIsLocalVADSpeaking = false;
	LocalCadenceTokenFloat = 0.0f;
	LastCadenceTokenInt = 0;
	BreathAdvancedLineIndex = 0;
	SyllableAdvancedLineIndex = 0;
	CurrentLineSpeechSeconds = 0.0f;
	CurrentLineSilenceAfterSpeechSeconds = 0.0f;
	CurrentLineSpokenSyllables = 0.0f;
	LastPartialNormalizedForDelta.Reset();
	LocalChantStartTime = 0.0;
	OnLiveChantSpeechActivity.Broadcast(0.0f, false, 0.0f);

	if (PendingNextLineIndex != INDEX_NONE && !ActiveLocalLines.IsEmpty())
	{
		ActiveLocalLineIndex = FMath::Clamp(PendingNextLineIndex, 0, ActiveLocalLines.Num() - 1);
	}
	HoldingResultLineIndex = INDEX_NONE;
	PendingNextLineIndex = INDEX_NONE;

	if (!bHidePerWordColorsWhileChanting && bSendCompletionToServer && bLocalChantActive && !ActiveLocalLines.IsEmpty())
	{
		// Jump to the final line that has active tokens (or ActiveLocalLineIndex) and flash Green/Red before completing.
		HoldingResultLineIndex = ActiveLocalLineIndex;
		const TArray<FVoiceChantToken> FinalTokens = GetActiveLineTokens();
		HoldingResultLineIndex = INDEX_NONE;
		if (FinalTokens.Num() > 0)
		{
			OnActiveLineTokensUpdated.Broadcast(ActiveLocalLineIndex, FinalTokens);
		}
	}

	const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(ActiveLocalSpellId);
	const FVoiceChantMatchConfig MatchCfg = Rules ? Rules->MatchConfig : FVoiceChantMatchConfig();
	bool bReachedFinalLine = false;
	const bool bAllowEarlyRelease = Rules ? Rules->bAllowEarlyReleaseCast : false;

	const bool bResolvedSuccess = bSendCompletionToServer
		? ((ActiveLocalInputMode == EVoiceCastInputMode::NoMicHold)
			? bClientSucceeded
			: (EvaluateLocalChantCompletion(bReachedFinalLine) || (bAllowEarlyRelease && EvaluateLocalEarlyReleaseEligibility())))
		: bClientSucceeded;

	const uint8 FinishedSession = ActiveLocalSessionId;
	const FName FinishedSpell = ActiveLocalSpellId;
	const int32 ValidatedSyllables = ComputeValidatedSyllablesFromTokens(LocalTracker.GetTokens(), ActiveLocalLanguage);
	float LocalPower = ComputeSpellPowerFromSyllables(
		ValidatedSyllables,
		MatchCfg.BaseSpellPower,
		MatchCfg.MinSpellPower,
		MatchCfg.MaxSpellPower);
	float LocalAcc = LocalTracker.GetAccuracyRatio();
	if (ActiveLocalInputMode == EVoiceCastInputMode::NoMicHold)
	{
		LocalPower = FMath::Clamp(MatchCfg.BaseSpellPower, MatchCfg.MinSpellPower, MatchCfg.MaxSpellPower);
		LocalAcc = bResolvedSuccess ? 1.0f : 0.0f;
	}

	bLocalChantActive = false;
	bWaitingForFinalFlush = false;
	ActiveLocalInputMode = EVoiceCastInputMode::Voice;
	ActiveLocalLines.Reset();
	ActiveLocalLineEndTokenIndices.Reset();
	ActiveLocalLineSyllables.Reset();
	ActiveLocalLineIndex = 0;
	LastBroadcastChantTier = 0;
	LastBroadcastActiveLineTokensIndex = INDEX_NONE;
	LastBroadcastActiveLineStates.Reset();
	UnbindFromRecognizerSubsystem();
	OnChantDialogueLinesUpdated.Broadcast(TArray<FVoiceChantDialogueLine>(), INDEX_NONE, 0);

	if (bSendCompletionToServer)
	{
		FVector Origin = FVector::ZeroVector;
		FVector Dir = FVector::ForwardVector;
		GetOwnerCastTransform(Origin, Dir);
		Server_CompleteChant(FinishedSession, bResolvedSuccess, Origin, Dir);

		// Non-listen-server owning clients get immediate local completion feedback; listen-server owner gets it from ResolveServerChant.
		if (GetOwnerRole() < ROLE_Authority)
		{
			OnChantCompleted.Broadcast(FinishedSpell, bResolvedSuccess, LocalPower, LocalAcc);
		}
	}
	else if (GetOwnerRole() < ROLE_Authority)
	{
		OnChantCompleted.Broadcast(FinishedSpell, false, LocalPower, LocalAcc);
	}
}

void UVoiceCastingComponent::GetOwnerCastTransform(FVector& OutOrigin, FVector& OutDirection) const
{
	const AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		OutOrigin = FVector::ZeroVector;
		OutDirection = FVector::ForwardVector;
		return;
	}

	if (const APawn* OwnerPawn = Cast<APawn>(OwnerActor))
	{
		FVector ViewLoc;
		FRotator ViewRot;
		OwnerPawn->GetActorEyesViewPoint(ViewLoc, ViewRot);
		OutDirection = ViewRot.Vector().GetSafeNormal();
		OutOrigin = ViewLoc + (OutDirection * CastOriginForwardOffset);
		return;
	}

	OutDirection = OwnerActor->GetActorForwardVector().GetSafeNormal();
	OutOrigin = OwnerActor->GetActorLocation() + (OutDirection * CastOriginForwardOffset);
}

void UVoiceCastingComponent::OnRep_ChantState()
{
	// Auto-stop local mic & tracker immediately if the server interrupted/ended our active chant (e.g., ragdoll knockout or server timeout).
	if (IsOwnerLocallyControlled()
		&& bLocalChantActive
		&& ReplicatedChantState.SessionId == ActiveLocalSessionId
		&& ReplicatedChantState.Phase != EVoiceChantPhase::Chanting)
	{
		if (UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get())
		{
			Subsystem->CancelListening();
		}
		const bool bServerSucceeded = (ReplicatedChantState.Phase == EVoiceChantPhase::Casting || ReplicatedChantState.Phase == EVoiceChantPhase::Cooldown);
		FinishLocalChantSession(false, bServerSucceeded);
	}

	if (ReplicatedChantState.Phase != LastObservedPhase)
	{
		LastObservedPhase = ReplicatedChantState.Phase;
		OnChantPhaseChanged.Broadcast(ReplicatedChantState.Phase);
	}

	OnRemoteChantStateUpdated.Broadcast(ReplicatedChantState);
}

void UVoiceCastingComponent::OnRep_CustomIncantations()
{
	OnCustomIncantationsUpdated.Broadcast();
}

void UVoiceCastingComponent::OnRep_CooldownEnd()
{
	// CooldownEndServerTime replicated to owning client; HUD can query GetRemainingCooldownSeconds().
}

void UVoiceCastingComponent::OnRep_HoarseEnd()
{
	if (IsOwnerLocallyControlled() && IsHoarse())
	{
		OnVoiceFeedbackChanged.Broadcast(EVoiceChantFeedbackReason::Hoarse);
	}
}

void UVoiceCastingComponent::OnRep_EquippedSpells()
{
	OnEquippedSpellsChanged.Broadcast(EquippedSpellIds, ActiveEquippedSlotIndex);
	OnActiveSpellChanged.Broadcast(ActiveEquippedSlotIndex, GetActiveEquippedSpellId(), GetActiveEquippedSpellDefinition());
}

void UVoiceCastingComponent::OnRep_ActiveSpellSlot()
{
	OnEquippedSpellsChanged.Broadcast(EquippedSpellIds, ActiveEquippedSlotIndex);
	OnActiveSpellChanged.Broadcast(ActiveEquippedSlotIndex, GetActiveEquippedSpellId(), GetActiveEquippedSpellDefinition());
}

bool UVoiceCastingComponent::Server_SetEquippedSpells_Validate(const TArray<FName>& NewEquippedSpellIds, int32 NewActiveSlotIndex)
{
	return NewEquippedSpellIds.Num() <= 16 && NewActiveSlotIndex >= 0;
}

void UVoiceCastingComponent::Server_SetEquippedSpells_Implementation(const TArray<FName>& NewEquippedSpellIds, int32 NewActiveSlotIndex)
{
	const int32 MaxSlots = FMath::Max(1, MaxEquippedSkills);
	TArray<FName> Sanitized;
	Sanitized.Reserve(MaxSlots);
	for (const FName& Id : NewEquippedSpellIds)
	{
		if (Sanitized.Num() >= MaxSlots)
		{
			break;
		}
		if (!Id.IsNone() && FindSpellDefinition(Id))
		{
			Sanitized.AddUnique(Id);
		}
	}

	EquippedSpellIds = MoveTemp(Sanitized);
	ActiveEquippedSlotIndex = EquippedSpellIds.Num() > 0
		? FMath::Clamp(NewActiveSlotIndex, 0, EquippedSpellIds.Num() - 1)
		: 0;

	// Listen-server parity
	OnRep_EquippedSpells();
}

bool UVoiceCastingComponent::Server_SetActiveSpellSlot_Validate(int32 NewActiveSlotIndex)
{
	return NewActiveSlotIndex >= 0 && NewActiveSlotIndex < 16;
}

void UVoiceCastingComponent::Server_SetActiveSpellSlot_Implementation(int32 NewActiveSlotIndex)
{
	if (EquippedSpellIds.IsEmpty())
	{
		ActiveEquippedSlotIndex = 0;
	}
	else
	{
		ActiveEquippedSlotIndex = FMath::Clamp(NewActiveSlotIndex, 0, EquippedSpellIds.Num() - 1);
	}

	// Listen-server parity
	OnRep_ActiveSpellSlot();
}

bool UVoiceCastingComponent::Server_SetCustomIncantation_Validate(const FVoiceCustomIncantationEntry& Entry)
{
	return !Entry.SpellId.IsNone() && Entry.CustomText.Len() <= MaxCustomIncantationChars && Entry.ReadingHint.Len() <= MaxCustomIncantationChars;
}

void UVoiceCastingComponent::Server_SetCustomIncantation_Implementation(const FVoiceCustomIncantationEntry& Entry)
{
	const UVoiceSpellDefinitionDataAsset* Spell = FindSpellDefinition(Entry.SpellId);
	if (!Spell || !Spell->bAllowCustomIncantation)
	{
		return;
	}

	const FName CleanLang = Entry.LanguageCode.IsNone() ? DefaultLanguageCode : FName(*Entry.LanguageCode.ToString().ToLower());
	const FVoiceIncantationValidationResult Validation = ValidateCustomIncantation(
		Entry.SpellId,
		Entry.CustomText,
		CleanLang,
		Entry.ReadingHint);
	if (!Validation.bIsValid)
	{
		UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Server rejected custom incantation for '%s': %s"),
			*Entry.SpellId.ToString(), *Validation.ErrorReason.ToString());
		return;
	}

	FString CleanText = SanitizeIncantationText(Entry.CustomText).Left(MaxCustomIncantationChars);
	FString CleanReading = SanitizeIncantationText(Entry.ReadingHint).Left(MaxCustomIncantationChars);

	TArray<FString> IgnoredLines;
	TArray<int32> IgnoredEndIndices;
	CleanText = ClampAndBuildLines(CleanText, FMath::Clamp(Spell->MaxLineCount, 1, 8), CleanLang.ToString(), IgnoredLines, IgnoredEndIndices);

	FVoiceCustomIncantationEntry Stored;
	Stored.SpellId = Entry.SpellId;
	Stored.CustomText = MoveTemp(CleanText);
	Stored.ReadingHint = MoveTemp(CleanReading);
	Stored.LanguageCode = CleanLang;

	bool bReplaced = false;
	for (FVoiceCustomIncantationEntry& Existing : CustomIncantations)
	{
		if (Existing.SpellId == Stored.SpellId && Existing.LanguageCode == Stored.LanguageCode)
		{
			Existing = Stored;
			bReplaced = true;
			break;
		}
	}
	if (!bReplaced)
	{
		CustomIncantations.Add(MoveTemp(Stored));
	}

	// Listen-server parity
	OnRep_CustomIncantations();
}

bool UVoiceCastingComponent::Server_StartChant_Validate(FName SpellId, uint8 ClientSessionId, FName LanguageCode, EVoiceCastInputMode InputMode)
{
	return !SpellId.IsNone() && ClientSessionId != 0;
}

void UVoiceCastingComponent::Server_StartChant_Implementation(FName SpellId, uint8 ClientSessionId, FName LanguageCode, EVoiceCastInputMode InputMode)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (ReplicatedChantState.Phase == EVoiceChantPhase::Chanting)
	{
		return;
	}

	if (IsHoarse() || GetSyncedWorldTimeSeconds(World) < CooldownEndServerTime)
	{
		NotifyChantFeedback(EVoiceChantFeedbackReason::Hoarse);
		return;
	}

	if (const AScrubbyPlayerBase* PlayerOwner = Cast<AScrubbyPlayerBase>(GetOwner()))
	{
		if (PlayerOwner->IsRagdolled())
		{
			return;
		}
	}

	const UVoiceSpellDefinitionDataAsset* Spell = FindSpellDefinition(SpellId);
	if (!Spell)
	{
		return;
	}

	const FName EffectiveLang = LanguageCode.IsNone() ? DefaultLanguageCode : FName(*LanguageCode.ToString().ToLower());
	FString IncantationText;
	FString ReadingHint;
	if (!GetEffectiveIncantation(SpellId, EffectiveLang, IncantationText, ReadingHint))
	{
		return;
	}

	IncantationText = ClampAndBuildLines(
		IncantationText,
		FMath::Clamp(Spell->MaxLineCount, 1, 8),
		EffectiveLang.ToString(),
		ServerActiveLines,
		ServerActiveLineEndTokenIndices);

	const TArray<FVoiceChantToken> AuthoritativeTokens = FVoiceTextNormalizer::TokenizeIncantation(IncantationText, EffectiveLang.ToString(), ReadingHint);
	if (AuthoritativeTokens.Num() == 0)
	{
		return;
	}

	const int32 ClampedTotal = FMath::Clamp(AuthoritativeTokens.Num(), 1, 255);
	ServerAuthoritativeTokens = AuthoritativeTokens;
	ServerTokenRecordedFlags.Init(0, ClampedTotal);
	ServerChantStartTime = World->GetTimeSeconds();
	ServerActiveInputMode = InputMode;

	ReplicatedChantState.SessionId = ClientSessionId;
	ReplicatedChantState.Phase = EVoiceChantPhase::Chanting;
	ReplicatedChantState.ActiveSpellId = SpellId;
	ReplicatedChantState.ActiveIncantationText = IncantationText.Left(MaxCustomIncantationChars);
	ReplicatedChantState.LanguageCode = EffectiveLang;
	ReplicatedChantState.MatchedCount = 0;
	ReplicatedChantState.TotalCount = static_cast<uint8>(ClampedTotal);
	ReplicatedChantState.FailedCount = 0;
	ReplicatedChantState.QuantizedCharge = 0;

	// Listen-server parity
	OnRep_ChantState();

	const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(SpellId);
	if (InputMode == EVoiceCastInputMode::NoMicHold && Rules && Rules->bEmitGhostNoise)
	{
		EmitServerGhostNoise(Rules->ChantNoiseLoudness, Rules->ChantNoiseMaxRange);
	}

	const float BaseDuration = Rules ? Rules->MaxChantDuration : 8.0f;
	const float ExtraPerToken = Rules ? Rules->ExtraDurationPerToken : 0.65f;
	const float HoldDuration = Rules ? Rules->NoMicHoldChannelSeconds : 2.0f;
	const float GraceSeconds = Rules ? Rules->ServerFlushGraceSeconds : 2.0f;
	const float DynamicDuration = FMath::Min(FMath::Max(BaseDuration + (static_cast<float>(ClampedTotal) * ExtraPerToken), HoldDuration), 60.0f) + GraceSeconds;
	World->GetTimerManager().SetTimer(
		ServerChantTimeoutHandle,
		this,
		&UVoiceCastingComponent::HandleServerChantTimeout,
		DynamicDuration,
		false);
}

bool UVoiceCastingComponent::Server_ReportChantStep_Validate(uint8 SessionId, uint8 TokenIndex, EVoiceTokenState StepState, uint8 QuantizedSim, uint8 QuantizedMicPeak)
{
	return SessionId != 0 && (StepState == EVoiceTokenState::Correct || StepState == EVoiceTokenState::Wrong);
}

void UVoiceCastingComponent::Server_ReportChantStep_Implementation(uint8 SessionId, uint8 TokenIndex, EVoiceTokenState StepState, uint8 QuantizedSim, uint8 QuantizedMicPeak)
{
	UWorld* World = GetWorld();
	if (!World || ReplicatedChantState.Phase != EVoiceChantPhase::Chanting || ReplicatedChantState.SessionId != SessionId)
	{
		return;
	}

	if (!ServerTokenRecordedFlags.IsValidIndex(TokenIndex))
	{
		return;
	}

	const uint8 PreviousFlag = ServerTokenRecordedFlags[TokenIndex];
	// Ignore duplicates, but allow a clean FINAL re-score to upgrade an earlier Wrong (2) slot to Correct (1).
	if (PreviousFlag == 1 || (PreviousFlag == 2 && StepState != EVoiceTokenState::Correct))
	{
		return;
	}

	const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(ReplicatedChantState.ActiveSpellId);
	const float MinMsPerToken = Rules ? Rules->MinPlausibleMsPerToken : 90.0f;
	const double ElapsedMs = (World->GetTimeSeconds() - ServerChantStartTime) * 1000.0;
	if (ServerActiveInputMode != EVoiceCastInputMode::NoMicTyped
		&& StepState == EVoiceTokenState::Correct
		&& ReplicatedChantState.MatchedCount > 1
		&& ElapsedMs < (ReplicatedChantState.MatchedCount * MinMsPerToken * 0.4))
	{
		// Reject impossible sub-human burst rates for voice chants.
		return;
	}

	ServerTokenRecordedFlags[TokenIndex] = (StepState == EVoiceTokenState::Correct) ? 1 : 2;

	if (StepState == EVoiceTokenState::Correct)
	{
		if (PreviousFlag == 2)
		{
			const bool bWasSoftFiller = Rules
				&& Rules->MatchConfig.bSoftenShortFillerFailures
				&& ServerAuthoritativeTokens.IsValidIndex(TokenIndex)
				&& FVoiceTextNormalizer::IsShortFillerToken(ServerAuthoritativeTokens[TokenIndex].NormalizedText, ReplicatedChantState.LanguageCode.ToString());
			if (!bWasSoftFiller && ReplicatedChantState.FailedCount > 0)
			{
				ReplicatedChantState.FailedCount -= 1;
			}
		}
		ReplicatedChantState.MatchedCount = FMath::Min<uint8>(ReplicatedChantState.TotalCount, ReplicatedChantState.MatchedCount + 1);
	}
	else
	{
		const bool bSoftFiller = Rules
			&& Rules->MatchConfig.bSoftenShortFillerFailures
			&& ServerAuthoritativeTokens.IsValidIndex(TokenIndex)
			&& FVoiceTextNormalizer::IsShortFillerToken(ServerAuthoritativeTokens[TokenIndex].NormalizedText, ReplicatedChantState.LanguageCode.ToString());
		if (!bSoftFiller)
		{
			ReplicatedChantState.FailedCount = FMath::Min<uint8>(ReplicatedChantState.TotalCount, ReplicatedChantState.FailedCount + 1);
		}
	}

	const float ChargeAlpha = static_cast<float>(ReplicatedChantState.MatchedCount) / FMath::Max(1.0f, static_cast<float>(ReplicatedChantState.TotalCount));
	ReplicatedChantState.QuantizedCharge = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(ChargeAlpha * 255.0f), 0, 255));

	// Listen-server parity
	OnRep_ChantState();

	Multicast_PlayWordFeedback(TokenIndex, StepState == EVoiceTokenState::Correct, ReplicatedChantState.QuantizedCharge);

	// Alert nearby Ghost AI while chanting (guaranteed ChantNoiseLoudness floor, scaled up if shouting loudly).
	if (Rules && Rules->bEmitGhostNoise && (World->GetTimeSeconds() - LastServerNoiseReportTime) >= 0.4)
	{
		LastServerNoiseReportTime = World->GetTimeSeconds();
		const float PeakAlpha = static_cast<float>(QuantizedMicPeak) / 255.0f;
		const float FloorLoudness = Rules->ChantNoiseLoudness;
		const float MaxShout = FMath::Max(FloorLoudness, Rules->MaxShoutNoiseLoudness);
		const float EffectiveLoudness = FMath::Lerp(FloorLoudness, MaxShout, PeakAlpha);
		EmitServerGhostNoise(EffectiveLoudness, Rules->ChantNoiseMaxRange);
	}

	const bool bFizzleOnMaxMistakes = Rules ? Rules->MatchConfig.bFizzleOnMaxMistakes : false;
	const int32 MaxMistakes = Rules ? Rules->MatchConfig.MaxAllowedMistakes : 2;
	if (bFizzleOnMaxMistakes && ReplicatedChantState.FailedCount > MaxMistakes)
	{
		FVector Origin;
		FVector Dir;
		GetOwnerCastTransform(Origin, Dir);
		ResolveServerChant(false, Origin, Dir);
	}
}

bool UVoiceCastingComponent::Server_CompleteChant_Validate(uint8 SessionId, bool bClientSucceeded, FVector_NetQuantize10 ClientOrigin, FVector_NetQuantizeNormal ClientDir)
{
	return SessionId != 0 && !ClientOrigin.ContainsNaN() && !ClientDir.ContainsNaN();
}

void UVoiceCastingComponent::Server_CompleteChant_Implementation(uint8 SessionId, bool bClientSucceeded, FVector_NetQuantize10 ClientOrigin, FVector_NetQuantizeNormal ClientDir)
{
	if (ReplicatedChantState.Phase != EVoiceChantPhase::Chanting || ReplicatedChantState.SessionId != SessionId)
	{
		return;
	}

	ResolveServerChant(bClientSucceeded, ClientOrigin, ClientDir);
}

bool UVoiceCastingComponent::Server_CancelChant_Validate(uint8 SessionId)
{
	return SessionId != 0;
}

void UVoiceCastingComponent::Server_CancelChant_Implementation(uint8 SessionId)
{
	if (ReplicatedChantState.Phase != EVoiceChantPhase::Chanting || ReplicatedChantState.SessionId != SessionId)
	{
		return;
	}

	FVector Origin;
	FVector Dir;
	GetOwnerCastTransform(Origin, Dir);
	ResolveServerChant(false, Origin, Dir);
}

void UVoiceCastingComponent::HandleServerChantTimeout()
{
	if (ReplicatedChantState.Phase == EVoiceChantPhase::Chanting)
	{
		FVector Origin;
		FVector Dir;
		GetOwnerCastTransform(Origin, Dir);
		ResolveServerChant(true, Origin, Dir);
	}
}

void UVoiceCastingComponent::HandleOwnerRagdollChanged(bool bNewRagdolled)
{
	if (!bNewRagdolled || GetOwnerRole() != ROLE_Authority)
	{
		return;
	}

	if (ReplicatedChantState.Phase == EVoiceChantPhase::Chanting)
	{
		FVector Origin;
		FVector Dir;
		GetOwnerCastTransform(Origin, Dir);
		ResolveServerChant(false, Origin, Dir);
	}
}

void UVoiceCastingComponent::ResolveServerChant(bool bAllowSpellExecution, const FVector& RequestedOrigin, const FVector& RequestedDir)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	World->GetTimerManager().ClearTimer(ServerChantTimeoutHandle);

	const FName SpellId = ReplicatedChantState.ActiveSpellId;
	const UVoiceSpellDefinitionDataAsset* Spell = FindSpellDefinition(SpellId);
	const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(SpellId);
	const FVoiceChantMatchConfig MatchCfg = Rules ? Rules->MatchConfig : FVoiceChantMatchConfig();

	const int32 Total = FMath::Max(1, static_cast<int32>(ReplicatedChantState.TotalCount));
	int32 Matched = static_cast<int32>(ReplicatedChantState.MatchedCount);
	const int32 Failed = static_cast<int32>(ReplicatedChantState.FailedCount);
	float AccuracyRatio = static_cast<float>(Matched) / static_cast<float>(Total);

	const bool bRagdolled = [&]()
	{
		if (const AScrubbyPlayerBase* PlayerOwner = Cast<AScrubbyPlayerBase>(GetOwner()))
		{
			return PlayerOwner->IsRagdolled();
		}
		return false;
	}();

	float FinalPower = FMath::Clamp(MatchCfg.BaseSpellPower, MatchCfg.MinSpellPower, MatchCfg.MaxSpellPower);
	bool bAuthoritativeSuccess = false;
	bool bEarlyReleaseUsed = false;
	bool bReachedFinalLine = false;
	FString MatchedIncantationText;
	int32 MatchedSyllables = 0;
	int32 ValidatedSyllables = 0;
	int32 CleanLinesCompleted = 0;
	float LineMultiplier = 1.0f;

	if (ServerActiveInputMode == EVoiceCastInputMode::NoMicHold)
	{
		// Hold-to-Cast resolves on hold channel duration (10% jitter tolerance) at base power only.
		const float RequiredHoldSec = (Rules ? Rules->NoMicHoldChannelSeconds : 2.0f) * 0.90f;
		const double ElapsedHoldSec = World->GetTimeSeconds() - ServerChantStartTime;
		bAuthoritativeSuccess = bAllowSpellExecution && !bRagdolled && (ElapsedHoldSec >= static_cast<double>(RequiredHoldSec));
		Matched = bAuthoritativeSuccess ? Total : 0;
		AccuracyRatio = bAuthoritativeSuccess ? 1.0f : 0.0f;
		ValidatedSyllables = 6;
		CleanLinesCompleted = bAuthoritativeSuccess ? 1 : 0;
		LineMultiplier = FinalPower;
	}
	else
	{
		// Power & Push tier scale strictly from the spell's validated unique-token chant length.
		ValidatedSyllables = ServerAuthoritativeTokens.IsEmpty()
			? EstimateSyllableCount(ReplicatedChantState.ActiveIncantationText, ReplicatedChantState.LanguageCode)
			: ComputeValidatedSyllablesFromTokens(ServerAuthoritativeTokens, ReplicatedChantState.LanguageCode);

		int32 LastMatchedTokenIdx = INDEX_NONE;
		if (ServerAuthoritativeTokens.Num() == ServerTokenRecordedFlags.Num())
		{
			for (int32 i = ServerTokenRecordedFlags.Num() - 1; i >= 0; --i)
			{
				if (ServerTokenRecordedFlags[i] == 1)
				{
					LastMatchedTokenIdx = i;
					break;
				}
			}

			for (int32 i = 0; i < ServerAuthoritativeTokens.Num(); ++i)
			{
				if (ServerTokenRecordedFlags[i] != 1)
				{
					continue;
				}
				if (!MatchedIncantationText.IsEmpty())
				{
					MatchedIncantationText.AppendChar(TEXT(' '));
				}
				MatchedIncantationText.Append(ServerAuthoritativeTokens[i].DisplayText);
			}
		}
		else
		{
			MatchedIncantationText = ReplicatedChantState.ActiveIncantationText;
		}

		MatchedSyllables = EstimateSyllableCount(MatchedIncantationText, ReplicatedChantState.LanguageCode);

		if (ServerActiveLines.Num() > 1 && ServerActiveLineEndTokenIndices.Num() == ServerActiveLines.Num())
		{
			const int32 FinalLineStart = ServerActiveLineEndTokenIndices[ServerActiveLines.Num() - 2];
			bReachedFinalLine = (LastMatchedTokenIdx >= FinalLineStart);
		}
		else
		{
			bReachedFinalLine = (Matched >= FMath::Min(2, Total));
		}

		const bool bMistakeBudgetOk = !MatchCfg.bFizzleOnMaxMistakes || (Failed <= MatchCfg.MaxAllowedMistakes);
		const float CompleteRatio = Rules ? Rules->CompleteChantMatchRatio : 0.55f;
		const float ForgivingRatio = Rules ? Rules->FinalLineForgivingMatchRatio : 0.50f;
		const float MinLineRatio = Rules ? Rules->MinLineMatchRatioForCompletion : 0.35f;
		const float MinSecPerSyl = Rules ? Rules->MinPlausibleSecondsPerSyllable : 0.14f;

		const bool bPerLineCoverageOk = CheckPerLineCoverage(
			ServerActiveLines,
			ServerActiveLineEndTokenIndices,
			ServerAuthoritativeTokens,
			&ServerTokenRecordedFlags,
			MinLineRatio);
		const double ElapsedChantSec = World->GetTimeSeconds() - ServerChantStartTime;
		const bool bPlausibleDurationOk = (ServerActiveInputMode != EVoiceCastInputMode::Voice)
			|| (MinSecPerSyl <= 0.0f)
			|| (ElapsedChantSec >= static_cast<double>(FMath::Min(static_cast<float>(ValidatedSyllables) * MinSecPerSyl, 12.0f)));

		const bool bNormalSuccess = bAllowSpellExecution
			&& !bRagdolled
			&& bMistakeBudgetOk
			&& bPerLineCoverageOk
			&& bPlausibleDurationOk
			&& (Matched > 0)
			&& ((AccuracyRatio >= CompleteRatio) || (bReachedFinalLine && AccuracyRatio >= ForgivingRatio));

		const bool bAllowEarlyRelease = Rules ? Rules->bAllowEarlyReleaseCast : false;
		const int32 MinEarlyReleaseSyllables = Rules ? Rules->MinEarlyReleaseSyllables : 2;
		const bool bEarlyReleaseSuccess = !bNormalSuccess
			&& bAllowSpellExecution
			&& !bRagdolled
			&& bAllowEarlyRelease
			&& (Matched > 0)
			&& (MatchedSyllables >= MinEarlyReleaseSyllables);

		bEarlyReleaseUsed = bEarlyReleaseSuccess;
		bAuthoritativeSuccess = bNormalSuccess || bEarlyReleaseSuccess;

		const int32 EffectiveSyllablesForPower = bEarlyReleaseUsed ? MatchedSyllables : ValidatedSyllables;
		FinalPower = ComputeSpellPowerFromSyllables(
			EffectiveSyllablesForPower,
			MatchCfg.BaseSpellPower,
			MatchCfg.MinSpellPower,
			MatchCfg.MaxSpellPower);
		CleanLinesCompleted = bAuthoritativeSuccess ? ServerActiveLines.Num() : 0;
		LineMultiplier = FinalPower;

		UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("[ResolveChant] Spell='%s' Success=%d ReachedFinal=%d PerLineOk=%d DurOk=%d (%.2fs) Matched=%d/%d ValidSyl=%d Tier=%d Power=%.2fx (EarlyRelease=%d)"),
			*SpellId.ToString(),
			bAuthoritativeSuccess ? 1 : 0,
			bReachedFinalLine ? 1 : 0,
			bPerLineCoverageOk ? 1 : 0,
			bPlausibleDurationOk ? 1 : 0,
			ElapsedChantSec,
			Matched,
			Total,
			ValidatedSyllables,
			ComputePowerTierFromSyllables(EffectiveSyllablesForPower),
			FinalPower,
			bEarlyReleaseUsed ? 1 : 0);
	}

	// Validate client aim/origin against authoritative owner pawn location.
	FVector ServerOrigin;
	FVector ServerDir;
	GetOwnerCastTransform(ServerOrigin, ServerDir);

	FVector ValidOrigin = ServerOrigin;
	if (GetOwner() && FVector::Dist(RequestedOrigin, GetOwner()->GetActorLocation()) <= MaxCastOriginDeviationCm)
	{
		ValidOrigin = RequestedOrigin;
	}
	const FVector ValidDir = RequestedDir.IsNearlyZero() ? ServerDir : RequestedDir.GetSafeNormal();

	if (bAuthoritativeSuccess)
	{
		ReplicatedChantState.Phase = EVoiceChantPhase::Casting;
		OnRep_ChantState();

		const FString EffectiveIncantation = (ServerActiveInputMode != EVoiceCastInputMode::NoMicHold && bEarlyReleaseUsed)
			? MatchedIncantationText
			: ReplicatedChantState.ActiveIncantationText;

		FVoiceSpellCastContext CastContext;
		CastContext.SpellId = SpellId;
		CastContext.Caster = GetOwner();
		CastContext.CastOrigin = ValidOrigin;
		CastContext.CastDirection = ValidDir;
		CastContext.FinalSpellPower = FinalPower;
		CastContext.AccuracyRatio = AccuracyRatio;
		CastContext.MatchedWords = Matched;
		CastContext.TotalWords = Total;
		CastContext.FailedWords = Failed;
		CastContext.LanguageCode = ReplicatedChantState.LanguageCode;
		CastContext.SpokenIncantation = EffectiveIncantation;
		CastContext.CastInputMode = ServerActiveInputMode;
		CastContext.SyllableCount = (ServerActiveInputMode == EVoiceCastInputMode::NoMicHold)
			? 6
			: (bEarlyReleaseUsed ? MatchedSyllables : ValidatedSyllables);
		CastContext.CleanLinesCompleted = CleanLinesCompleted;
		CastContext.LinePowerMultiplier = LineMultiplier;

		FinalPower = CastContext.FinalSpellPower;

		NotifyChantFeedback(EVoiceChantFeedbackReason::Casting);

		if (Spell && Spell->SpellActorClass)
		{
			const FTransform SpawnTM(ValidDir.Rotation(), ValidOrigin);
			FActorSpawnParameters SpawnParams;
			SpawnParams.Owner = GetOwner();
			SpawnParams.Instigator = Cast<APawn>(GetOwner());
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

			if (AScrubbyVoiceSpellBase* SpawnedSpell = World->SpawnActorDeferred<AScrubbyVoiceSpellBase>(Spell->SpellActorClass, SpawnTM, GetOwner(), SpawnParams.Instigator))
			{
				SpawnedSpell->FinishSpawning(SpawnTM);
				SpawnedSpell->InitializeSpell(CastContext);
			}
		}
		else if (GetOwner() && GetOwner()->GetClass()->ImplementsInterface(UVoiceSpellExecutorInterface::StaticClass()))
		{
			IVoiceSpellExecutorInterface::Execute_ExecuteVoiceSpell(GetOwner(), CastContext);
		}

		if (Rules && Rules->bEmitGhostNoise)
		{
			EmitServerGhostNoise(Rules->CastNoiseLoudness, Rules->ChantNoiseMaxRange);
		}
		UScrubbyNoblemanBehaviorComponent::ReportNoblemanNoise(this, ValidOrigin, GetOwner());

		const float NowSynced = static_cast<float>(GetSyncedWorldTimeSeconds(World));
		if (HoarseDurationSeconds > 0.0f)
		{
			HoarseEndServerTime = NowSynced + HoarseDurationSeconds;
			OnRep_HoarseEnd();
		}

		const float SpellCooldown = Spell ? Spell->CooldownSeconds : 3.0f;
		const float Cooldown = FMath::Max(SpellCooldown, MinimumCastCooldownSeconds);
		CooldownEndServerTime = NowSynced + Cooldown;
		OnRep_CooldownEnd();

		ReplicatedChantState.Phase = (Cooldown > 0.0f) ? EVoiceChantPhase::Cooldown : EVoiceChantPhase::Idle;
		OnRep_ChantState();
	}
	else
	{
		ReplicatedChantState.Phase = EVoiceChantPhase::Fizzled;
		OnRep_ChantState();
	}

	Multicast_PlayChantResolution(bAuthoritativeSuccess, FinalPower, ValidOrigin, ValidDir);

	if (IsOwnerLocallyControlled())
	{
		OnChantCompleted.Broadcast(SpellId, bAuthoritativeSuccess, FinalPower, AccuracyRatio);
	}

	OnServerChantResolved.Broadcast(SpellId, bAuthoritativeSuccess);
}

void UVoiceCastingComponent::Multicast_PlayWordFeedback_Implementation(uint8 TokenIndex, bool bMatched, uint8 QuantizedCharge)
{
	const float ChargeAlpha = static_cast<float>(QuantizedCharge) / 255.0f;
	OnCosmeticWordFeedback.Broadcast(static_cast<int32>(TokenIndex), bMatched, ChargeAlpha);
}

void UVoiceCastingComponent::Multicast_PlayChantResolution_Implementation(
	bool bSucceeded,
	float FinalPower,
	FVector_NetQuantize10 Origin,
	FVector_NetQuantizeNormal Direction)
{
	OnCosmeticChantResolution.Broadcast(bSucceeded, FinalPower, Origin, Direction);
}

void UVoiceCastingComponent::EmitServerGhostNoise(float Loudness, float MaxRange)
{
	if (GetOwnerRole() != ROLE_Authority || !GetOwner() || Loudness <= 0.0f)
	{
		return;
	}

	AScrubbyGhostCharacter::ReportGhostNoise(
		GetOwner(),
		GetOwner()->GetActorLocation(),
		Loudness,
		GetOwner(),
		MaxRange);
}

FString UVoiceCastingComponent::SanitizeIncantationText(const FString& Input)
{
	auto IsCombiningMark = [](TCHAR Ch)
	{
		return (Ch >= 0x0300 && Ch <= 0x036F)
			|| Ch == 0x0E31
			|| (Ch >= 0x0E34 && Ch <= 0x0E3A)
			|| (Ch >= 0x0E47 && Ch <= 0x0E4E)
			|| (Ch >= 0xFE20 && Ch <= 0xFE2F);
	};

	FString Out;
	Out.Reserve(Input.Len());
	int32 ConsecutiveCombiningCount = 0;

	for (TCHAR Ch : Input)
	{
		if (Ch == TEXT('\r'))
		{
			continue;
		}
		if (Ch != TEXT('\n') && (Ch < 0x0020 || Ch == 0x007F))
		{
			continue;
		}

		// Cap combining diacritics to 2 per base char (allows Thai vowel+tone stacks while blocking Zalgo spam).
		if (IsCombiningMark(Ch))
		{
			if (ConsecutiveCombiningCount >= 2)
			{
				continue;
			}
			++ConsecutiveCombiningCount;
		}
		else
		{
			ConsecutiveCombiningCount = 0;
		}

		Out.AppendChar(Ch);
	}

	return JoinIncantationLines(SplitIncantationIntoLines(Out));
}

FString UVoiceCastingComponent::FormatWhisperPromptHint(const TArray<FVoiceChantToken>& Tokens, const FString& FallbackText)
{
	if (Tokens.Num() <= 1)
	{
		return FallbackText;
	}

	// Deduplicate vocabulary hints ("Long Long" -> "Long") so Whisper knows the word without priming repetition loops.
	TSet<FString> SeenNormalized;
	TArray<FString> UniqueTerms;
	UniqueTerms.Reserve(Tokens.Num());
	for (const FVoiceChantToken& Token : Tokens)
	{
		const FString& Key = Token.NormalizedText.IsEmpty() ? Token.DisplayText : Token.NormalizedText;
		if (!Key.IsEmpty() && !SeenNormalized.Contains(Key))
		{
			SeenNormalized.Add(Key);
			UniqueTerms.Add(Token.DisplayText);
		}
	}

	return UniqueTerms.Num() > 0 ? FString::Join(UniqueTerms, TEXT(" ")) : FallbackText;
}

bool UVoiceCastingComponent::ExceedsConsecutiveDuplicateLimit(const TArray<FVoiceChantToken>& Tokens, int32 MaxConsecutive)
{
	if (Tokens.Num() <= MaxConsecutive)
	{
		return false;
	}

	int32 RunLength = 1;
	for (int32 i = 1; i < Tokens.Num(); ++i)
	{
		if (Tokens[i].NormalizedText == Tokens[i - 1].NormalizedText)
		{
			++RunLength;
			if (RunLength > MaxConsecutive)
			{
				return true;
			}
		}
		else
		{
			RunLength = 1;
		}
	}
	return false;
}
