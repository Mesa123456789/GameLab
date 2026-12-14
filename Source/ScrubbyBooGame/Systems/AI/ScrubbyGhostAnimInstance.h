// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Systems/AI/ScrubbyGhostTypes.h"
#include "ScrubbyGhostAnimInstance.generated.h"

class AScrubbyGhostCharacter;
class UCharacterMovementComponent;

/**
 * Reusable AnimInstance base for ScrubbyBoo ghost characters.
 * Reads replicated state and movement data from AScrubbyGhostCharacter for clean AnimGraph state machines.
 */
UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API UScrubbyGhostAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

protected:
	/** Minimum horizontal speed (cm/s) considered moving in the locomotion state machine. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation", meta = (ClampMin = "0.0"))
	float MovingSpeedThreshold = 10.0f;

	/** Horizontal speed (cm/s) at or above which locomotion switches from walk to run. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation", meta = (ClampMin = "0.0"))
	float RunSpeedThreshold = 300.0f;

	/** Seconds after unfreezing from gaze during which cached locomotion flags stay latched while velocity re-accelerates. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float UnfreezeLocomotionHoldDuration = 0.25f;

	/** Current 2D horizontal movement speed (cm/s). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	float GroundSpeed = 0.0f;

	/** Horizontal movement speed normalized against CharacterMovement MaxWalkSpeed [0..1]. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	float NormalizedSpeed = 0.0f;

	/** True when GroundSpeed exceeds MovingSpeedThreshold. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	bool bIsMoving = false;

	/** True when GroundSpeed meets or exceeds RunSpeedThreshold. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	bool bIsRunning = false;

	/** True while the ghost's CharacterMovement is falling/airborne. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	bool bIsFalling = false;

	/** Replicated high-level ghost state mirrored from AScrubbyGhostCharacter. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	EScrubbyGhostState GhostState = EScrubbyGhostState::Idle;

	/** Replicated attack sub-phase mirrored from AScrubbyGhostCharacter. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	EScrubbyGhostAttackPhase AttackPhase = EScrubbyGhostAttackPhase::None;

	/** True while the ghost is in the Disabled state. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	bool bIsDisabled = false;

	/** True while a player's gaze is freezing this ghost. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	bool bIsFrozenByGaze = false;

	/** True while the ghost is in the Stunned state. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	bool bIsStunned = false;

	/** True while the ghost is winding up / charging an attack (Attack::Warning). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	bool bIsCharging = false;

	/** True while the ghost is executing the active attack hit/strike (Attack::Hit). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Animation")
	bool bIsAttacking = false;

	/** Cached owning ghost character (resolved lazily if spawned dynamically). */
	TWeakObjectPtr<AScrubbyGhostCharacter> CachedGhostCharacter;

	/** Cached CharacterMovementComponent from the owning ghost. */
	TWeakObjectPtr<UCharacterMovementComponent> CachedMovementComponent;

private:
	void CacheOwnerReferences();

	float UnfreezeLocomotionHoldRemaining = 0.0f;
	bool bWasFrozenByGaze = false;
};
