// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/VoiceCasting/Gameplay/ScrubbyVoiceSpellBase.h"
#include "ScrubbyPushSpellBase.generated.h"

/**
 * Replicated Push Spell actor driven by syllable-count range scaling & early-release tiering:
 * - Short (2-4 syllables) = ~2m (200 cm), Medium (5-8) = ~3m (300 cm), Long (9-19) = ~5m (500 cm),
 *   Grand Aria (20+ syllables) = ~8m (800 cm) shockwave + extra Ghost stun + stronger prop blast.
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

	/** Computes effective AoE push range (cm) from syllable count (Tiers 1-4). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting|Push")
	float ComputePushRangeFromSyllables(int32 SyllableCount) const;

	/** Returns Push Spell tier index from syllable count (1 = Short, 2 = Medium, 3 = Long, 4 = Grand Aria). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting|Push")
	int32 GetPushTierFromSyllables(int32 SyllableCount) const;

	/** Returns Push Spell tier index from clean completed lines (1=1-2, 2=3-4, 3=5-6, 4=7-8 Grand Aria). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting|Push")
	int32 GetPushTierFromCleanLines(int32 CleanLinesCompleted) const;

protected:
	/** Push radius/distance (cm) for short chants (2-4 syllables). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "50.0"))
	float ShortPushRangeCm = 200.0f;

	/** Push radius/distance (cm) for medium chants (5-8 syllables) and No-Mic Hold fallback. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "50.0"))
	float MediumPushRangeCm = 300.0f;

	/** Push radius/distance (cm) for long chants (9-19 syllables). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "50.0"))
	float LongPushRangeCm = 500.0f;

	/** Minimum syllable count required to reach Tier 4 (Grand Aria / Archer-style full chant). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "10"))
	int32 GrandPushMinSyllables = 20;

	/** Minimum clean completed lines (out of 8) required to trigger Tier 4 Grand Aria Ghost stun & blast. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "1", ClampMax = "8"))
	int32 GrandPushMinCleanLines = 7;

	/** Push radius/distance (cm) for Tier 4 Grand Aria chants (20+ syllables). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "100.0"))
	float GrandPushRangeCm = 800.0f;

	/** Extra Ghost stun duration (seconds) applied by Tier 4 Grand Aria chants. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "0.5", ClampMax = "15.0"))
	float GrandPushGhostStunDuration = 4.5f;

	/** Prop knockback impulse multiplier applied by Tier 4 Grand Aria chants. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting|Push", meta = (ClampMin = "1.0", ClampMax = "5.0"))
	float GrandPropImpulseMultiplier = 1.6f;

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
