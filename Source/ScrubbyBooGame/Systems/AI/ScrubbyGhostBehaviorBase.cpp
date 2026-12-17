// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/ScrubbyGhostBehaviorBase.h"

#include "AIController.h"
#include "GameFramework/Pawn.h"
#include "Navigation/PathFollowingComponent.h"
#include "ScrubbyBooGame.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"

UScrubbyGhostBehaviorBase::UScrubbyGhostBehaviorBase()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = false;
}

AScrubbyGhostCharacter* UScrubbyGhostBehaviorBase::GetOwningGhost() const
{
	return Cast<AScrubbyGhostCharacter>(GetOwner());
}

AAIController* UScrubbyGhostBehaviorBase::GetOwningAIController() const
{
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	return OwnerPawn ? Cast<AAIController>(OwnerPawn->GetController()) : nullptr;
}

bool UScrubbyGhostBehaviorBase::HasOwnerAuthority() const
{
	const AActor* OwnerActor = GetOwner();
	return OwnerActor && OwnerActor->HasAuthority();
}

bool UScrubbyGhostBehaviorBase::IsValidAliveTarget(const AActor* Candidate) const
{
	const APawn* CandidatePawn = Cast<APawn>(Candidate);
	if (!IsValid(CandidatePawn) || !CandidatePawn->IsPlayerControlled())
	{
		return false;
	}

	if (const UScrubbyDurabilityComponent* DurabilityComp = CandidatePawn->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		if (DurabilityComp->IsSoulDetached())
		{
			return false;
		}
	}

	return true;
}

bool UScrubbyGhostBehaviorBase::RequestMoveToActorIfNeeded(
	AAIController* AI,
	AActor* TargetActor,
	float AcceptanceRadius,
	TWeakObjectPtr<AActor>& InOutLastTarget,
	FVector& InOutLastTargetLocation,
	float RetargetDistanceCm) const
{
	if (!AI || !IsValid(TargetActor))
	{
		return false;
	}

	const FVector TargetLoc = TargetActor->GetActorLocation();
	const AScrubbyGhostCharacter* Ghost = GetOwningGhost();
	if (Ghost && Ghost->HasTerritoryBound() && !Ghost->IsPointInsideTerritory(TargetLoc))
	{
		const FVector EdgePoint = Ghost->ClampPointToTerritory(TargetLoc);
		AI->SetFocus(TargetActor);

		const float EdgeStopDist = FMath::Max(AcceptanceRadius, 60.0f);
		if (FVector::DistSquared2D(Ghost->GetActorLocation(), EdgePoint) <= FMath::Square(EdgeStopDist))
		{
			AI->StopMovement();
			InOutLastTarget = TargetActor;
			InOutLastTargetLocation = EdgePoint;
			return true;
		}

		const bool bIsMoving = (AI->GetMoveStatus() == EPathFollowingStatus::Moving);
		const bool bSameEdge = (InOutLastTarget.Get() == TargetActor)
			&& FVector::DistSquared(EdgePoint, InOutLastTargetLocation) < FMath::Square(RetargetDistanceCm);
		if (bIsMoving && bSameEdge)
		{
			return true;
		}

		const EPathFollowingRequestResult::Type Req = AI->MoveToLocation(EdgePoint, FMath::Max(AcceptanceRadius, 45.0f));
		if (Req == EPathFollowingRequestResult::Failed)
		{
			if (InOutLastTarget.Get() != TargetActor)
			{
				UE_LOG(LogScrubbyBooGame, Warning, TEXT("%s: MoveToLocation(TerritoryEdge %s) failed (check NavMesh coverage)."), *GetNameSafe(Ghost), *EdgePoint.ToCompactString());
			}
			return false;
		}

		InOutLastTarget = TargetActor;
		InOutLastTargetLocation = EdgePoint;
		return true;
	}

	const bool bIsMoving = (AI->GetMoveStatus() == EPathFollowingStatus::Moving);
	const bool bSameTarget = (InOutLastTarget.Get() == TargetActor);
	const bool bDrifted = !bSameTarget
		|| FVector::DistSquared(TargetLoc, InOutLastTargetLocation) >= FMath::Square(RetargetDistanceCm);

	if (bIsMoving && bSameTarget && !bDrifted)
	{
		return true;
	}

	const EPathFollowingRequestResult::Type Req = AI->MoveToActor(TargetActor, AcceptanceRadius);
	if (Req == EPathFollowingRequestResult::Failed)
	{
		if (InOutLastTarget.Get() != TargetActor)
		{
			UE_LOG(LogScrubbyBooGame, Warning, TEXT("%s: MoveToActor(%s at %s) failed (TerritoryBound=%s — check NavMesh coverage)."),
				*GetNameSafe(Ghost),
				*GetNameSafe(TargetActor),
				*TargetLoc.ToCompactString(),
				(Ghost && Ghost->HasTerritoryBound()) ? TEXT("true") : TEXT("false"));
		}
		return false;
	}

	InOutLastTarget = TargetActor;
	InOutLastTargetLocation = TargetLoc;
	return true;
}

bool UScrubbyGhostBehaviorBase::RequestMoveToLocationIfNeeded(
	AAIController* AI,
	const FVector& Destination,
	float AcceptanceRadius,
	bool& bInOutMoveActive,
	FVector& InOutLastDestination,
	bool& bOutAlreadyAtGoal,
	float DestinationToleranceCm) const
{
	bOutAlreadyAtGoal = false;
	if (!AI)
	{
		return false;
	}

	const AScrubbyGhostCharacter* Ghost = GetOwningGhost();
	const FVector EffectiveDestination = (Ghost && Ghost->HasTerritoryBound())
		? Ghost->ClampPointToTerritory(Destination)
		: Destination;

	const bool bIsMoving = (AI->GetMoveStatus() == EPathFollowingStatus::Moving);
	const bool bSameDest = bInOutMoveActive
		&& FVector::DistSquared(EffectiveDestination, InOutLastDestination) <= FMath::Square(DestinationToleranceCm);
	if (bIsMoving && bSameDest)
	{
		return true;
	}

	const EPathFollowingRequestResult::Type Req = AI->MoveToLocation(EffectiveDestination, AcceptanceRadius);
	if (Req == EPathFollowingRequestResult::Failed)
	{
		bInOutMoveActive = false;
		return false;
	}

	if (Req == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		bInOutMoveActive = false;
		bOutAlreadyAtGoal = true;
		return true;
	}

	bInOutMoveActive = true;
	InOutLastDestination = EffectiveDestination;
	return true;
}
