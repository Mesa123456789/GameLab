// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "Systems/AI/ScrubbyGhostTypes.h"
#include "TimerManager.h"
#include "ScrubbyGhostAIController.generated.h"

class AScrubbyGhostCharacter;
class UAIPerceptionComponent;
class UAISenseConfig_Hearing;
class UAISenseConfig_Sight;
class UStateTreeAIComponent;

/**
 * Server-only AI controller for ScrubbyBoo ghosts.
 * Supports both a built-in hybrid C++ default state loop (works out of the box)
 * and full UE 5.6 StateTree overrides when bUseStateTree is enabled.
 */
UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyGhostAIController : public AAIController
{
	GENERATED_BODY()

public:
	AScrubbyGhostAIController();

	/** Returns the possessed AScrubbyGhostCharacter (may be null if unpossessed). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	AScrubbyGhostCharacter* GetGhostCharacter() const;

	/** Returns the currently chased player target, if any. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	AActor* GetCurrentTarget() const { return CurrentTarget; }

	/** Assigns the current chase target on both controller and ghost character. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|AI")
	void SetCurrentTarget(AActor* InTarget);

	/** Clears the current chase target. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|AI")
	void ClearCurrentTarget();

	/** Returns true when a last known target/noise location is queued for investigation. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool HasLastKnownLocation() const { return bHasLastKnownLocation; }

	/** Returns true if the queued LastKnownLocation came from a loud sound/scream requiring ChaseSpeed. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool HasUrgentLastKnownLocation() const { return bLastKnownLocationIsUrgent; }

	/** Returns current valid target, or scans the sight cone to acquire a visible player immediately. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|AI")
	AActor* TryAcquireVisiblePlayerTarget();

	/** Returns the last known stimulus location. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	FVector GetLastKnownLocation() const { return LastKnownLocation; }

	/** Stores a world location for the ghost to inspect before returning to roaming. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|AI")
	void SetLastKnownLocation(const FVector& InLocation);

	/** Clears the queued investigation location. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|AI")
	void ClearLastKnownLocation();

	/** Queries the NavMesh for a random reachable point around the possessed ghost. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|AI")
	bool FindRandomRoamLocation(FVector& OutLocation) const;

	/** Selects the next room patrol waypoint if configured, falling back to a random NavMesh point. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|AI")
	bool SelectNextRoamDestination(FVector& OutLocation);

	/** Returns true if Actor passes the ghost's target filter (default: valid player-controlled Pawn). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool IsValidPlayerTarget(const AActor* Actor) const;

protected:
	/** Optional UE 5.6 StateTree brain (active when bUseStateTree is true). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	TObjectPtr<UStateTreeAIComponent> StateTreeAI;

	/** Server perception component (Sight + Hearing) configured from UGhostConfigDataAsset. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	TObjectPtr<UAIPerceptionComponent> AIPerception;

	/** Sight sense config instance. */
	UPROPERTY()
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	/** Hearing sense config instance. */
	UPROPERTY()
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	/** If true, StateTreeAI runs transitions instead of the built-in C++ default state loop. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	bool bUseStateTree = false;

	/** Update rate for the built-in C++ default state loop when bUseStateTree is false (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI", meta = (ClampMin = "0.05"))
	float LogicTickInterval = 0.1f;

	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	UFUNCTION()
	void HandleTargetPerceptionForgotten(AActor* Actor);

	UFUNCTION()
	void HandleGhostStateChanged(EScrubbyGhostState NewState, EScrubbyGhostState OldState);

	virtual void PreInitializeComponents() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ConfigurePerceptionFromGhost(const AScrubbyGhostCharacter* InGhost);
	void RefreshPatrolPointCache(const AScrubbyGhostCharacter* InGhost);
	AActor* FindVisiblePlayerTarget(const AScrubbyGhostCharacter* InGhost) const;
	void TickDefaultStateMachine();
	void TransitionDefaultState(AScrubbyGhostCharacter* InGhost, EScrubbyGhostState NewState);

	UPROPERTY()
	TObjectPtr<AActor> CurrentTarget;

	TArray<TWeakObjectPtr<AActor>> CachedPatrolPoints;
	int32 LastPatrolIndex = INDEX_NONE;

	FVector LastKnownLocation = FVector::ZeroVector;
	bool bHasLastKnownLocation = false;
	bool bLastKnownLocationIsUrgent = false;
	bool bTargetCurrentlyInSight = false;
	double TargetLostSightTime = -1.0;

	// Built-in default state loop timers & flags (used when bUseStateTree == false).
	FTimerHandle DefaultLogicTimerHandle;
	double LastLogicTickTime = 0.0;
	float StateElapsedSeconds = 0.0f;
	float CurrentIdleDuration = 2.0f;
	float MoveGoalElapsedSeconds = 0.0f;
	float StuckElapsedSeconds = 0.0f;
	FVector LastStuckCheckLocation = FVector::ZeroVector;
	bool bHasActiveMoveGoal = false;
	bool bWaitingAtInvestigateSpot = false;
	bool bAttackHitTriggeredThisCycle = false;
};
