// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include "VoiceSpellExecutorInterface.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class UVoiceSpellExecutorInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * Decoupled execution interface implemented by AScrubbyVoiceSpellBase (and optionally
 * by a future GAS Ability bridge) so UVoiceCastingComponent stays independent of spell logic.
 */
class SCRUBBYBOOGAME_API IVoiceSpellExecutorInterface
{
	GENERATED_BODY()

public:
	/** Executes spell gameplay logic on the server using validated cast parameters. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting")
	void ExecuteVoiceSpell(const FVoiceSpellCastContext& CastContext);
};
