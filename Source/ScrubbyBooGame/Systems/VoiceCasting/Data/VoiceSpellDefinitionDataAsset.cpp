// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/Data/VoiceSpellDefinitionDataAsset.h"

#include "Systems/VoiceCasting/Data/VoiceChantRulesDataAsset.h"
#include "Systems/VoiceCasting/Gameplay/ScrubbyVoiceSpellBase.h"

bool UVoiceSpellDefinitionDataAsset::GetPresetForLanguage(FName LanguageCode, FVoiceIncantationPreset& OutPreset) const
{
	if (const FVoiceIncantationPreset* Exact = DefaultIncantationsByLanguage.Find(LanguageCode))
	{
		OutPreset = *Exact;
		return true;
	}

	const FName LowerLang(*LanguageCode.ToString().ToLower());
	if (const FVoiceIncantationPreset* Lower = DefaultIncantationsByLanguage.Find(LowerLang))
	{
		OutPreset = *Lower;
		return true;
	}

	if (const FVoiceIncantationPreset* FallbackEn = DefaultIncantationsByLanguage.Find(FName(TEXT("en"))))
	{
		OutPreset = *FallbackEn;
		return true;
	}

	for (const TPair<FName, FVoiceIncantationPreset>& Pair : DefaultIncantationsByLanguage)
	{
		OutPreset = Pair.Value;
		return true;
	}

	return false;
}
