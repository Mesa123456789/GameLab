// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ScrubbyGhostBehaviorBase.generated.h"

class AAIController;
class AScrubbyGhostCharacter;

/**
 * Shared modular base component for specialized ScrubbyBoo ghost behaviors
 * (Puppet, Kuman, Nobleman) attached to AScrubbyGhostCharacter.
 */
UCLASS(Abstract, ClassGroup = (ScrubbyBoo))
class SCRUBBYBOOGAME_API UScrubbyGhostBehaviorBase : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyGhostBehaviorBase();

	/** Returns true when this component drives the ghost's custom AI loop instead of the generic AI controller loop. */
	virtual bool HandlesCustomAI() const { return true; }

	/** Returns true during the ghost's specific Mop Lv.3 Counter-Swing window. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	virtual bool IsInCustomCounterWindow() const { return false; }

	/** Returns true if this ghost in its current form can interrupt an active Revival Ritual (Child Kuman = false). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	virtual bool CanInterruptRevivalRitual() const { return true; }

	/** Server-side notification when a player lands a valid Mop Lv.3 Counter-Swing during the Counter Window. */
	virtual void OnGhostCountered() {}

	/** Server-side notification when a player's Voice Push Spell hits this ghost. Returns true if a telegraph was interrupted. */
	virtual bool OnGhostPushedByChant(FVector PushDirection, float PushDistanceCm, bool bInterruptTelegraph) { return false; }

	/** Server-side notification when the Chaos Director emits a directive/noise stimulus to this ghost. */
	virtual void OnChaosDirectorStimulus(FVector TargetLocation, AActor* TargetActor, bool bUrgent) {}

protected:
	AScrubbyGhostCharacter* GetOwningGhost() const;
	AAIController* GetOwningAIController() const;
	bool HasOwnerAuthority() const;
	bool IsValidAliveTarget(const AActor* Candidate) const;
};
