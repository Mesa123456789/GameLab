// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/ScrubbyGhostStateTreeTasks.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "StateTreeExecutionContext.h"
#include "Systems/AI/ScrubbyGhostAIController.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"

// ============================================================================
// Conditions
// ============================================================================

bool FScrubbyGhostStateCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const bool bMatches = Data.Ghost && Data.Ghost->GetCurrentGhostState() == Data.RequiredState;
	return Data.bInvert ? !bMatches : bMatches;
}

#if WITH_EDITOR
FText FScrubbyGhostStateCondition::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Ghost Is In State</b>"));
}
#endif

bool FScrubbyGhostHasTargetCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const bool bHasTarget = Data.Controller && IsValid(Data.Controller->TryAcquireVisiblePlayerTarget());
	return Data.bInvert ? !bHasTarget : bHasTarget;
}

#if WITH_EDITOR
FText FScrubbyGhostHasTargetCondition::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Ghost Has Chase Target</b>"));
}
#endif

bool FScrubbyGhostHasLastKnownLocationCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const bool bHasLoc = Data.Controller && Data.Controller->HasLastKnownLocation();
	return Data.bInvert ? !bHasLoc : bHasLoc;
}

#if WITH_EDITOR
FText FScrubbyGhostHasLastKnownLocationCondition::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Ghost Has Last Known Location</b>"));
}
#endif

bool FScrubbyGhostCanJumpScareCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const AScrubbyGhostCharacter* Ghost = Data.Controller ? Data.Controller->GetGhostCharacter() : nullptr;
	AActor* Target = Data.Controller ? Data.Controller->GetCurrentTarget() : nullptr;

	bool bCanScare = false;
	if (Ghost && IsValid(Target) && Ghost->CanJumpScareTarget(Target))
	{
		const float DistSq = FVector::DistSquared(Ghost->GetActorLocation(), Target->GetActorLocation());
		bCanScare = DistSq <= FMath::Square(Ghost->GetJumpScareRange());
	}

	return Data.bInvert ? !bCanScare : bCanScare;
}

#if WITH_EDITOR
FText FScrubbyGhostCanJumpScareCondition::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Ghost Can JumpScare Target</b>"));
}
#endif

bool FScrubbyGhostCanAttackCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const AScrubbyGhostCharacter* Ghost = Data.Controller ? Data.Controller->GetGhostCharacter() : nullptr;
	const AActor* Target = Data.Controller ? Data.Controller->GetCurrentTarget() : nullptr;

	bool bCanAttack = false;
	if (Ghost && IsValid(Target) && Ghost->IsAttackCooldownReady())
	{
		const float DistSq = FVector::DistSquared(Ghost->GetActorLocation(), Target->GetActorLocation());
		bCanAttack = DistSq <= FMath::Square(Ghost->GetAttackRange());
	}

	return Data.bInvert ? !bCanAttack : bCanAttack;
}

#if WITH_EDITOR
FText FScrubbyGhostCanAttackCondition::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Ghost Can Attack Target</b>"));
}
#endif

bool FScrubbyGhostIsWatchedCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const bool bWatched = Data.Ghost && Data.Ghost->IsFrozenByGaze();
	return Data.bInvert ? !bWatched : bWatched;
}

#if WITH_EDITOR
FText FScrubbyGhostIsWatchedCondition::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Ghost Is Watched By Player</b>"));
}
#endif

// ============================================================================
// Tasks
// ============================================================================

EStateTreeRunStatus FScrubbyGhostSetStateTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& /*Transition*/) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.Ghost)
	{
		Data.Ghost->SetGhostState(Data.NewState);
		return EStateTreeRunStatus::Running;
	}
	return EStateTreeRunStatus::Failed;
}

#if WITH_EDITOR
FText FScrubbyGhostSetStateTask::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Set Ghost State</b>"));
}
#endif

EStateTreeRunStatus FScrubbyGhostWaitAppearTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& /*Transition*/) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedSeconds = 0.0f;
	if (!Data.Ghost)
	{
		return EStateTreeRunStatus::Failed;
	}

	Data.Ghost->SetGhostState(EScrubbyGhostState::Appear);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FScrubbyGhostWaitAppearTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Ghost)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Data.Ghost->ShouldFreezeCurrentState())
	{
		return EStateTreeRunStatus::Running;
	}

	Data.ElapsedSeconds += DeltaTime;
	if (Data.ElapsedSeconds >= Data.Ghost->GetAppearDuration())
	{
		return EStateTreeRunStatus::Succeeded;
	}

	return EStateTreeRunStatus::Running;
}

#if WITH_EDITOR
FText FScrubbyGhostWaitAppearTask::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Wait Ghost Appear</b>"));
}
#endif

EStateTreeRunStatus FScrubbyGhostFindRoamPointTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& /*Transition*/) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Controller)
	{
		return EStateTreeRunStatus::Failed;
	}

	return Data.Controller->SelectNextRoamDestination(Data.OutLocation)
		? EStateTreeRunStatus::Running
		: EStateTreeRunStatus::Failed;
}

#if WITH_EDITOR
FText FScrubbyGhostFindRoamPointTask::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Find Random Roam Point</b>"));
}
#endif

EStateTreeRunStatus FScrubbyGhostMoveToTargetOrLocationTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& /*Transition*/) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Controller || !Data.Ghost)
	{
		return EStateTreeRunStatus::Failed;
	}

	Data.MoveElapsedSeconds = 0.0f;
	Data.StuckElapsedSeconds = 0.0f;
	Data.LostSightElapsedSeconds = 0.0f;
	Data.LastStuckCheckLocation = Data.Ghost->GetActorLocation();
	Data.bWasInSight = true;

	Data.Ghost->SetGhostState(Data.bChaseTarget ? EScrubbyGhostState::Chasing : EScrubbyGhostState::Roaming);

	if (!Data.bChaseTarget && Data.bUseLastKnownLocation)
	{
		if (!Data.Controller->HasLastKnownLocation())
		{
			return EStateTreeRunStatus::Failed;
		}
		if (UCharacterMovementComponent* MoveComp = Data.Ghost->GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = Data.Controller->HasUrgentLastKnownLocation()
				? Data.Ghost->GetChaseSpeed()
				: Data.Ghost->GetInvestigateSpeed();
		}
		const EPathFollowingRequestResult::Type MoveReq =
			Data.Controller->MoveToLocation(Data.Controller->GetLastKnownLocation(), Data.Ghost->GetAcceptanceRadius());
		if (MoveReq == EPathFollowingRequestResult::Failed || MoveReq == EPathFollowingRequestResult::AlreadyAtGoal)
		{
			Data.Controller->ClearLastKnownLocation();
			return (MoveReq == EPathFollowingRequestResult::AlreadyAtGoal) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
		}
		return EStateTreeRunStatus::Running;
	}

	if (Data.bChaseTarget)
	{
		AActor* Target = Data.Controller->GetCurrentTarget();
		if (!IsValid(Target) || !Data.Controller->IsValidPlayerTarget(Target))
		{
			Data.Controller->ClearCurrentTarget();
			return EStateTreeRunStatus::Failed;
		}
		Data.Controller->SetFocus(Target);
		const float DistToTarget = FVector::Dist(Data.Ghost->GetActorLocation(), Target->GetActorLocation());
		if (!Data.Ghost->IsAttackCooldownReady() && !Data.Ghost->CanJumpScareTarget(Target))
		{
			const float StalkDist = Data.Ghost->GetCooldownStalkDistance();
			if (StalkDist > 0.0f)
			{
				if (DistToTarget <= StalkDist)
				{
					Data.Controller->StopMovement();
				}
				else
				{
					Data.Controller->MoveToActor(Target, StalkDist);
				}
				return EStateTreeRunStatus::Running;
			}
		}
		Data.Controller->MoveToActor(Target, Data.Ghost->GetAcceptanceRadius());
		return EStateTreeRunStatus::Running;
	}

	const EPathFollowingRequestResult::Type MoveReq =
		Data.Controller->MoveToLocation(Data.Destination, Data.Ghost->GetAcceptanceRadius());
	if (MoveReq == EPathFollowingRequestResult::Failed)
	{
		return EStateTreeRunStatus::Failed;
	}
	if (MoveReq == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		return EStateTreeRunStatus::Succeeded;
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FScrubbyGhostMoveToTargetOrLocationTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Controller || !Data.Ghost)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Data.Ghost->ShouldFreezeCurrentState())
	{
		Data.Controller->StopMovement();
		Data.Controller->ClearFocus(EAIFocusPriority::Gameplay);
		return EStateTreeRunStatus::Running;
	}

	Data.MoveElapsedSeconds += DeltaTime;

	if (Data.bChaseTarget)
	{
		AActor* Target = Data.Controller->GetCurrentTarget();
		if (!IsValid(Target) || !Data.Controller->IsValidPlayerTarget(Target))
		{
			Data.Controller->ClearCurrentTarget();
			Data.Controller->ClearFocus(EAIFocusPriority::Gameplay);
			return EStateTreeRunStatus::Failed;
		}

		const float MaxChase = Data.Ghost->GetMaxChaseDuration();
		if (MaxChase > 0.0f && Data.MoveElapsedSeconds >= MaxChase)
		{
			Data.Controller->ClearCurrentTarget();
			Data.Controller->ClearLastKnownLocation();
			Data.Controller->ClearFocus(EAIFocusPriority::Gameplay);
			if (UAIPerceptionComponent* Perception = Data.Controller->GetPerceptionComponent())
			{
				Perception->ForgetAll();
			}
			return EStateTreeRunStatus::Failed;
		}

		const float DistToTarget = FVector::Dist(Data.Ghost->GetActorLocation(), Target->GetActorLocation());
		const bool bHasDirectLOS = (DistToTarget <= Data.Ghost->GetLoseSightRadius()) &&
			Data.Controller->LineOfSightTo(Target, Data.Ghost->GetPawnViewLocation(), true);

		if (bHasDirectLOS)
		{
			Data.LostSightElapsedSeconds = 0.0f;
			Data.bWasInSight = true;
			Data.Controller->SetLastKnownLocation(Target->GetActorLocation());
			Data.Controller->SetFocus(Target);

			if (!Data.Ghost->IsAttackCooldownReady() && !Data.Ghost->CanJumpScareTarget(Target))
			{
				const float StalkDist = Data.Ghost->GetCooldownStalkDistance();
				if (StalkDist > 0.0f)
				{
					if (DistToTarget <= StalkDist)
					{
						Data.Controller->StopMovement();
					}
					else if (Data.Controller->GetMoveStatus() != EPathFollowingStatus::Moving)
					{
						Data.Controller->MoveToActor(Target, StalkDist);
					}
					return EStateTreeRunStatus::Running;
				}
			}

			if (Data.Controller->GetMoveStatus() != EPathFollowingStatus::Moving)
			{
				Data.Controller->MoveToActor(Target, Data.Ghost->GetAcceptanceRadius());
			}
			return EStateTreeRunStatus::Running;
		}

		if (Data.bWasInSight)
		{
			Data.bWasInSight = false;
			Data.LostSightElapsedSeconds = 0.0f;
			Data.Controller->ClearFocus(EAIFocusPriority::Gameplay);
			Data.Controller->MoveToLocation(Data.Controller->GetLastKnownLocation(), Data.Ghost->GetAcceptanceRadius());
		}

		Data.LostSightElapsedSeconds += DeltaTime;
		if (Data.LostSightElapsedSeconds >= Data.Ghost->GetLoseSightGraceDuration() ||
			Data.Controller->GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			Data.Controller->ClearCurrentTarget();
			Data.Controller->ClearFocus(EAIFocusPriority::Gameplay);
			return EStateTreeRunStatus::Failed;
		}
		return EStateTreeRunStatus::Running;
	}

	if (Data.Controller->GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		if (Data.bUseLastKnownLocation)
		{
			Data.Controller->ClearLastKnownLocation();
		}
		return EStateTreeRunStatus::Succeeded;
	}

	if (FVector::DistSquared(Data.Ghost->GetActorLocation(), Data.LastStuckCheckLocation) < FMath::Square(25.0f))
	{
		Data.StuckElapsedSeconds += DeltaTime;
	}
	else
	{
		Data.StuckElapsedSeconds = 0.0f;
		Data.LastStuckCheckLocation = Data.Ghost->GetActorLocation();
	}

	if (Data.MoveElapsedSeconds >= Data.Ghost->GetMaxRoamMoveDuration() || Data.StuckElapsedSeconds >= 2.0f)
	{
		Data.Controller->StopMovement();
		if (Data.bUseLastKnownLocation)
		{
			Data.Controller->ClearLastKnownLocation();
		}
		return EStateTreeRunStatus::Succeeded;
	}

	return EStateTreeRunStatus::Running;
}

void FScrubbyGhostMoveToTargetOrLocationTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& /*Transition*/) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.Controller)
	{
		Data.Controller->StopMovement();
		if (Data.bChaseTarget)
		{
			Data.Controller->ClearFocus(EAIFocusPriority::Gameplay);
		}
	}
}

#if WITH_EDITOR
FText FScrubbyGhostMoveToTargetOrLocationTask::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Move To Target Or Location</b>"));
}
#endif

EStateTreeRunStatus FScrubbyGhostJumpScareTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& /*Transition*/) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedSeconds = 0.0f;
	if (!Data.Controller || !Data.Ghost)
	{
		return EStateTreeRunStatus::Failed;
	}

	AActor* Target = Data.Controller->GetCurrentTarget();
	Data.Controller->StopMovement();
	if (IsValid(Target))
	{
		Data.Controller->SetFocus(Target);
	}

	Data.Ghost->SetGhostState(EScrubbyGhostState::JumpScare);
	Data.Ghost->TryTriggerJumpScare(Target);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FScrubbyGhostJumpScareTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Ghost)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Data.Ghost->ShouldFreezeCurrentState())
	{
		return EStateTreeRunStatus::Running;
	}

	Data.ElapsedSeconds += DeltaTime;
	if (Data.ElapsedSeconds >= Data.Ghost->GetJumpScareDuration())
	{
		return EStateTreeRunStatus::Succeeded;
	}
	return EStateTreeRunStatus::Running;
}

void FScrubbyGhostJumpScareTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& /*Transition*/) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.Controller)
	{
		Data.Controller->ClearFocus(EAIFocusPriority::Gameplay);
	}
}

#if WITH_EDITOR
FText FScrubbyGhostJumpScareTask::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Run Ghost JumpScare</b>"));
}
#endif

EStateTreeRunStatus FScrubbyGhostAttackTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& /*Transition*/) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.ElapsedSeconds = 0.0f;
	Data.bHitApplied = false;

	if (!Data.Controller || !Data.Ghost)
	{
		return EStateTreeRunStatus::Failed;
	}

	Data.Controller->StopMovement();
	if (AActor* Target = Data.Controller->GetCurrentTarget())
	{
		Data.Controller->SetFocus(Target);
	}

	Data.Ghost->SetGhostState(EScrubbyGhostState::Attack);
	Data.Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Warning);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FScrubbyGhostAttackTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Controller || !Data.Ghost)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Data.Ghost->ShouldFreezeCurrentState())
	{
		return EStateTreeRunStatus::Running;
	}

	Data.ElapsedSeconds += DeltaTime;
	const float WarningEnd = Data.Ghost->GetAttackWarningDuration();
	const float HitEnd = WarningEnd + Data.Ghost->GetAttackHitDuration();
	const float RecoveryEnd = HitEnd + Data.Ghost->GetAttackRecoveryDuration();

	if (Data.ElapsedSeconds < WarningEnd)
	{
		Data.Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Warning);
	}
	else if (Data.ElapsedSeconds < HitEnd)
	{
		Data.Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Hit);
		if (!Data.bHitApplied)
		{
			Data.bHitApplied = true;
			Data.Ghost->ApplyAttackHitToTarget(Data.Controller->GetCurrentTarget());
		}
	}
	else if (Data.ElapsedSeconds < RecoveryEnd)
	{
		Data.Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Recovery);
	}
	else
	{
		return EStateTreeRunStatus::Succeeded;
	}

	return EStateTreeRunStatus::Running;
}

void FScrubbyGhostAttackTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& /*Transition*/) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.Ghost)
	{
		Data.Ghost->StartAttackCooldown();
		Data.Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::None);
	}
	if (Data.Controller)
	{
		Data.Controller->ClearFocus(EAIFocusPriority::Gameplay);
	}
}

#if WITH_EDITOR
FText FScrubbyGhostAttackTask::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Run Ghost Attack Sequence</b>"));
}
#endif

EStateTreeRunStatus FScrubbyGhostHoldPositionTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& /*Transition*/) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.Controller)
	{
		Data.Controller->StopMovement();
		Data.Controller->ClearFocus(EAIFocusPriority::Gameplay);
		return EStateTreeRunStatus::Running;
	}
	return EStateTreeRunStatus::Failed;
}

#if WITH_EDITOR
FText FScrubbyGhostHoldPositionTask::GetDescription(const FGuid& ID, FStateTreeDataView InstanceDataView, const IStateTreeBindingLookup& BindingLookup, EStateTreeNodeFormatting Formatting) const
{
	return FText::FromString(TEXT("<b>Hold Ghost Position</b>"));
}
#endif
