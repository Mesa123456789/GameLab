// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Shared/ScrubbyImpactableInterface.h"
#include "Systems/AI/ScrubbyGhostTypes.h"
#include "TimerManager.h"
#include "ScrubbyGhostCharacter.generated.h"

class UGazeDetectionComponent;
class UScrubbyGhostBehaviorBase;
class AScrubbyGhostTerritoryVolume;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyGhostStateChanged, EScrubbyGhostState, NewState, EScrubbyGhostState, OldState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyGhostAttackPhaseChanged, EScrubbyGhostAttackPhase, NewPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyGhostJumpScare, AActor*, TargetPlayer);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyGhostAttackHit, AActor*, TargetPlayer, float, DamageApplied);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyGhostFreezeChanged, bool, bIsFrozen);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnScrubbyGhostBonkImpact, FVector, ImpactLocation, float, SwingSpeed, EScrubbyGhostBonkResult, BonkResult);
DECLARE_MULTICAST_DELEGATE_FourParams(FOnScrubbyGlobalGhostNoiseReported, UWorld*, FVector, float, AActor*);

/**
 * Server-authoritative base ghost character for ScrubbyBoo co-op horror.
 * Subclass in Blueprint (BP_Ghost_*) and assign a UGhostConfigDataAsset (DA_Ghost_*) for per-ghost tuning.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyGhostCharacter : public ACharacter, public IScrubbyImpactableInterface
{
	GENERATED_BODY()

public:
	AScrubbyGhostCharacter();

	// --- Delegates (Bindable in UMG / AnimBP / Blueprints) ---

	/** Fires on both server and clients whenever the ghost's high-level state changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI")
	FOnScrubbyGhostStateChanged OnGhostStateChanged;

	/** Fires on both server and clients whenever the Attack sub-phase changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI")
	FOnScrubbyGhostAttackPhaseChanged OnGhostAttackPhaseChanged;

	/** Fires on all clients when this ghost performs a JumpScare against TargetPlayer. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI")
	FOnScrubbyGhostJumpScare OnGhostJumpScare;

	/** Fires on the server when an Attack Hit applies damage to a player. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI")
	FOnScrubbyGhostAttackHit OnGhostAttackHit;

	/** Fires on both server and clients when gaze-freeze pause state toggles. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI")
	FOnScrubbyGhostFreezeChanged OnGhostFreezeChanged;

	/** Fires on both server and clients when struck by a swung tool, including distinct Stunned / KnockedBack / PoiseBlocked outcome. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI")
	FOnScrubbyGhostBonkImpact OnGhostBonkImpact;

	/** Native server-side multicast broadcast whenever any noise event is reported via ReportGhostNoise. */
	static FOnScrubbyGlobalGhostNoiseReported OnGlobalGhostNoiseReported;

	// --- Server State & Combat API ---

	/** Transitions the ghost to a new state on the server and updates movement speed + replication. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI")
	void SetGhostState(EScrubbyGhostState NewState);

	/** Updates the current Attack sub-phase on the server. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI")
	void SetAttackPhase(EScrubbyGhostAttackPhase NewPhase);

	/** Sets or clears the replicated player target actor on the server. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI")
	void SetCurrentTarget(AActor* NewTarget);

	/** Triggers Disabled -> Appear on the server. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI")
	void AppearGhost();

	/** Enters Disabled state, hides the ghost across all clients, and optionally schedules re-appearance. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI")
	void DisableGhost(float OverrideDuration = -1.0f);

	/** Attempts to stun the ghost (validating current attack phase timing). Returns true if stunned. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI")
	bool StunGhost(float OverrideDuration = -1.0f);

	/** Returns true when this ghost is currently in an open Mop Lv.3 Counter-Swing window. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Stun")
	bool IsInCounterWindow() const;

	/** Returns true if this ghost in its current form can interrupt an active Revival Ritual. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool CanInterruptRevivalRitual() const;

	/** Returns true if an attached custom ghost behavior component owns this ghost's AI loop. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool HasCustomBehaviorController() const;

	/** Server-only push/stagger applied by P2 Voice Push Spell. Returns true if a telegraph was interrupted. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI")
	bool TryPushStaggerGhost(FVector PushDirection, float PushDistanceCm, bool bInterruptTelegraph);

	// ~ IScrubbyImpactableInterface
	virtual bool OnServerToolSwingImpact_Implementation(const FScrubbySwingImpactInfo& ImpactInfo) override;

	/** Returns true if TargetPlayer is eligible for a JumpScare under the configured anti-spam rule. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool CanJumpScareTarget(AActor* TargetPlayer) const;

	/** Executes a JumpScare against TargetPlayer if allowed by anti-spam rules. Returns true if triggered. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI")
	bool TryTriggerJumpScare(AActor* TargetPlayer);

	/** Delivers AttackDamage to TargetPlayer if still valid and in attack reach. Returns damage applied. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI")
	float ApplyAttackHitToTarget(AActor* TargetPlayer);

	/** Starts the attack cooldown timer on the server (ghost can still move while cooling down). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI")
	void StartAttackCooldown();

	/** Returns true when the attack cooldown has elapsed. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool IsAttackCooldownReady() const;

	// --- Accessors & Config Helpers ---

	/** Returns the ghost's current replicated state. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	EScrubbyGhostState GetCurrentGhostState() const { return CurrentGhostState; }

	/** Returns the ghost's current replicated Attack sub-phase. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	EScrubbyGhostAttackPhase GetCurrentAttackPhase() const { return CurrentAttackPhase; }

	/** Returns the ghost's current replicated target actor. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	AActor* GetCurrentTarget() const { return CurrentTarget; }

	/** Returns the assigned configuration DataAsset (may be null; helpers fall back to defaults). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	UGhostConfigDataAsset* GetGhostConfig() const { return GhostConfig; }

	/** Returns true if a GazeDetectionComponent is currently watching this ghost. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool IsFrozenByGaze() const { return bIsFrozenByGaze; }

	/** Returns true when gaze freeze should actively pause movement/animations in the current state. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool ShouldFreezeCurrentState() const;

	/** Returns true while the ghost is briefly staggered by a bonk knockback launch (prevents MoveTo* from cancelling knockback). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool IsInKnockbackStagger() const;

	/** Server-friendly visibility trace from the ghost's eye location to TargetActor so melee hits cannot pass through solid walls. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool HasMeleeLineOfSightTo(const AActor* TargetActor) const;

	/** Called by UGazeDetectionComponent on server and clients when watched state changes. */
	void HandleGazeFreezeChanged(bool bNowWatched);

	/** Re-evaluates gaze-freeze pause state on the mesh and movement component. */
	void RefreshGazeFreezeVisuals();

	/** Overridable filter checking if this ghost can target Candidate (default: valid player-controlled Pawn). */
	UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category = "ScrubbyBoo|AI")
	bool BP_CanTargetActor(const AActor* Candidate) const;
	virtual bool BP_CanTargetActor_Implementation(const AActor* Candidate) const;

	/** Server-authoritative helper for footsteps, dropped items, or mic voice to emit a noise heard by ghosts. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI", meta = (WorldContext = "WorldContextObject"))
	static void ReportGhostNoise(UObject* WorldContextObject, FVector NoiseLocation, float Loudness = 1.0f, AActor* NoiseInstigator = nullptr, float MaxRange = 0.0f);

	/** Server-only toggle putting this ghost into visible dormant Idle Grace (pauses AI locomotion & perception until woken). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI")
	void SetDirectorDormantIdle(bool bInDormant);

	/** Returns true while this ghost is paused in the Ghost Director's Idle Grace state. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool IsDirectorDormantIdle() const { return bIsDirectorDormantIdle; }

	/** Returns optional designer-assigned patrol waypoints placed in the level. */
	const TArray<TObjectPtr<AActor>>& GetPatrolPoints() const { return PatrolPoints; }

	/** Returns optional actor tag used to auto-discover room patrol waypoints in the level. */
	FName GetPatrolActorTag() const { return PatrolActorTag; }

	/** Returns whether patrol waypoints should be visited in random order instead of sequentially. */
	bool ShouldRandomizePatrolOrder() const { return bRandomizePatrolOrder; }

	/** Returns true when this ghost is constrained to a level-placed TerritoryVolume. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Territory")
	bool HasTerritoryBound() const;

	/** Returns the optional territory bounds constraining this ghost (nullptr = free-roaming across the map). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Territory")
	AScrubbyGhostTerritoryVolume* GetTerritoryVolume() const { return TerritoryVolume; }

	/** Returns true when WorldPoint is inside TerritoryVolume (always true if no TerritoryVolume is assigned). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Territory")
	bool IsPointInsideTerritory(const FVector& WorldPoint) const;

	/** Clamps WorldPoint to TerritoryVolume bounds (returns WorldPoint unchanged if no TerritoryVolume is assigned). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Territory")
	FVector ClampPointToTerritory(const FVector& WorldPoint) const;

	/** Picks a random NavMesh-reachable point inside TerritoryVolume (returns false if no territory is assigned). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Territory")
	bool GetRandomPointInTerritory(FVector& OutLocation) const;

	/** Server-only timestamp when the current Stunned state ends. */
	double GetStunEndTime() const { return StunEndTime; }

	// Safe config readers with defaults when GhostConfig is unassigned.
	float GetAppearDuration() const;
	float GetIdleMinDuration() const;
	float GetIdleMaxDuration() const;
	float GetRoamSpeed() const;
	float GetInvestigateSpeed() const;
	float GetChaseSpeed() const;
	float GetRoamRadius() const;
	float GetAcceptanceRadius() const;
	float GetMaxRoamMoveDuration() const;
	float GetSightRadius() const;
	float GetLoseSightRadius() const;
	float GetSightFOVDegrees() const;
	float GetHearingRange() const;
	float GetMinHearingLoudness() const;
	float GetLoudNoiseSprintThreshold() const;
	float GetTargetSwitchDistanceRatio() const;
	float GetCloseAwarenessRadius() const;
	float GetLoseSightGraceDuration() const;
	float GetMaxChaseDuration() const;
	float GetInvestigateWaitDuration() const;
	float GetJumpScareRange() const;
	float GetJumpScareDuration() const;
	float GetAttackRange() const;
	float GetAttackWarningDuration() const;
	float GetAttackHitDuration() const;
	float GetAttackRecoveryDuration() const;
	float GetCooldownStalkDistance() const;

protected:
	/** DataAsset defining this ghost variant's speeds, ranges, attack timings, and stun rules. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	TObjectPtr<UGhostConfigDataAsset> GhostConfig;

	/** Optional room/area territory volume constraining where this ghost roams and chases. Leave empty to roam freely around the map. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Territory")
	TObjectPtr<AScrubbyGhostTerritoryVolume> TerritoryVolume;

	/** Optional level waypoints (e.g., TargetPoints) for room-to-room patrolling. Falls back to random NavMesh if empty. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Patrol")
	TArray<TObjectPtr<AActor>> PatrolPoints;

	/** Optional actor tag to auto-discover room patrol markers in any map (e.g., "GhostPatrol"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Patrol")
	FName PatrolActorTag = NAME_None;

	/** If true, picks a random patrol waypoint each cycle instead of looping in array order. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Patrol")
	bool bRandomizePatrolOrder = true;

	/** If true, this ghost begins the level in the Disabled (hidden) state. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	bool bStartDisabled = false;

	/** If bStartDisabled is true and > 0, automatically triggers AppearGhost after this many seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|AI", meta = (ClampMin = "0.0"))
	float InitialAppearDelay = 0.0f;

	/** Minimum tool swing speed (cm/s) required to attempt StunGhost() on impact. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI", meta = (ClampMin = "50.0", ClampMax = "2000.0"))
	float GhostBonkMinStunSwingSpeed = 300.0f;

	/** Maximum horizontal knockback speed (cm/s) applied to the ghost when struck by a hard tool swing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI", meta = (ClampMin = "0.0", ClampMax = "1000.0"))
	float GhostBonkMaxKnockbackSpeed = 480.0f;

	/** Gentle upward hop speed (cm/s) applied to the ghost on a tool swing impact. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI", meta = (ClampMin = "0.0", ClampMax = "400.0"))
	float GhostBonkUpwardHopSpeed = 110.0f;

	/** Disables CharacterMovement physics interaction and ignores ECC_PhysicsBody on Ghost Capsule/Mesh so dropped tools and props never slingshot. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Collision")
	bool bIgnorePhysicsBodyProps = true;

	/** When true, only Mop Lv.3 (CanMopCounterSwing) can stun this ghost during its Counter Window. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun")
	bool bRequireMopLv3ForCounterStun = true;

	/** When true, Mop Lv.3 (or testing override) can stun this ghost in any active state, subject to BonkStunCooldownDuration (Counter Window bypasses cooldown). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun")
	bool bAllowNonCounterMopLv3Stun = true;

	/** Minimum seconds between knockback launches across all players (prevents juggling/corner bullying). Counter Window parries bypass this cooldown. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun", meta = (ClampMin = "0.0", ClampMax = "30.0"))
	float BonkKnockbackCooldownDuration = 1.5f;

	/** Seconds after a bonk knockback launch during which AI MoveTo requests pause so the knockback arc plays cleanly. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float BonkKnockbackStaggerDuration = 0.30f;

	/** When true, the ghost has poise during Attack::Hit frames and ignores non-parry knockback (hit feedback still plays). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun")
	bool bIgnoreKnockbackDuringAttackHit = true;

	/** Minimum seconds between non-counter bonk stuns to prevent infinite stunlock. Counter Window bonks bypass this cooldown. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun", meta = (ClampMin = "0.0", ClampMax = "30.0"))
	float BonkStunCooldownDuration = 2.5f;

	/** Stun duration multiplier applied when a base ghost is bonked inside its Counter Window. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun", meta = (ClampMin = "1.0", ClampMax = "5.0"))
	float CounterWindowStunDurationMultiplier = 1.5f;

	/** Optional debug/testing override allowing any swung tool to trigger Counter-Stun regardless of Mop Lv.3. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Stun")
	bool bAllowAnyToolStunForTesting = false;

	/** Replicated high-level ghost state. */
	UPROPERTY(ReplicatedUsing = OnRep_GhostState, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	EScrubbyGhostState CurrentGhostState = EScrubbyGhostState::Idle;

	/** Replicated Attack sub-phase. */
	UPROPERTY(ReplicatedUsing = OnRep_AttackPhase, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	EScrubbyGhostAttackPhase CurrentAttackPhase = EScrubbyGhostAttackPhase::None;

	/** Replicated current target actor (for AnimBP head look-at / client cues). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	TObjectPtr<AActor> CurrentTarget;

	// --- Blueprint Cosmetic Hooks ---

	/** Cosmetic Blueprint hook fired on server and clients when CurrentGhostState changes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|AI")
	void BP_OnGhostStateChanged(EScrubbyGhostState NewState, EScrubbyGhostState OldState);

	/** Cosmetic Blueprint hook fired on server and clients when Attack sub-phase changes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|AI")
	void BP_OnAttackPhaseChanged(EScrubbyGhostAttackPhase NewPhase);

	/** Cosmetic Blueprint hook fired on all machines for JumpScare (target checks IsLocallyControlled for full-screen scare). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|AI")
	void BP_OnJumpScare(AActor* TargetPlayer);

	/** Blueprint hook fired on the server right after an attack hit applies damage. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|AI")
	void BP_OnDealAttackHit(AActor* TargetPlayer, float DamageApplied);

	/** Cosmetic Blueprint hook fired on all machines when the ghost is stunned. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|AI")
	void BP_OnGhostStunned(float Duration);

	/** Cosmetic Blueprint hook fired on all machines when the ghost enters Disabled. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|AI")
	void BP_OnGhostDisabled(float Duration);

	/** Cosmetic Blueprint hook fired on all machines when gaze-freeze starts or ends. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|AI")
	void BP_OnGazeFreezeChanged(bool bIsFrozen);

	/** Cosmetic Blueprint hook fired on all machines when struck by a swung player tool/item. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|AI")
	void BP_OnHitByTool(FVector ImpactLocation, float SwingSpeed, bool bWasStunned);

	/** Cosmetic Blueprint hook fired on all machines with distinct Stunned / KnockedBack / PoiseBlocked outcome. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|AI")
	void BP_OnBonkImpact(FVector ImpactLocation, float SwingSpeed, EScrubbyGhostBonkResult BonkResult);

	UFUNCTION()
	void OnRep_GhostState();

	UFUNCTION()
	void OnRep_AttackPhase();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnJumpScare(AActor* TargetPlayer);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnGhostStunned(float Duration);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnGhostDisabled(float Duration);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnHitByTool(FVector_NetQuantize10 ImpactLocation, float SwingSpeed, bool bWasStunned);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnBonkImpact(FVector_NetQuantize10 ImpactLocation, float SwingSpeed, EScrubbyGhostBonkResult BonkResult);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	void ApplyGhostPhysicsPropCollisionRules();
	void ApplyDisabledStateVisuals(bool bDisabled);
	void ApplyMovementSpeedForState(EScrubbyGhostState InState);
	void HandleStunDurationFinished();

	EScrubbyGhostState CachedPreviousState = EScrubbyGhostState::Idle;
	bool bCachedGazeFreezeApplied = false;
	bool bIsFrozenByGaze = false;
	bool bIsDirectorDormantIdle = false;

	double AttackCooldownEndTime = 0.0;
	double StunEndTime = 0.0;
	double LastBonkStunTime = -1000.0;
	double LastBonkKnockbackTime = -1000.0;
	double KnockbackStaggerEndTime = 0.0;
	TMap<TWeakObjectPtr<AActor>, double> JumpScaredTargets;
	FTimerHandle DisableAutoAppearTimerHandle;
	FTimerHandle StunRecoveryTimerHandle;
};
