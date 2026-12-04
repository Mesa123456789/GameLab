// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/VoiceCasting/Gameplay/ScrubbyVoiceSpellBase.h"
#include "ScrubbyPushSpellBase.generated.h"

/**
 * Replicated Push Spell (คาถาผลัก) actor driven by syllable-count range scaling.
 * - Short (2-4 syllables) = ~2m (200 cm), Medium (5-8) = ~3m (300 cm), Long (9+) = ~5m (500 cm).
 * - Loudness does NOT affect push distance/force.
 * - Pushes Ghosts (interrupting Telegraphs), Teammates (ragdolling with 0 durability damage, spilling held items,
 *   and interrupting Puppet Tug-of-War & Revival Rituals), and Physics Props.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyPushSpellBase : public AScrubbyVoiceSpellBase
{
	GENERATED_BODY()

public:
	AScrubbyPushSpellBase();

	virtual void ExecuteVoiceSpell_Implementation(const FVoiceSpellCastContext& InContext) override;

	/** Computes effective AoE push range (cm) from syllable count (GDD §07). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting|Push")
	float ComputePushRangeFromSyllables(int32 SyllableCount) const;

protected:
	/** Push radius/distance (cm) for short chants (2-4 syllables). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "50.0"))
	float ShortPushRangeCm = 200.0f;

	/** Push radius/distance (cm) for medium chants (5-8 syllables) and No-Mic Hold fallback. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "50.0"))
	float MediumPushRangeCm = 300.0f;

	/** Push radius/distance (cm) for long chants (9+ syllables). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "50.0"))
	float LongPushRangeCm = 500.0f;

	/** Ragdoll duration (seconds) applied to pushed teammates (0 durability damage). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "0.5", ClampMax = "4.0"))
	float AllyRagdollDuration = 1.4f;

	/** Radial physics impulse strength applied to loose physics props. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "0.0"))
	float PropPushImpulse = 550.0f;

	/** Cosmetic Blueprint hook fired on Server and Clients with resolved push metrics. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|VoiceCasting|Push")
	void BP_OnPushSpellExecuted(float EffectiveRangeCm, int32 GhostsHit, int32 AlliesHit);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnPushSpellExecuted(float EffectiveRangeCm, int32 GhostsHit, int32 AlliesHit);
};
