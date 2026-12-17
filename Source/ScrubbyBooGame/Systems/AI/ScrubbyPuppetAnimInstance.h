// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/AI/ScrubbyGhostAnimInstance.h"
#include "Systems/AI/ScrubbyPuppetBehaviorComponent.h"
#include "ScrubbyPuppetAnimInstance.generated.h"

/**
 * Puppet Ghost (G1) AnimInstance exposing both base ghost locomotion/stun state
 * and Puppet-specific behavioral phases for ABP_Ghost_Puppet.
 */
UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API UScrubbyPuppetAnimInstance : public UScrubbyGhostAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

protected:
	/** Replicated behavioral phase mirrored from UScrubbyPuppetBehaviorComponent. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet|Animation")
	EScrubbyPuppetPhase PuppetPhase = EScrubbyPuppetPhase::IdleFrozen;

	/** True while the Puppet is actively stalking toward a player. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet|Animation")
	bool bIsStalking = false;

	/** True during the Reaching telegraph phase (maps to Puppet_Charge). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet|Animation")
	bool bIsReaching = false;

	/** True during the active TugOfWar or direct attack phase (maps to Puppet_Attack). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet|Animation")
	bool bIsTugging = false;

	/** True while the Puppet is in RetreatCooldown. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet|Animation")
	bool bIsRetreating = false;

	/** Cached Puppet behavior component on the owning ghost character. */
	TWeakObjectPtr<UScrubbyPuppetBehaviorComponent> CachedPuppetBehavior;

private:
	void CachePuppetBehavior();
};
