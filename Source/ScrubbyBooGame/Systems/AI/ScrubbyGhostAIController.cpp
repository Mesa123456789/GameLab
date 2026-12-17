// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/ScrubbyGhostAIController.h"

#include "Components/StateTreeAIComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "ScrubbyBooGame.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"

AScrubbyGhostAIController::AScrubbyGhostAIController()
{
	// Required so AAIController::Tick runs UpdateControlRotation() for SetFocus() smooth rotation.
	PrimaryActorTick.bCanEverTick = true;

	StateTreeAI = CreateDefaultSubobject<UStateTreeAIComponent>(TEXT("StateTreeAI"));
	StateTreeAI->SetStartLogicAutomatically(false);

	AIPerception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("AIPerception"));
	SetPerceptionComponent(*AIPerception);
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));

	if (SightConfig)
	{
		SightConfig->SightRadius = 1600.0f;
		SightConfig->LoseSightRadius = 2000.0f;
		SightConfig->PeripheralVisionAngleDegrees = 75.0f;
		SightConfig->AutoSuccessRangeFromLastSeenLocation = 350.0f;
		SightConfig->SetMaxAge(0.0f);
		SightConfig->DetectionByAffiliation.bDetectEnemies = true;
		SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
		SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
		AIPerception->ConfigureSense(*SightConfig);
	}

	if (HearingConfig)
	{
		HearingConfig->HearingRange = 1400.0f;
		HearingConfig->SetMaxAge(5.0f);
		HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
		HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;
		HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
		AIPerception->ConfigureSense(*HearingConfig);
	}

	AIPerception->SetDominantSense(UAISense_Sight::StaticClass());
}

void AScrubbyGhostAIController::PreInitializeComponents()
{
	if (!bUseStateTree && StateTreeAI)
	{
		StateTreeAI->bWantsInitializeComponent = false;
		StateTreeAI->bAutoActivate = false;
	}

	Super::PreInitializeComponents();
}

void AScrubbyGhostAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (!HasAuthority())
	{
		return;
	}

	if (AIPerception)
	{
		AIPerception->OnTargetPerceptionUpdated.RemoveAll(this);
		AIPerception->OnTargetPerceptionForgotten.RemoveAll(this);
		AIPerception->OnTargetPerceptionUpdated.AddDynamic(this, &AScrubbyGhostAIController::HandleTargetPerceptionUpdated);
		AIPerception->OnTargetPerceptionForgotten.AddDynamic(this, &AScrubbyGhostAIController::HandleTargetPerceptionForgotten);
	}

	AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(InPawn);
	if (Ghost)
	{
		ConfigurePerceptionFromGhost(Ghost);
		RefreshPatrolPointCache(Ghost);
		Ghost->OnGhostStateChanged.RemoveAll(this);
		Ghost->OnGhostStateChanged.AddDynamic(this, &AScrubbyGhostAIController::HandleGhostStateChanged);
	}

	if (bUseStateTree && StateTreeAI && (!Ghost || !Ghost->HasCustomBehaviorController()))
	{
		StateTreeAI->StartLogic();
	}
	else if (UWorld* World = GetWorld())
	{
		LastLogicTickTime = World->GetTimeSeconds();
		StateElapsedSeconds = 0.0f;
		CurrentIdleDuration = Ghost ? FMath::FRandRange(Ghost->GetIdleMinDuration(), Ghost->GetIdleMaxDuration()) : 2.0f;

		World->GetTimerManager().SetTimer(
			DefaultLogicTimerHandle,
			this,
			&AScrubbyGhostAIController::TickDefaultStateMachine,
			LogicTickInterval,
			true);
	}
}

void AScrubbyGhostAIController::OnUnPossess()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DefaultLogicTimerHandle);
	}

	if (StateTreeAI)
	{
		StateTreeAI->StopLogic(TEXT("UnPossessed"));
	}

	if (AScrubbyGhostCharacter* Ghost = GetGhostCharacter())
	{
		Ghost->OnGhostStateChanged.RemoveAll(this);
	}

	if (AIPerception)
	{
		AIPerception->OnTargetPerceptionUpdated.RemoveAll(this);
		AIPerception->OnTargetPerceptionForgotten.RemoveAll(this);
	}

	Super::OnUnPossess();
}

void AScrubbyGhostAIController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DefaultLogicTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

AScrubbyGhostCharacter* AScrubbyGhostAIController::GetGhostCharacter() const
{
	return Cast<AScrubbyGhostCharacter>(GetPawn());
}

void AScrubbyGhostAIController::SetCurrentTarget(AActor* InTarget)
{
	CurrentTarget = InTarget;
	if (AScrubbyGhostCharacter* Ghost = GetGhostCharacter())
	{
		Ghost->SetCurrentTarget(InTarget);
	}
}

void AScrubbyGhostAIController::ClearCurrentTarget()
{
	bTargetCurrentlyInSight = false;
	TargetLostSightTime = -1.0;
	SetCurrentTarget(nullptr);
}

void AScrubbyGhostAIController::SetLastKnownLocation(const FVector& InLocation)
{
	LastKnownLocation = InLocation;
	bHasLastKnownLocation = true;
}

void AScrubbyGhostAIController::ClearLastKnownLocation()
{
	LastKnownLocation = FVector::ZeroVector;
	bHasLastKnownLocation = false;
	bLastKnownLocationIsUrgent = false;
}

bool AScrubbyGhostAIController::FindRandomRoamLocation(FVector& OutLocation) const
{
	const AScrubbyGhostCharacter* Ghost = GetGhostCharacter();
	UWorld* World = GetWorld();
	if (!Ghost || !World)
	{
		return false;
	}

	if (Ghost->HasTerritoryBound())
	{
		return Ghost->GetRandomPointInTerritory(OutLocation);
	}

	const UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World);
	if (!NavSys)
	{
		return false;
	}

	FNavLocation Result;
	if (NavSys->GetRandomReachablePointInRadius(Ghost->GetActorLocation(), Ghost->GetRoamRadius(), Result))
	{
		OutLocation = Result.Location;
		return true;
	}

	return false;
}

void AScrubbyGhostAIController::RefreshPatrolPointCache(const AScrubbyGhostCharacter* InGhost)
{
	CachedPatrolPoints.Reset();
	LastPatrolIndex = INDEX_NONE;

	if (!InGhost)
	{
		return;
	}

	for (AActor* ExplicitPoint : InGhost->GetPatrolPoints())
	{
		if (IsValid(ExplicitPoint))
		{
			CachedPatrolPoints.AddUnique(ExplicitPoint);
		}
	}

	const FName TagToFind = InGhost->GetPatrolActorTag();
	if (TagToFind != NAME_None && GetWorld())
	{
		TArray<AActor*> TaggedActors;
		UGameplayStatics::GetAllActorsWithTag(GetWorld(), TagToFind, TaggedActors);
		for (AActor* TaggedActor : TaggedActors)
		{
			if (IsValid(TaggedActor))
			{
				CachedPatrolPoints.AddUnique(TaggedActor);
			}
		}
	}
}

bool AScrubbyGhostAIController::SelectNextRoamDestination(FVector& OutLocation)
{
	const AScrubbyGhostCharacter* Ghost = GetGhostCharacter();
	if (Ghost)
	{
		CachedPatrolPoints.RemoveAll([](const TWeakObjectPtr<AActor>& Entry)
		{
			return !Entry.IsValid();
		});

		const int32 NumWaypoints = CachedPatrolPoints.Num();
		if (NumWaypoints > 0)
		{
			int32 ChosenIndex = 0;
			if (Ghost->ShouldRandomizePatrolOrder())
			{
				if (NumWaypoints == 1)
				{
					ChosenIndex = 0;
				}
				else
				{
					do
					{
						ChosenIndex = FMath::RandRange(0, NumWaypoints - 1);
					} while (ChosenIndex == LastPatrolIndex);
				}
			}
			else
			{
				ChosenIndex = (LastPatrolIndex + 1) % NumWaypoints;
			}

			LastPatrolIndex = ChosenIndex;
			if (const AActor* Waypoint = CachedPatrolPoints[ChosenIndex].Get())
			{
				FVector WaypointLoc = Waypoint->GetActorLocation();
				if (UWorld* World = GetWorld())
				{
					if (const UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World))
					{
						FNavLocation Projected;
						if (NavSys->ProjectPointToNavigation(WaypointLoc, Projected, FVector(200.0, 200.0, 500.0)))
						{
							WaypointLoc = Projected.Location;
						}
					}
				}
				OutLocation = Ghost->HasTerritoryBound() ? Ghost->ClampPointToTerritory(WaypointLoc) : WaypointLoc;
				return true;
			}
		}
	}

	return FindRandomRoamLocation(OutLocation);
}

bool AScrubbyGhostAIController::IsValidPlayerTarget(const AActor* Actor) const
{
	if (!IsValid(Actor))
	{
		return false;
	}

	if (const AScrubbyGhostCharacter* Ghost = GetGhostCharacter())
	{
		return Ghost->BP_CanTargetActor(Actor);
	}

	const APawn* TargetPawn = Cast<APawn>(Actor);
	return IsValid(TargetPawn) && TargetPawn->IsPlayerControlled();
}

AActor* AScrubbyGhostAIController::FindVisiblePlayerTarget(const AScrubbyGhostCharacter* InGhost) const
{
	const UWorld* World = GetWorld();
	if (!InGhost || !World)
	{
		return nullptr;
	}

	const FVector GhostLoc = InGhost->GetActorLocation();
	const FVector GhostViewLoc = InGhost->GetPawnViewLocation();
	const FVector GhostForward = InGhost->GetActorForwardVector();
	const float SightRadiusSq = FMath::Square(InGhost->GetSightRadius());
	const float CloseRadiusSq = FMath::Square(InGhost->GetCloseAwarenessRadius());
	const float MinDot = FMath::Cos(FMath::DegreesToRadians(InGhost->GetSightFOVDegrees()));

	AActor* BestTarget = nullptr;
	float BestDistSq = SightRadiusSq;

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* CandidatePawn = PC ? PC->GetPawn() : nullptr;
		if (!IsValidPlayerTarget(CandidatePawn))
		{
			continue;
		}

		const FVector CandidateLoc = CandidatePawn->GetActorLocation();
		const float DistSq = FVector::DistSquared(GhostLoc, CandidateLoc);
		if (DistSq > BestDistSq)
		{
			continue;
		}

		if (DistSq > CloseRadiusSq)
		{
			const FVector ToCandidateDir = (CandidateLoc - GhostLoc).GetSafeNormal();
			if (FVector::DotProduct(GhostForward, ToCandidateDir) < MinDot)
			{
				continue;
			}
		}

		if (LineOfSightTo(CandidatePawn, GhostViewLoc, true))
		{
			BestDistSq = DistSq;
			BestTarget = CandidatePawn;
		}
	}

	return BestTarget;
}

AActor* AScrubbyGhostAIController::TryAcquireVisiblePlayerTarget()
{
	if (IsValid(CurrentTarget) && IsValidPlayerTarget(CurrentTarget))
	{
		return CurrentTarget;
	}

	const AScrubbyGhostCharacter* Ghost = GetGhostCharacter();
	if (!Ghost)
	{
		return nullptr;
	}

	const EScrubbyGhostState CurState = Ghost->GetCurrentGhostState();
	if (CurState == EScrubbyGhostState::Disabled ||
		CurState == EScrubbyGhostState::Appear ||
		CurState == EScrubbyGhostState::Stunned)
	{
		return nullptr;
	}

	if (AActor* Spotted = FindVisiblePlayerTarget(Ghost))
	{
		SetCurrentTarget(Spotted);
		bTargetCurrentlyInSight = true;
		TargetLostSightTime = -1.0;
		bLastKnownLocationIsUrgent = false;
		SetLastKnownLocation(Spotted->GetActorLocation());
		return Spotted;
	}

	return nullptr;
}

void AScrubbyGhostAIController::ConfigurePerceptionFromGhost(const AScrubbyGhostCharacter* InGhost)
{
	if (!AIPerception || !InGhost)
	{
		return;
	}

	if (SightConfig)
	{
		SightConfig->SightRadius = InGhost->GetSightRadius();
		SightConfig->LoseSightRadius = InGhost->GetLoseSightRadius();
		SightConfig->PeripheralVisionAngleDegrees = InGhost->GetSightFOVDegrees();
		SightConfig->AutoSuccessRangeFromLastSeenLocation = InGhost->GetCloseAwarenessRadius();
		SightConfig->SetMaxAge(0.0f);
		AIPerception->ConfigureSense(*SightConfig);
	}

	if (HearingConfig)
	{
		HearingConfig->HearingRange = InGhost->GetHearingRange();
		AIPerception->ConfigureSense(*HearingConfig);
	}

	AIPerception->RequestStimuliListenerUpdate();
}

void AScrubbyGhostAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	AScrubbyGhostCharacter* Ghost = GetGhostCharacter();
	if (!Ghost || Ghost->GetCurrentGhostState() == EScrubbyGhostState::Disabled || Ghost->IsDirectorDormantIdle() || Actor == Ghost)
	{
		return;
	}

	const FAISenseID SightId = UAISense::GetSenseID<UAISense_Sight>();
	const FAISenseID HearingId = UAISense::GetSenseID<UAISense_Hearing>();

	if (Stimulus.Type == SightId)
	{
		if (!IsValidPlayerTarget(Actor))
		{
			return;
		}
		if (Stimulus.WasSuccessfullySensed())
		{
			const bool bShouldAdopt = !IsValid(CurrentTarget) || !bTargetCurrentlyInSight || CurrentTarget == Actor;
			bool bCloserPriority = false;
			if (!bShouldAdopt)
			{
				const float NewDistSq = FVector::DistSquared(Ghost->GetActorLocation(), Actor->GetActorLocation());
				const float CurDistSq = FVector::DistSquared(Ghost->GetActorLocation(), CurrentTarget->GetActorLocation());
				bCloserPriority = NewDistSq < (CurDistSq * FMath::Square(Ghost->GetTargetSwitchDistanceRatio()));
			}

			if (bShouldAdopt || bCloserPriority)
			{
				SetCurrentTarget(Actor);
				bTargetCurrentlyInSight = true;
				TargetLostSightTime = -1.0;
				bLastKnownLocationIsUrgent = false;
				SetLastKnownLocation(Actor->GetActorLocation());

				if (!bUseStateTree && !Ghost->HasCustomBehaviorController())
				{
					const EScrubbyGhostState CurState = Ghost->GetCurrentGhostState();
					if (CurState == EScrubbyGhostState::Idle || CurState == EScrubbyGhostState::Roaming)
					{
						StopMovement();
						SetFocus(Actor);
						TransitionDefaultState(Ghost, EScrubbyGhostState::Chasing);
						if (Ghost->HasTerritoryBound() && !Ghost->IsPointInsideTerritory(Actor->GetActorLocation()))
						{
							MoveToLocation(Ghost->ClampPointToTerritory(Actor->GetActorLocation()), Ghost->GetAcceptanceRadius());
						}
						else
						{
							MoveToActor(Actor, Ghost->GetAcceptanceRadius());
						}
						bHasActiveMoveGoal = true;
					}
				}
			}
		}
		else if (CurrentTarget == Actor)
		{
			bTargetCurrentlyInSight = false;
			TargetLostSightTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
			SetLastKnownLocation(IsValid(Actor) ? Actor->GetActorLocation() : Stimulus.StimulusLocation);
			ClearFocus(EAIFocusPriority::Gameplay);
		}
	}
	else if (Stimulus.Type == HearingId && Stimulus.WasSuccessfullySensed())
	{
		if (Stimulus.Strength < Ghost->GetMinHearingLoudness())
		{
			return;
		}

		bLastKnownLocationIsUrgent = bLastKnownLocationIsUrgent || (Stimulus.Strength >= Ghost->GetLoudNoiseSprintThreshold());
		SetLastKnownLocation(Stimulus.StimulusLocation);
		if (!bTargetCurrentlyInSight)
		{
			bHasActiveMoveGoal = false;
			bWaitingAtInvestigateSpot = false;
			MoveGoalElapsedSeconds = 0.0f;
			StuckElapsedSeconds = 0.0f;
		}
	}
}

void AScrubbyGhostAIController::HandleTargetPerceptionForgotten(AActor* Actor)
{
	if (CurrentTarget == Actor && !bTargetCurrentlyInSight)
	{
		if (IsValid(Actor))
		{
			SetLastKnownLocation(Actor->GetActorLocation());
		}
		ClearCurrentTarget();
	}
}

void AScrubbyGhostAIController::HandleGhostStateChanged(EScrubbyGhostState NewState, EScrubbyGhostState /*OldState*/)
{
	StateElapsedSeconds = 0.0f;
	MoveGoalElapsedSeconds = 0.0f;
	StuckElapsedSeconds = 0.0f;
	bHasActiveMoveGoal = false;
	bWaitingAtInvestigateSpot = false;
	bAttackHitTriggeredThisCycle = false;

	if (NewState == EScrubbyGhostState::Disabled)
	{
		StopMovement();
		ClearFocus(EAIFocusPriority::Gameplay);
		ClearCurrentTarget();
		ClearLastKnownLocation();
		if (AIPerception)
		{
			AIPerception->ForgetAll();
		}
	}
	else if (NewState == EScrubbyGhostState::Stunned)
	{
		StopMovement();
		ClearFocus(EAIFocusPriority::Gameplay);
	}
}

void AScrubbyGhostAIController::TransitionDefaultState(AScrubbyGhostCharacter* InGhost, EScrubbyGhostState NewState)
{
	if (!InGhost)
	{
		return;
	}

	StateElapsedSeconds = 0.0f;
	MoveGoalElapsedSeconds = 0.0f;
	StuckElapsedSeconds = 0.0f;
	LastStuckCheckLocation = InGhost->GetActorLocation();
	bHasActiveMoveGoal = false;
	bWaitingAtInvestigateSpot = false;
	bAttackHitTriggeredThisCycle = false;
	InGhost->SetGhostState(NewState);
}

void AScrubbyGhostAIController::TickDefaultStateMachine()
{
	AScrubbyGhostCharacter* Ghost = GetGhostCharacter();
	const UWorld* World = GetWorld();
	if (!HasAuthority() || !Ghost || !World)
	{
		return;
	}

	if (Ghost->HasCustomBehaviorController())
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	const float DeltaSeconds = static_cast<float>(FMath::Max(0.0, Now - LastLogicTickTime));
	LastLogicTickTime = Now;

	if (Ghost->ShouldFreezeCurrentState() || Ghost->IsDirectorDormantIdle())
	{
		StopMovement();
		ClearFocus(EAIFocusPriority::Gameplay);
		bHasActiveMoveGoal = false;
		return;
	}

	if (Ghost->IsInKnockbackStagger())
	{
		bHasActiveMoveGoal = false;
		return;
	}

	StateElapsedSeconds += DeltaSeconds;
	const EScrubbyGhostState State = Ghost->GetCurrentGhostState();

	switch (State)
	{
	case EScrubbyGhostState::Disabled:
		return;

	case EScrubbyGhostState::Appear:
		if (StateElapsedSeconds >= Ghost->GetAppearDuration())
		{
			CurrentIdleDuration = FMath::FRandRange(Ghost->GetIdleMinDuration(), Ghost->GetIdleMaxDuration());
			TransitionDefaultState(Ghost, EScrubbyGhostState::Idle);
		}
		return;

	case EScrubbyGhostState::Stunned:
		if (Now >= Ghost->GetStunEndTime())
		{
			TransitionDefaultState(Ghost, IsValid(CurrentTarget) ? EScrubbyGhostState::Chasing : EScrubbyGhostState::Roaming);
		}
		return;

	case EScrubbyGhostState::Idle:
	{
		if (!IsValid(CurrentTarget) || !IsValidPlayerTarget(CurrentTarget))
		{
			if (AActor* Spotted = FindVisiblePlayerTarget(Ghost))
			{
				SetCurrentTarget(Spotted);
				bTargetCurrentlyInSight = true;
				TargetLostSightTime = -1.0;
				bLastKnownLocationIsUrgent = false;
				SetLastKnownLocation(Spotted->GetActorLocation());
			}
		}
		if (IsValid(CurrentTarget) && IsValidPlayerTarget(CurrentTarget))
		{
			StopMovement();
			SetFocus(CurrentTarget);
			TransitionDefaultState(Ghost, EScrubbyGhostState::Chasing);
			return;
		}
		if (bHasLastKnownLocation || StateElapsedSeconds >= CurrentIdleDuration)
		{
			TransitionDefaultState(Ghost, EScrubbyGhostState::Roaming);
		}
		return;
	}

	case EScrubbyGhostState::Roaming:
	{
		if (!IsValid(CurrentTarget) || !IsValidPlayerTarget(CurrentTarget))
		{
			if (AActor* Spotted = FindVisiblePlayerTarget(Ghost))
			{
				SetCurrentTarget(Spotted);
				bTargetCurrentlyInSight = true;
				TargetLostSightTime = -1.0;
				bLastKnownLocationIsUrgent = false;
				SetLastKnownLocation(Spotted->GetActorLocation());
			}
		}
		if (IsValid(CurrentTarget) && IsValidPlayerTarget(CurrentTarget))
		{
			StopMovement();
			SetFocus(CurrentTarget);
			TransitionDefaultState(Ghost, EScrubbyGhostState::Chasing);
			return;
		}

		if (bHasLastKnownLocation)
		{
			if (UCharacterMovementComponent* MoveComp = Ghost->GetCharacterMovement())
			{
				MoveComp->MaxWalkSpeed = bLastKnownLocationIsUrgent ? Ghost->GetChaseSpeed() : Ghost->GetInvestigateSpeed();
			}

			if (!bWaitingAtInvestigateSpot)
			{
				if (!bHasActiveMoveGoal)
				{
					MoveGoalElapsedSeconds = 0.0f;
					StuckElapsedSeconds = 0.0f;
					LastStuckCheckLocation = Ghost->GetActorLocation();
					const FVector InvestigateDest = Ghost->HasTerritoryBound()
						? Ghost->ClampPointToTerritory(LastKnownLocation)
						: LastKnownLocation;
					const EPathFollowingRequestResult::Type MoveReq = MoveToLocation(InvestigateDest, Ghost->GetAcceptanceRadius());
					if (MoveReq == EPathFollowingRequestResult::Failed)
					{
						ClearLastKnownLocation();
						CurrentIdleDuration = FMath::FRandRange(Ghost->GetIdleMinDuration(), Ghost->GetIdleMaxDuration());
						TransitionDefaultState(Ghost, EScrubbyGhostState::Idle);
						return;
					}
					if (MoveReq == EPathFollowingRequestResult::AlreadyAtGoal)
					{
						bWaitingAtInvestigateSpot = true;
						StateElapsedSeconds = 0.0f;
						return;
					}
					bHasActiveMoveGoal = true;
				}
				else if (GetMoveStatus() == EPathFollowingStatus::Idle)
				{
					bHasActiveMoveGoal = false;
					bWaitingAtInvestigateSpot = true;
					StateElapsedSeconds = 0.0f;
				}
				else
				{
					MoveGoalElapsedSeconds += DeltaSeconds;
					if (FVector::DistSquared(Ghost->GetActorLocation(), LastStuckCheckLocation) < FMath::Square(25.0f))
					{
						StuckElapsedSeconds += DeltaSeconds;
					}
					else
					{
						StuckElapsedSeconds = 0.0f;
						LastStuckCheckLocation = Ghost->GetActorLocation();
					}

					if (MoveGoalElapsedSeconds >= Ghost->GetMaxRoamMoveDuration() || StuckElapsedSeconds >= 2.0f)
					{
						StopMovement();
						ClearLastKnownLocation();
						CurrentIdleDuration = FMath::FRandRange(Ghost->GetIdleMinDuration(), Ghost->GetIdleMaxDuration());
						TransitionDefaultState(Ghost, EScrubbyGhostState::Idle);
					}
				}
			}
			else if (StateElapsedSeconds >= Ghost->GetInvestigateWaitDuration())
			{
				ClearLastKnownLocation();
				CurrentIdleDuration = FMath::FRandRange(Ghost->GetIdleMinDuration(), Ghost->GetIdleMaxDuration());
				TransitionDefaultState(Ghost, EScrubbyGhostState::Idle);
			}
			return;
		}

		if (!bHasActiveMoveGoal)
		{
			FVector RoamPoint;
			if (SelectNextRoamDestination(RoamPoint))
			{
				MoveGoalElapsedSeconds = 0.0f;
				StuckElapsedSeconds = 0.0f;
				LastStuckCheckLocation = Ghost->GetActorLocation();
				const EPathFollowingRequestResult::Type MoveReq = MoveToLocation(RoamPoint, Ghost->GetAcceptanceRadius());
				if (MoveReq == EPathFollowingRequestResult::Failed || MoveReq == EPathFollowingRequestResult::AlreadyAtGoal)
				{
					CurrentIdleDuration = FMath::FRandRange(Ghost->GetIdleMinDuration(), Ghost->GetIdleMaxDuration());
					TransitionDefaultState(Ghost, EScrubbyGhostState::Idle);
					return;
				}
				bHasActiveMoveGoal = true;
			}
		}
		else if (GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			CurrentIdleDuration = FMath::FRandRange(Ghost->GetIdleMinDuration(), Ghost->GetIdleMaxDuration());
			TransitionDefaultState(Ghost, EScrubbyGhostState::Idle);
		}
		else
		{
			MoveGoalElapsedSeconds += DeltaSeconds;
			if (FVector::DistSquared(Ghost->GetActorLocation(), LastStuckCheckLocation) < FMath::Square(25.0f))
			{
				StuckElapsedSeconds += DeltaSeconds;
			}
			else
			{
				StuckElapsedSeconds = 0.0f;
				LastStuckCheckLocation = Ghost->GetActorLocation();
			}

			if (MoveGoalElapsedSeconds >= Ghost->GetMaxRoamMoveDuration() || StuckElapsedSeconds >= 2.0f)
			{
				StopMovement();
				CurrentIdleDuration = FMath::FRandRange(Ghost->GetIdleMinDuration(), Ghost->GetIdleMaxDuration());
				TransitionDefaultState(Ghost, EScrubbyGhostState::Idle);
			}
		}
		return;
	}

	case EScrubbyGhostState::Chasing:
	{
		if (!IsValid(CurrentTarget) || !IsValidPlayerTarget(CurrentTarget))
		{
			UE_LOG(LogScrubbyBooGame, Log, TEXT("Ghost %s ending chase: TargetInvalid"), *GetNameSafe(Ghost));
			ClearCurrentTarget();
			ClearFocus(EAIFocusPriority::Gameplay);
			TransitionDefaultState(Ghost, EScrubbyGhostState::Roaming);
			return;
		}

		const float MaxChase = Ghost->GetMaxChaseDuration();
		if (MaxChase > 0.0f && StateElapsedSeconds >= MaxChase)
		{
			UE_LOG(LogScrubbyBooGame, Log, TEXT("Ghost %s ending chase: MaxChaseDuration (%.1fs)"), *GetNameSafe(Ghost), MaxChase);
			ClearCurrentTarget();
			ClearLastKnownLocation();
			ClearFocus(EAIFocusPriority::Gameplay);
			if (AIPerception)
			{
				AIPerception->ForgetAll();
			}
			TransitionDefaultState(Ghost, EScrubbyGhostState::Roaming);
			return;
		}

		const float DistToTarget = FVector::Dist(Ghost->GetActorLocation(), CurrentTarget->GetActorLocation());
		const bool bWithinLoseRadius = DistToTarget <= Ghost->GetLoseSightRadius();
		const bool bHasDirectLOS = bWithinLoseRadius && LineOfSightTo(CurrentTarget, Ghost->GetPawnViewLocation(), true);

		if (bHasDirectLOS)
		{
			bTargetCurrentlyInSight = true;
			TargetLostSightTime = -1.0;
			bLastKnownLocationIsUrgent = false;
			SetLastKnownLocation(CurrentTarget->GetActorLocation());
			SetFocus(CurrentTarget);

			if (Ghost->HasTerritoryBound() && !Ghost->IsPointInsideTerritory(CurrentTarget->GetActorLocation()))
			{
				const FVector EdgePoint = Ghost->ClampPointToTerritory(CurrentTarget->GetActorLocation());
				const float EdgeStopDist = FMath::Max(Ghost->GetAcceptanceRadius(), 65.0f);
				if (FVector::DistSquared2D(Ghost->GetActorLocation(), EdgePoint) <= FMath::Square(EdgeStopDist))
				{
					StopMovement();
					bHasActiveMoveGoal = false;
				}
				else if (GetMoveStatus() != EPathFollowingStatus::Moving || !bHasActiveMoveGoal)
				{
					MoveToLocation(EdgePoint, Ghost->GetAcceptanceRadius());
					bHasActiveMoveGoal = true;
				}
				return;
			}

			if (DistToTarget <= Ghost->GetJumpScareRange() && Ghost->CanJumpScareTarget(CurrentTarget))
			{
				StopMovement();
				TransitionDefaultState(Ghost, EScrubbyGhostState::JumpScare);
				Ghost->TryTriggerJumpScare(CurrentTarget);
				return;
			}

			if (DistToTarget <= Ghost->GetAttackRange() && Ghost->IsAttackCooldownReady())
			{
				StopMovement();
				TransitionDefaultState(Ghost, EScrubbyGhostState::Attack);
				Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Warning);
				return;
			}

			if (!Ghost->IsAttackCooldownReady() && !Ghost->CanJumpScareTarget(CurrentTarget))
			{
				const float StalkDist = Ghost->GetCooldownStalkDistance();
				if (StalkDist > 0.0f)
				{
					if (DistToTarget <= StalkDist)
					{
						StopMovement();
						bHasActiveMoveGoal = false;
					}
					else if (GetMoveStatus() != EPathFollowingStatus::Moving || !bHasActiveMoveGoal)
					{
						MoveToActor(CurrentTarget, StalkDist);
						bHasActiveMoveGoal = true;
					}
					return;
				}
			}

			if (GetMoveStatus() != EPathFollowingStatus::Moving || !bHasActiveMoveGoal)
			{
				MoveToActor(CurrentTarget, Ghost->GetAcceptanceRadius());
				bHasActiveMoveGoal = true;
			}
			return;
		}

		if (bTargetCurrentlyInSight || TargetLostSightTime < 0.0)
		{
			bTargetCurrentlyInSight = false;
			TargetLostSightTime = Now;
			ClearFocus(EAIFocusPriority::Gameplay);
			bHasActiveMoveGoal = false;
		}

		const double LostElapsed = Now - TargetLostSightTime;
		const bool bGraceExpired = LostElapsed >= Ghost->GetLoseSightGraceDuration();
		const bool bReachedLastKnown = bHasActiveMoveGoal && (GetMoveStatus() == EPathFollowingStatus::Idle);
		if (bGraceExpired || bReachedLastKnown)
		{
			UE_LOG(LogScrubbyBooGame, Log, TEXT("Ghost %s ending chase: LostSight (elapsed=%.2fs, reachedLastKnown=%s)"),
				*GetNameSafe(Ghost), LostElapsed, bReachedLastKnown ? TEXT("true") : TEXT("false"));
			ClearCurrentTarget();
			ClearFocus(EAIFocusPriority::Gameplay);
			TransitionDefaultState(Ghost, EScrubbyGhostState::Roaming);
			return;
		}

		if (!bHasActiveMoveGoal || GetMoveStatus() != EPathFollowingStatus::Moving)
		{
			const FVector ChaseLostDest = Ghost->HasTerritoryBound()
				? Ghost->ClampPointToTerritory(LastKnownLocation)
				: LastKnownLocation;
			MoveToLocation(ChaseLostDest, Ghost->GetAcceptanceRadius());
			bHasActiveMoveGoal = true;
		}
		return;
	}

	case EScrubbyGhostState::JumpScare:
		if (StateElapsedSeconds >= Ghost->GetJumpScareDuration())
		{
			ClearFocus(EAIFocusPriority::Gameplay);
			TransitionDefaultState(Ghost, IsValid(CurrentTarget) ? EScrubbyGhostState::Chasing : EScrubbyGhostState::Roaming);
		}
		return;

	case EScrubbyGhostState::Attack:
	{
		const float WarningEnd = Ghost->GetAttackWarningDuration();
		const float HitEnd = WarningEnd + Ghost->GetAttackHitDuration();
		const float RecoveryEnd = HitEnd + Ghost->GetAttackRecoveryDuration();

		if (StateElapsedSeconds < WarningEnd)
		{
			if (IsValid(CurrentTarget))
			{
				SetFocus(CurrentTarget);
			}
			Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Warning);
		}
		else if (StateElapsedSeconds < HitEnd)
		{
			Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Hit);
			if (!bAttackHitTriggeredThisCycle)
			{
				bAttackHitTriggeredThisCycle = true;
				Ghost->ApplyAttackHitToTarget(CurrentTarget);
			}
		}
		else if (StateElapsedSeconds < RecoveryEnd)
		{
			Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Recovery);
		}
		else
		{
			Ghost->StartAttackCooldown();
			Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::None);
			ClearFocus(EAIFocusPriority::Gameplay);
			TransitionDefaultState(Ghost, IsValid(CurrentTarget) ? EScrubbyGhostState::Chasing : EScrubbyGhostState::Roaming);
		}
		return;
	}
	}
}
