// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/ScrubbyGhostAnimInstance.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"

void UScrubbyGhostAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	CacheOwnerReferences();
}

void UScrubbyGhostAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	if (!CachedGhostCharacter.IsValid() || !CachedMovementComponent.IsValid())
	{
		CacheOwnerReferences();
	}

	const AScrubbyGhostCharacter* Ghost = CachedGhostCharacter.Get();
	if (!Ghost)
	{
		GroundSpeed = 0.0f;
		NormalizedSpeed = 0.0f;
		bIsMoving = false;
		bIsRunning = false;
		bIsFalling = false;
		GhostState = EScrubbyGhostState::Idle;
		AttackPhase = EScrubbyGhostAttackPhase::None;
		bIsDisabled = false;
		bIsFrozenByGaze = false;
		bIsStunned = false;
		bIsCharging = false;
		bIsAttacking = false;
		UnfreezeLocomotionHoldRemaining = 0.0f;
		bWasFrozenByGaze = false;
		return;
	}

	const UCharacterMovementComponent* MoveComp = CachedMovementComponent.Get();
	GhostState = Ghost->GetCurrentGhostState();
	AttackPhase = Ghost->GetCurrentAttackPhase();
	bIsDisabled = (GhostState == EScrubbyGhostState::Disabled);
	const bool bNowFrozen = Ghost->IsFrozenByGaze();
	if (bWasFrozenByGaze && !bNowFrozen)
	{
		UnfreezeLocomotionHoldRemaining = UnfreezeLocomotionHoldDuration;
	}
	bWasFrozenByGaze = bNowFrozen;
	bIsFrozenByGaze = bNowFrozen;

	bIsStunned = (GhostState == EScrubbyGhostState::Stunned);
	bIsCharging = (GhostState == EScrubbyGhostState::Attack && AttackPhase == EScrubbyGhostAttackPhase::Warning);
	bIsAttacking = (GhostState == EScrubbyGhostState::Attack && AttackPhase == EScrubbyGhostAttackPhase::Hit);
	bIsFalling = MoveComp ? MoveComp->IsFalling() : false;

	// Preserve frozen locomotion pose flags while watched so ABP never drops to Idle mid-freeze or on first unfreeze frames.
	if (bNowFrozen && !bIsStunned && !bIsDisabled)
	{
		return;
	}

	const float LiveSpeed = Ghost->GetVelocity().Size2D();
	if (UnfreezeLocomotionHoldRemaining > 0.0f)
	{
		UnfreezeLocomotionHoldRemaining = FMath::Max(0.0f, UnfreezeLocomotionHoldRemaining - DeltaSeconds);
		const bool bInLocomotionState = (GhostState == EScrubbyGhostState::Chasing || GhostState == EScrubbyGhostState::Roaming);
		if (LiveSpeed <= MovingSpeedThreshold && bInLocomotionState)
		{
			return;
		}
		UnfreezeLocomotionHoldRemaining = 0.0f;
	}

	GroundSpeed = LiveSpeed;
	const float MaxSpeed = MoveComp ? MoveComp->MaxWalkSpeed : 0.0f;
	NormalizedSpeed = (MaxSpeed > KINDA_SMALL_NUMBER) ? FMath::Clamp(GroundSpeed / MaxSpeed, 0.0f, 1.0f) : 0.0f;
	bIsMoving = GroundSpeed > MovingSpeedThreshold;
	bIsRunning = GroundSpeed >= RunSpeedThreshold;
}

void UScrubbyGhostAnimInstance::CacheOwnerReferences()
{
	AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(TryGetPawnOwner());
	CachedGhostCharacter = Ghost;
	CachedMovementComponent = Ghost ? Ghost->GetCharacterMovement() : nullptr;
}
