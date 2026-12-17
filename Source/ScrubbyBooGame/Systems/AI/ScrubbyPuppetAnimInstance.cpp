// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/ScrubbyPuppetAnimInstance.h"

#include "Systems/AI/ScrubbyGhostCharacter.h"

void UScrubbyPuppetAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	CachePuppetBehavior();
}

void UScrubbyPuppetAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	if (!CachedPuppetBehavior.IsValid())
	{
		CachePuppetBehavior();
	}

	const UScrubbyPuppetBehaviorComponent* PuppetBehavior = CachedPuppetBehavior.Get();
	if (!PuppetBehavior)
	{
		PuppetPhase = EScrubbyPuppetPhase::IdleFrozen;
		bIsStalking = false;
		bIsReaching = false;
		bIsTugging = false;
		bIsRetreating = false;
		return;
	}

	PuppetPhase = PuppetBehavior->GetPuppetPhase();
	bIsStalking = (PuppetPhase == EScrubbyPuppetPhase::Stalking);
	bIsReaching = (PuppetPhase == EScrubbyPuppetPhase::Reaching);
	bIsTugging = (PuppetPhase == EScrubbyPuppetPhase::TugOfWar);
	bIsRetreating = (PuppetPhase == EScrubbyPuppetPhase::RetreatCooldown);

	const bool bPlayingStrike = PuppetBehavior->IsPlayingAttackStrike();
	bIsCharging = (bIsReaching || (bIsTugging && !bPlayingStrike)) && !bIsStunned;
	bIsAttacking = bPlayingStrike && !bIsStunned;
}

void UScrubbyPuppetAnimInstance::CachePuppetBehavior()
{
	const AScrubbyGhostCharacter* Ghost = CachedGhostCharacter.Get();
	CachedPuppetBehavior = Ghost ? Ghost->FindComponentByClass<UScrubbyPuppetBehaviorComponent>() : nullptr;
}
