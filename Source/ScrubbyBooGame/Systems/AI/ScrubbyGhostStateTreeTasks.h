// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "StateTreeConditionBase.h"
#include "StateTreeTaskBase.h"
#include "Systems/AI/ScrubbyGhostTypes.h"
#include "ScrubbyGhostStateTreeTasks.generated.h"

class AScrubbyGhostAIController;
class AScrubbyGhostCharacter;

// ============================================================================
// Conditions
// ============================================================================

USTRUCT()
struct FScrubbyGhostStateConditionInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostCharacter> Ghost;

	UPROPERTY(EditAnywhere, Category = "Condition")
	EScrubbyGhostState RequiredState = EScrubbyGhostState::Roaming;

	UPROPERTY(EditAnywhere, Category = "Condition")
	bool bInvert = false;
};

/** StateTree condition checking whether the ghost is in a specific EScrubbyGhostState. */
USTRUCT(meta = (DisplayName = "Ghost Is In State", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostStateCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostStateConditionInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

USTRUCT()
struct FScrubbyGhostControllerConditionInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostAIController> Controller;

	UPROPERTY(EditAnywhere, Category = "Condition")
	bool bInvert = false;
};

/** StateTree condition checking whether the ghost currently has a valid chase target. */
USTRUCT(meta = (DisplayName = "Ghost Has Chase Target", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostHasTargetCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostControllerConditionInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

/** StateTree condition checking whether a last known stimulus location is queued for investigation. */
USTRUCT(meta = (DisplayName = "Ghost Has Last Known Location", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostHasLastKnownLocationCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostControllerConditionInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

/** StateTree condition checking whether the ghost can JumpScare its current target (range + anti-spam). */
USTRUCT(meta = (DisplayName = "Ghost Can JumpScare Target", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostCanJumpScareCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostControllerConditionInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

/** StateTree condition checking whether the ghost is within AttackRange and AttackCooldown is ready. */
USTRUCT(meta = (DisplayName = "Ghost Can Attack Target", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostCanAttackCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostControllerConditionInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

USTRUCT()
struct FScrubbyGhostWatchedConditionInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostCharacter> Ghost;

	UPROPERTY(EditAnywhere, Category = "Condition")
	bool bInvert = false;
};

/** StateTree condition checking whether a player is currently watching this ghost via UGazeDetectionComponent. */
USTRUCT(meta = (DisplayName = "Ghost Is Watched By Player", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostIsWatchedCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostWatchedConditionInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

// ============================================================================
// Tasks
// ============================================================================

USTRUCT()
struct FScrubbyGhostSetStateInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostCharacter> Ghost;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EScrubbyGhostState NewState = EScrubbyGhostState::Roaming;
};

/** StateTree task that switches the ghost's replicated state on entry. */
USTRUCT(meta = (DisplayName = "Set Ghost State", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostSetStateTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostSetStateInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

USTRUCT()
struct FScrubbyGhostTimedStateInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostCharacter> Ghost;

	float ElapsedSeconds = 0.0f;
};

/** StateTree task that waits for AppearDuration before finishing with Succeeded. */
USTRUCT(meta = (DisplayName = "Wait Ghost Appear", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostWaitAppearTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostTimedStateInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

USTRUCT()
struct FScrubbyGhostFindRoamPointInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostAIController> Controller;

	UPROPERTY(EditAnywhere, Category = "Output")
	FVector OutLocation = FVector::ZeroVector;
};

/** StateTree task that picks a reachable NavMesh roam point around the ghost. */
USTRUCT(meta = (DisplayName = "Find Random Roam Point", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostFindRoamPointTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostFindRoamPointInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

USTRUCT()
struct FScrubbyGhostMoveTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostAIController> Controller;

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostCharacter> Ghost;

	/** If true, chases Controller->GetCurrentTarget(). If false, moves to LastKnownLocation or RoamDestination. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bChaseTarget = true;

	/** Optional world location override (used when bChaseTarget is false and not investigating). */
	UPROPERTY(EditAnywhere, Category = "Input")
	FVector Destination = FVector::ZeroVector;

	/** If true and bChaseTarget is false, moves to Controller->GetLastKnownLocation() and clears it on arrival. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bUseLastKnownLocation = false;

	float MoveElapsedSeconds = 0.0f;
	float StuckElapsedSeconds = 0.0f;
	float LostSightElapsedSeconds = 0.0f;
	FVector LastStuckCheckLocation = FVector::ZeroVector;
	bool bWasInSight = true;
};

/** StateTree task that moves the ghost toward its target or a NavMesh location, pausing cleanly if watched. */
USTRUCT(meta = (DisplayName = "Move To Target Or Location", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostMoveToTargetOrLocationTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostMoveTaskInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

USTRUCT()
struct FScrubbyGhostJumpScareInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostAIController> Controller;

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostCharacter> Ghost;

	float ElapsedSeconds = 0.0f;
};

/** StateTree task that executes JumpScare state, fires TryTriggerJumpScare, and holds for JumpScareDuration. */
USTRUCT(meta = (DisplayName = "Run Ghost JumpScare", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostJumpScareTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostJumpScareInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

USTRUCT()
struct FScrubbyGhostAttackInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostAIController> Controller;

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostCharacter> Ghost;

	float ElapsedSeconds = 0.0f;
	bool bHitApplied = false;
};

/** StateTree task running the 3-phase Attack sequence (Warning -> Hit -> Recovery) and starting cooldown. */
USTRUCT(meta = (DisplayName = "Run Ghost Attack Sequence", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostAttackTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostAttackInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};

USTRUCT()
struct FScrubbyGhostHoldPositionInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AScrubbyGhostAIController> Controller;
};

/** StateTree task that immediately stops AI pathfinding while in Disabled, Stunned, or Frozen states. */
USTRUCT(meta = (DisplayName = "Hold Ghost Position", Category = "ScrubbyBoo|AI"))
struct SCRUBBYBOOGAME_API FScrubbyGhostHoldPositionTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FScrubbyGhostHoldPositionInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting = EStateTreeNodeFormatting::Text) const override;
#endif
};
