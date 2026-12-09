// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include "VoiceSpellDefinitionDataAsset.generated.h"

class AScrubbyVoiceSpellBase;
class UTexture2D;
class UVoiceChantRulesDataAsset;

/**
 * DataAsset defining a voice-activated spell, its default EN/TH/JA incantation presets,
 * custom-incantation constraints, cooldown, and replicated spell actor class.
 */
UCLASS(BlueprintType)
class SCRUBBYBOOGAME_API UVoiceSpellDefinitionDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Unique identifier referenced by UVoiceCastingComponent and replicated chant state. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FName SpellId = NAME_None;

	/** Localized display name shown in spellbooks and HUD. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FText DisplayName;

	/** Optional UI icon for spellbook and HUD slots. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	TObjectPtr<UTexture2D> Icon;

	/** Accent color used for floating arcane runes and UMG token chips. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FLinearColor RuneColor = FLinearColor(0.25f, 0.75f, 1.0f, 1.0f);

	/** Default incantations keyed by ISO-639-1 language code ("en", "th", "ja"). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	TMap<FName, FVoiceIncantationPreset> DefaultIncantationsByLanguage;

	/** Whether players can author their own custom incantation text for this spell. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	bool bAllowCustomIncantation = true;

	/** Minimum required token count when players write a custom incantation. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1", ClampMax = "12"))
	int32 MinTokenCount = 1;

	/** Maximum allowed token count when players write a custom incantation (supports long Archer-style chants). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1", ClampMax = "64"))
	int32 MaxTokenCount = 32;

	/** Maximum number of teleprompter lines allowed for this spell (1-8). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "1", ClampMax = "8"))
	int32 MaxLineCount = 8;

	/** Optional per-spell rules override (uses UVoiceCastingComponent::DefaultChantRules when unset). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	TObjectPtr<UVoiceChantRulesDataAsset> RulesOverride;

	/** Cooldown in seconds applied on the server after a successful cast. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float CooldownSeconds = 3.0f;

	/** Replicated spell actor spawned by the server upon successful chant completion. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	TSubclassOf<AScrubbyVoiceSpellBase> SpellActorClass;

	/** Optional tag identifier reserved for future Gameplay Ability System (GAS) integration. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FName OptionalGameplayTagName = NAME_None;

	/** Resolves the default incantation preset for LanguageCode (falling back to "en" or the first entry). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	bool GetPresetForLanguage(FName LanguageCode, FVoiceIncantationPreset& OutPreset) const;
};
