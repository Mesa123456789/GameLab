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
	constexpr int32 MaxCustomIncantationChars = 128;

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
		World->GetTimerManager().ClearTimer(LocalNoMicHoldTimerHandle);
		World->GetTimerManager().ClearTimer(CalibrationFlushTimeoutHandle);
		World->GetTimerManager().ClearTimer(InitialSyncTimerHandle);
	}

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
			TotalSyllables += FMath::Max(1, (ThaiVowels > 0) ? ThaiVowels : FMath::DivideAndRoundUp(ThaiConsonants, 2));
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
	return nullptr;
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

	const FName TargetLang = LanguageCode.IsNone() ? DefaultLanguageCode : LanguageCode;
	for (const FVoiceCustomIncantationEntry& Entry : CustomIncantations)
	{
		if (Entry.SpellId == SpellId && !Entry.CustomText.IsEmpty())
		{
			if (Entry.LanguageCode == TargetLang || Entry.LanguageCode.IsNone())
			{
				OutText = Entry.CustomText;
				OutReadingHint = Entry.ReadingHint;
				return true;
			}
		}
	}

	if (const UVoiceSpellDefinitionDataAsset* Spell = FindSpellDefinition(SpellId))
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

FString UVoiceCastingComponent::GetDefaultPresetDisplayText(FName SpellId, FName LanguageCode) const
{
	const FName TargetLang = LanguageCode.IsNone() ? DefaultLanguageCode : LanguageCode;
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
	const FName EffectiveLang = LanguageCodeOverride.IsNone() ? DefaultLanguageCode : LanguageCodeOverride;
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

	OutEffectiveLang = LanguageCodeOverride.IsNone() ? DefaultLanguageCode : LanguageCodeOverride;
	if (!GetEffectiveIncantation(SpellId, OutEffectiveLang, OutIncantationText, OutReadingHint))
	{
		UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Chant rejected: No incantation text found for SpellId '%s' (%s)."),
			*SpellId.ToString(), *OutEffectiveLang.ToString());
		return false;
	}

	OutRules = GetEffectiveRules(SpellId);
	const FVoiceChantMatchConfig MatchCfg = OutRules ? OutRules->MatchConfig : FVoiceChantMatchConfig();

	LocalTracker.StartChant(OutIncantationText, OutEffectiveLang.ToString(), MatchCfg, OutReadingHint);
	if (!LocalTracker.IsActive())
	{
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

	TArray<FString> DisplayTokens;
	DisplayTokens.Reserve(LocalTracker.GetTokens().Num());
	for (const FVoiceChantToken& Tok : LocalTracker.GetTokens())
	{
		DisplayTokens.Add(Tok.DisplayText);
	}

	OnChantStarted.Broadcast(SpellId, DisplayTokens, OutEffectiveLang);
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
	if (UVoiceRecognizerSubsystem* Subsystem = BoundRecognizerSubsystem.Get())
	{
		if (Rules)
		{
			Subsystem->ConfigureVAD(Rules->VADConfig);
		}
		const EVoiceActivationMode Mode = Rules ? Rules->DefaultActivationMode : EVoiceActivationMode::PushToChant;
		const FString PromptHint = FormatWhisperPromptHint(LocalTracker.GetTokens(), IncantationText);
		Subsystem->StartListening(EffectiveLang.ToString(), PromptHint, Mode);
	}

	return true;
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
}

void UVoiceCastingComponent::EndChant(bool bFlushFinal)
{
	if (!IsOwnerLocallyControlled() || !bLocalChantActive || ActiveLocalInputMode != EVoiceCastInputMode::Voice)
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
				2.5f,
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
	if (CleanEntry.LanguageCode.IsNone())
	{
		CleanEntry.LanguageCode = DefaultLanguageCode;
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

	const FName EffectiveLang = LanguageCodeOverride.IsNone() ? DefaultLanguageCode : LanguageCodeOverride;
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
	}
	BoundRecognizerSubsystem.Reset();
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

		// Guard against initial_prompt echo when no actual VAD speech duration occurred.
		if (!bProcessingMockTranscript)
		{
			const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(ActiveLocalSpellId);
			const float MinSpeechPerToken = Rules ? Rules->MinSpeechSecondsPerMatchedToken : 0.12f;
			const float RequiredSec = FMath::Max(0.15f, (LocalTracker.GetMatchedCount() + 1) * MinSpeechPerToken);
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

	TArray<FVoiceChantTrackerEvent> Events;
	LocalTracker.ProcessTranscript(Packet.RawText, Packet.bIsFinal, Events);
	ProcessTrackerEvents(Events, LocalPeakMicNormalized, true);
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

void UVoiceCastingComponent::FinishLocalChantSession(bool bSendCompletionToServer, bool bClientSucceeded)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LocalFlushTimeoutHandle);
		World->GetTimerManager().ClearTimer(LocalNoMicHoldTimerHandle);
	}

	const uint8 FinishedSession = ActiveLocalSessionId;
	const FName FinishedSpell = ActiveLocalSpellId;
	float LocalPower = LocalTracker.GetCurrentSpellPower();
	float LocalAcc = LocalTracker.GetAccuracyRatio();
	if (ActiveLocalInputMode == EVoiceCastInputMode::NoMicHold)
	{
		const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(FinishedSpell);
		const FVoiceChantMatchConfig MatchCfg = Rules ? Rules->MatchConfig : FVoiceChantMatchConfig();
		LocalPower = FMath::Clamp(MatchCfg.BaseSpellPower, MatchCfg.MinSpellPower, MatchCfg.MaxSpellPower);
		LocalAcc = bClientSucceeded ? 1.0f : 0.0f;
	}

	bLocalChantActive = false;
	bWaitingForFinalFlush = false;
	ActiveLocalInputMode = EVoiceCastInputMode::Voice;
	UnbindFromRecognizerSubsystem();

	if (bSendCompletionToServer)
	{
		FVector Origin = FVector::ZeroVector;
		FVector Dir = FVector::ForwardVector;
		GetOwnerCastTransform(Origin, Dir);
		Server_CompleteChant(FinishedSession, bClientSucceeded, Origin, Dir);

		// Non-listen-server owning clients get immediate local completion feedback; listen-server owner gets it from ResolveServerChant.
		if (GetOwnerRole() < ROLE_Authority)
		{
			OnChantCompleted.Broadcast(FinishedSpell, bClientSucceeded, LocalPower, LocalAcc);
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

	FString CleanText = SanitizeIncantationText(Entry.CustomText).Left(MaxCustomIncantationChars);
	FString CleanReading = SanitizeIncantationText(Entry.ReadingHint).Left(MaxCustomIncantationChars);
	const FName CleanLang = Entry.LanguageCode.IsNone() ? DefaultLanguageCode : FName(*Entry.LanguageCode.ToString().ToLower());

	const TArray<FVoiceChantToken> Tokens = FVoiceTextNormalizer::TokenizeIncantation(CleanText, CleanLang.ToString(), CleanReading);
	if (Tokens.Num() < Spell->MinTokenCount || Tokens.Num() > Spell->MaxTokenCount)
	{
		UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Server rejected custom incantation for '%s': token count %d outside [%d, %d]."),
			*Entry.SpellId.ToString(), Tokens.Num(), Spell->MinTokenCount, Spell->MaxTokenCount);
		return;
	}

	const UVoiceChantRulesDataAsset* Rules = GetEffectiveRules(Entry.SpellId);
	const int32 MaxConsecutive = Rules ? Rules->MaxConsecutiveDuplicateTokens : 3;
	if (ExceedsConsecutiveDuplicateLimit(Tokens, MaxConsecutive))
	{
		UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Server rejected custom incantation for '%s': exceeds max consecutive duplicate tokens (%d)."),
			*Entry.SpellId.ToString(), MaxConsecutive);
		return;
	}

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
	const float DynamicDuration = FMath::Max(BaseDuration + (static_cast<float>(ClampedTotal) * ExtraPerToken), HoldDuration) + GraceSeconds;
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

	const int32 MaxMistakes = Rules ? Rules->MatchConfig.MaxAllowedMistakes : 2;
	if (ReplicatedChantState.FailedCount > MaxMistakes)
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

	if (ServerActiveInputMode == EVoiceCastInputMode::NoMicHold)
	{
		// Hold-to-Cast resolves on hold channel duration (10% jitter tolerance) at base power only.
		const float RequiredHoldSec = (Rules ? Rules->NoMicHoldChannelSeconds : 2.0f) * 0.90f;
		const double ElapsedHoldSec = World->GetTimeSeconds() - ServerChantStartTime;
		bAuthoritativeSuccess = bAllowSpellExecution && !bRagdolled && (ElapsedHoldSec >= static_cast<double>(RequiredHoldSec));
		Matched = bAuthoritativeSuccess ? Total : 0;
		AccuracyRatio = bAuthoritativeSuccess ? 1.0f : 0.0f;
	}
	else
	{
		// Voice & No-Mic Typed Chant share full server-authoritative power scaling + anti-cheese rules.
		int32 CreditedPowerTokens = 0;
		if (ServerAuthoritativeTokens.Num() == ServerTokenRecordedFlags.Num())
		{
			TSet<FString> CreditedUniqueSet;
			for (int32 i = 0; i < ServerAuthoritativeTokens.Num(); ++i)
			{
				if (ServerTokenRecordedFlags[i] != 1)
				{
					continue;
				}
				const FString& NormTok = ServerAuthoritativeTokens[i].NormalizedText;
				if (FVoiceTextNormalizer::SplitGraphemeClusters(NormTok).Num() < MatchCfg.MinGraphemesForPowerBonus)
				{
					continue;
				}
				if (MatchCfg.bUniqueTokensOnlyForPowerBonus)
				{
					if (CreditedUniqueSet.Contains(NormTok))
					{
						continue;
					}
					CreditedUniqueSet.Add(NormTok);
				}
				++CreditedPowerTokens;
			}
		}
		else
		{
			CreditedPowerTokens = Matched;
		}

		const float RawPower = MatchCfg.BaseSpellPower
			+ (CreditedPowerTokens * MatchCfg.PowerScalePerMatchedWord)
			- (Failed * MatchCfg.FizzlePowerPenalty);
		FinalPower = FMath::Clamp(RawPower, MatchCfg.MinSpellPower, MatchCfg.MaxSpellPower);

		bAuthoritativeSuccess = bAllowSpellExecution
			&& !bRagdolled
			&& (Failed <= MatchCfg.MaxAllowedMistakes)
			&& (AccuracyRatio >= MatchCfg.MinCompletionRatio);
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
		CastContext.SpokenIncantation = ReplicatedChantState.ActiveIncantationText;
		CastContext.CastInputMode = ServerActiveInputMode;
		CastContext.SyllableCount = (ServerActiveInputMode == EVoiceCastInputMode::NoMicHold)
			? 6
			: EstimateSyllableCount(CastContext.SpokenIncantation, CastContext.LanguageCode);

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
		if (Ch < 0x0020 || Ch == 0x007F)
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
	Out.TrimStartAndEndInline();
	return Out;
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
