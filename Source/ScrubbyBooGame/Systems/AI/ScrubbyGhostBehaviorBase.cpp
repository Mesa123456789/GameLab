// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/ScrubbyGhostBehaviorBase.h"

#include "AIController.h"
#include "GameFramework/Pawn.h"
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
