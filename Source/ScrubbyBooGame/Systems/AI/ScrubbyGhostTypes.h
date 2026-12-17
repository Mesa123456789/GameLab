// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ScrubbyGhostTypes.generated.h"

/**
 * High-level behavior states for ScrubbyBoo ghosts.
 */
UENUM(BlueprintType)
enum class EScrubbyGhostState : uint8
{
	/** Hidden with collision and AI paused until triggered to appear. */
	Disabled UMETA(DisplayName = "Disabled"),

	/** Playing spawn/appear sequence before entering active patrol. */
	Appear UMETA(DisplayName = "Appear"),

	/** Standing briefly between roaming destinations. */
	Idle UMETA(DisplayName = "Idle"),

	/** Wandering NavMesh patrol points or checking a last known stimulus location. */
	Roaming UMETA(DisplayName = "Roaming"),

	/** Actively pursuing a sensed player target. */
	Chasing UMETA(DisplayName = "Chasing"),

	/** Performing an ambush/first-encounter scare (with per-player anti-spam). */
	JumpScare UMETA(DisplayName = "Jump Scare"),

	/** Executing the three-phase combat attack (Warning -> Hit -> Recovery). */
	Attack UMETA(DisplayName = "Attack"),

	/** Temporarily incapacitated by a spell or timed counter-reaction. */
	Stunned UMETA(DisplayName = "Stunned")
};

/**
 * Sub-phases inside the Attack state.
 */
UENUM(BlueprintType)
enum class EScrubbyGhostAttackPhase : uint8
{
	/** Not currently attacking. */
	None UMETA(DisplayName = "None"),

	/** Telegraph / windup cue before damage lands. */
	Warning UMETA(DisplayName = "Warning"),

	/** Active hit window where damage is applied. */
	Hit UMETA(DisplayName = "Hit"),

	/** Post-hit recovery pause before re-evaluating targets. */
	Recovery UMETA(DisplayName = "Recovery")
};

/**
 * Outcome of a held-tool swing impact against a ghost (for distinct stun/bonk/poise feedback).
 */
UENUM(BlueprintType)
enum class EScrubbyGhostBonkResult : uint8
{
	/** Mop Lv.3 (or test override) stunned or countered the ghost. */
	Stunned UMETA(DisplayName = "Stunned"),

	/** Hit launched/knocked back the ghost without triggering a full stun. */
	KnockedBack UMETA(DisplayName = "Knocked Back"),

	/** Hit connected during knockback cooldown or Attack::Hit poise (audio/VFX only). */
	PoiseBlocked UMETA(DisplayName = "Poise Blocked")
};

/**
 * Anti-spam rule controlling how often a ghost can JumpScare the same player.
 */
UENUM(BlueprintType)
enum class EScrubbyJumpScareMode : uint8
{
	/** Each player can only be jumpscared once (until disabled if reset is enabled). */
	OncePerPlayer UMETA(DisplayName = "Once Per Player"),

	/** Same player can be jumpscared again only after JumpScareCooldownDuration elapses. */
	CooldownPerPlayer UMETA(DisplayName = "Cooldown Per Player"),

	/** This ghost never enters the JumpScare state automatically. */
	Disabled UMETA(DisplayName = "Disabled")
};

/**
 * Data-driven configuration asset for tuning individual ScrubbyBoo ghost variants.
 */
UCLASS(BlueprintType)
class SCRUBBYBOOGAME_API UGhostConfigDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// --- Lifecycle ---

	/** Seconds spent in Appear before transitioning to Idle/Roaming. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Lifecycle", meta = (ClampMin = "0.0"))
	float AppearDuration = 1.5f;

	/** Default seconds before a Disabled ghost automatically re-appears (0 = stay disabled until AppearGhost is called). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Lifecycle", meta = (ClampMin = "0.0"))
	float DefaultDisableDuration = 20.0f;

	/** Minimum seconds spent in Idle between roaming moves. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Lifecycle", meta = (ClampMin = "0.0"))
	float IdleMinDuration = 1.5f;

	/** Maximum seconds spent in Idle between roaming moves. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Lifecycle", meta = (ClampMin = "0.0"))
	float IdleMaxDuration = 3.5f;

	// --- Movement ---

	/** Movement speed while roaming randomly (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Movement", meta = (ClampMin = "0.0"))
	float RoamSpeed = 220.0f;

	/** Movement speed while checking a last known target location (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Movement", meta = (ClampMin = "0.0"))
	float InvestigateSpeed = 280.0f;

	/** Movement speed while chasing a visible target (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Movement", meta = (ClampMin = "0.0"))
	float ChaseSpeed = 420.0f;

	/** Radius around the ghost for picking random NavMesh roam destinations (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Movement", meta = (ClampMin = "100.0"))
	float RoamRadius = 1200.0f;

	/** NavMesh path acceptance radius (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Movement", meta = (ClampMin = "10.0"))
	float AcceptanceRadius = 75.0f;

	/** Maximum seconds spent moving toward a single roam or investigate point before picking a new goal. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Movement", meta = (ClampMin = "1.0"))
	float MaxRoamMoveDuration = 10.0f;

	// --- Perception ---

	/** Distance at which the ghost can spot players (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Perception", meta = (ClampMin = "100.0"))
	float SightRadius = 1600.0f;

	/** Distance at which an already-seen player exits sight radius (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Perception", meta = (ClampMin = "100.0"))
	float LoseSightRadius = 2000.0f;

	/** Half-angle of the ghost's vision cone in degrees. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Perception", meta = (ClampMin = "5.0", ClampMax = "180.0"))
	float SightFOVDegrees = 75.0f;

	/** Maximum hearing range for noise events (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Perception", meta = (ClampMin = "0.0"))
	float HearingRange = 1400.0f;

	/** Minimum hearing stimulus loudness required for the ghost to react. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Perception", meta = (ClampMin = "0.0"))
	float MinHearingLoudness = 0.1f;

	/** Noise loudness at or above which the ghost sprints at ChaseSpeed toward the sound. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Perception", meta = (ClampMin = "0.0"))
	float LoudNoiseSprintThreshold = 0.8f;

	/** Only switch chase target to another newly spotted player if they are closer than CurrentDist * Ratio. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Perception", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float TargetSwitchDistanceRatio = 0.75f;

	/** Close-range radius around the target's last seen spot where sight remains active even if sidestepped (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Perception", meta = (ClampMin = "0.0"))
	float CloseAwarenessRadius = 350.0f;

	/** Seconds the ghost keeps chasing toward LastKnownLocation after losing direct sight before dropping back to Roaming. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Perception", meta = (ClampMin = "0.0"))
	float LoseSightGraceDuration = 2.0f;

	/** Optional maximum seconds to chase continuously before giving up and returning to Roaming (0 = unlimited while in sight). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Perception", meta = (ClampMin = "0.0"))
	float MaxChaseDuration = 0.0f;

	/** Seconds spent looking around at a lost target's last known location before resuming roaming. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Perception", meta = (ClampMin = "0.0"))
	float InvestigateWaitDuration = 2.5f;

	// --- JumpScare ---

	/** Anti-spam rule controlling repeat jumpscares on the same player. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|JumpScare")
	EScrubbyJumpScareMode JumpScareMode = EScrubbyJumpScareMode::OncePerPlayer;

	/** Cooldown before the same player can be jumpscared again when JumpScareMode is CooldownPerPlayer. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|JumpScare", meta = (ClampMin = "0.0"))
	float JumpScareCooldownDuration = 45.0f;

	/** If true, disabling the ghost clears per-player jumpscare history so it can ambush again on return. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|JumpScare")
	bool bResetJumpScareOnDisable = true;

	/** Distance within which the ghost can trigger a JumpScare (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|JumpScare", meta = (ClampMin = "50.0"))
	float JumpScareRange = 220.0f;

	/** Duration of the JumpScare state before resuming Chase/Roaming (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|JumpScare", meta = (ClampMin = "0.1"))
	float JumpScareDuration = 1.2f;

	/** Optional damage dealt by JumpScare (0 = pure scare with no damage). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|JumpScare", meta = (ClampMin = "0.0"))
	float JumpScareDamage = 0.0f;

	// --- Attack ---

	/** Distance within which the ghost can start an Attack (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Attack", meta = (ClampMin = "50.0"))
	float AttackRange = 175.0f;

	/** Duration of the Warning phase before the hit lands (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Attack", meta = (ClampMin = "0.0"))
	float AttackWarningDuration = 0.5f;

	/** Duration of the Hit phase (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Attack", meta = (ClampMin = "0.0"))
	float AttackHitDuration = 0.25f;

	/** Duration of the post-hit Recovery phase (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Attack", meta = (ClampMin = "0.0"))
	float AttackRecoveryDuration = 1.4f;

	/** Cooldown between attacks while the ghost can still chase or roam (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Attack", meta = (ClampMin = "0.0"))
	float AttackCooldownDuration = 7.0f;

	/** Damage dealt during the Hit phase via UGameplayStatics::ApplyDamage. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Attack", meta = (ClampMin = "0.0"))
	float AttackDamage = 35.0f;

	/** Distance held while facing the player during AttackCooldown (0 = move up to AcceptanceRadius). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Attack", meta = (ClampMin = "0.0"))
	float CooldownStalkDistance = 280.0f;

	// --- Stun ---

	/** Duration of the Stunned state after a valid counter or spell hit (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun", meta = (ClampMin = "0.0"))
	float StunDuration = 0.8f;

	/** Whether StunGhost succeeds while the ghost is in Attack Warning phase. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun")
	bool bCanStunDuringWarning = true;

	/** Whether StunGhost succeeds while the ghost is in Attack Hit phase. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun")
	bool bCanStunDuringHit = false;

	/** Whether StunGhost succeeds while the ghost is in Attack Recovery phase. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun")
	bool bCanStunDuringRecovery = true;
};
