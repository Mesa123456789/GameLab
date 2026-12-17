// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/ScrubbyKumanBehaviorComponent.h"

#include "AIController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Systems/AI/ScrubbyGhostAIController.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/Cleaning/ScrubbyCleanableComponent.h"
#include "Systems/Cleaning/ScrubbyCleaningProgressComponent.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"

UScrubbyKumanBehaviorComponent::UScrubbyKumanBehaviorComponent()
{
}

void UScrubbyKumanBehaviorComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyKumanBehaviorComponent, KumanForm);
}

void UScrubbyKumanBehaviorComponent::BeginPlay()
{
	Super::BeginPlay();

	if (HasOwnerAuthority())
	{
		if (UWorld* World = GetWorld())
		{
			const double Now = World->GetTimeSeconds();
			FormStartTime = Now;
			NextChildActionTime = Now + ChildLaughWaitSeconds;

			World->GetTimerManager().SetTimer(
				LogicTimerHandle,
				this,
				&UScrubbyKumanBehaviorComponent::TickKumanServer,
				0.08f,
				true);
		}
	}
}

void UScrubbyKumanBehaviorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LogicTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

bool UScrubbyKumanBehaviorComponent::CanInterruptRevivalRitual() const
{
	// GDD §08: Child Kuman cannot interrupt Revival Ritual; Grown Kuman can.
	return KumanForm == EScrubbyKumanForm::GrownChasing
		|| KumanForm == EScrubbyKumanForm::GrownTelegraph
		|| KumanForm == EScrubbyKumanForm::GrownLunge
		|| KumanForm == EScrubbyKumanForm::GrownRecovery;
}

void UScrubbyKumanBehaviorComponent::OnGhostCountered()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
	{
		Ghost->StunGhost();
	}

	SetKumanFormOnServer(EScrubbyKumanForm::Resting, false);
}

void UScrubbyKumanBehaviorComponent::OnGhostStunned(float /*Duration*/)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	StunPauseStartTime = Now;
	LastMoveTarget.Reset();
	bLocationMoveActive = false;

	if (KumanForm == EScrubbyKumanForm::GrownTelegraph)
	{
		// Cancel telegraph cleanly back to chasing without overwriting Stunned state.
		SetKumanFormOnServer(EScrubbyKumanForm::GrownChasing, false);
	}
}

void UScrubbyKumanBehaviorComponent::OnGhostStunEnded()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	if (StunPauseStartTime >= 0.0)
	{
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : StunPauseStartTime;
		const double StunPausedDuration = FMath::Max(0.0, Now - StunPauseStartTime);
		FormStartTime += StunPausedDuration;
		NextChildActionTime += StunPausedDuration;
		StunPauseStartTime = -1.0;
	}

	if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
	{
		SyncGhostStateToKumanForm(Ghost, KumanForm);
	}
}

bool UScrubbyKumanBehaviorComponent::OnGhostPushedByChant(FVector /*PushDirection*/, float /*PushDistanceCm*/, bool bInterruptTelegraph)
{
	if (!HasOwnerAuthority())
	{
		return false;
	}

	if (bInterruptTelegraph && KumanForm == EScrubbyKumanForm::GrownTelegraph)
	{
		if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
		{
			Ghost->StunGhost();
		}
		SetKumanFormOnServer(EScrubbyKumanForm::GrownChasing);
		return true;
	}

	return false;
}

void UScrubbyKumanBehaviorComponent::OnChaosDirectorStimulus(FVector TargetLocation, AActor* TargetActor, bool bUrgent)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	if (KumanForm == EScrubbyKumanForm::Child)
	{
		if (AAIController* AI = GetOwningAIController())
		{
			AI->MoveToLocation(TargetLocation, 80.0f);
		}
	}
	else if (bUrgent && KumanForm == EScrubbyKumanForm::GrownChasing && IsValidAliveTarget(TargetActor))
	{
		BumpTargetPawn = Cast<APawn>(TargetActor);
		if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
		{
			Ghost->SetCurrentTarget(TargetActor);
		}
	}
}

void UScrubbyKumanBehaviorComponent::TickKumanServer()
{
	AScrubbyGhostCharacter* Ghost = GetOwningGhost();
	AScrubbyGhostAIController* AI = Cast<AScrubbyGhostAIController>(GetOwningAIController());
	UWorld* World = GetWorld();
	if (!HasOwnerAuthority() || !Ghost || !World)
	{
		return;
	}

	if (Ghost->GetCurrentGhostState() == EScrubbyGhostState::Disabled || Ghost->GetCurrentGhostState() == EScrubbyGhostState::Stunned)
	{
		return;
	}

	if (Ghost->IsInKnockbackStagger())
	{
		LastMoveTarget.Reset();
		bLocationMoveActive = false;
		return;
	}

	if (Ghost->IsDirectorDormantIdle())
	{
		if (AI)
		{
			AI->StopMovement();
		}
		return;
	}

	const double Now = World->GetTimeSeconds();

	switch (KumanForm)
	{
	case EScrubbyKumanForm::Child:
	{
		if (APawn* Bumper = DetectPlayerBump())
		{
			BumpTargetPawn = Bumper;
			Ghost->SetCurrentTarget(Bumper);
			if (AI)
			{
				AI->StopMovement();
				AI->SetFocus(Bumper);
			}
			SetKumanFormOnServer(EScrubbyKumanForm::Staring);
			return;
		}

		if (Now >= NextChildActionTime)
		{
			TryChildKickNearbyWork();
			NextChildActionTime = Now + FMath::FRandRange(ChildLaughWaitSeconds, ChildLaughWaitSeconds + 2.0f);

			if (AI)
			{
				FVector NextDest;
				if (AI->SelectNextRoamDestination(NextDest))
				{
					bool bAlreadyAtGoal = false;
					RequestMoveToLocationIfNeeded(AI, NextDest, Ghost->GetAcceptanceRadius(), bLocationMoveActive, LastMoveDestination, bAlreadyAtGoal);
				}
			}
		}
		return;
	}

	case EScrubbyKumanForm::Staring:
	{
		if (AI)
		{
			AI->StopMovement();
		}
		if ((Now - FormStartTime) >= static_cast<double>(StareDuration))
		{
			SetKumanFormOnServer(EScrubbyKumanForm::Transforming);
		}
		return;
	}

	case EScrubbyKumanForm::Transforming:
	{
		if (AI)
		{
			AI->StopMovement();
		}
		if ((Now - FormStartTime) >= static_cast<double>(TransformDuration))
		{
			SetKumanFormOnServer(EScrubbyKumanForm::GrownChasing);
		}
		return;
	}

	case EScrubbyKumanForm::GrownChasing:
	{
		APawn* TargetPawn = BumpTargetPawn.Get();
		if (!IsValidAliveTarget(TargetPawn) || (Now - FormStartTime) >= static_cast<double>(GrownChaseDuration))
		{
			SetKumanFormOnServer(EScrubbyKumanForm::Resting);
			return;
		}

		if (AI)
		{
			AI->SetFocus(TargetPawn);
			RequestMoveToActorIfNeeded(
				AI,
				TargetPawn,
				FMath::Max(60.0f, LungeTriggerDistance * 0.6f),
				LastMoveTarget,
				LastMoveTargetLocation);
		}

		if (FVector::DistSquared(Ghost->GetActorLocation(), TargetPawn->GetActorLocation()) <= FMath::Square(LungeTriggerDistance))
		{
			if (AI)
			{
				AI->StopMovement();
			}
			LastMoveTarget.Reset();
			SetKumanFormOnServer(EScrubbyKumanForm::GrownTelegraph);
		}
		return;
	}

	case EScrubbyKumanForm::GrownTelegraph:
	{
		if (AI)
		{
			AI->StopMovement();
			if (IsValidAliveTarget(BumpTargetPawn.Get()))
			{
				AI->SetFocus(BumpTargetPawn.Get());
			}
		}
		if ((Now - FormStartTime) >= static_cast<double>(GrownTelegraphDuration))
		{
			SetKumanFormOnServer(EScrubbyKumanForm::GrownLunge);
		}
		return;
	}

	case EScrubbyKumanForm::GrownLunge:
	{
		APawn* TargetPawn = BumpTargetPawn.Get();
		if (IsValidAliveTarget(TargetPawn))
		{
			const float DistSq = FVector::DistSquared(Ghost->GetActorLocation(), TargetPawn->GetActorLocation());
			const FVector LungeDir = (TargetPawn->GetActorLocation() - Ghost->GetActorLocation()).GetSafeNormal2D();
			Ghost->LaunchCharacter((LungeDir * 620.0f) + FVector(0.0f, 0.0f, 80.0f), true, false);

			if (DistSq <= FMath::Square(LungeTriggerDistance * 1.15f) && Ghost->HasMeleeLineOfSightTo(TargetPawn))
			{
				if (UScrubbyDurabilityComponent* DurabilityComp = TargetPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
				{
					// Direct center hit deals instant Soul-Detached; glancing lunge deals -2 steps.
					if (DistSq <= FMath::Square(LungeTriggerDistance * 0.55f))
					{
						DurabilityComp->ServerForceSoulDetached(Ghost);
					}
					else
					{
						DurabilityComp->ServerApplyDurabilityLoss(2, Ghost);
					}
				}
			}
		}

		SetKumanFormOnServer(EScrubbyKumanForm::GrownRecovery);
		return;
	}

	case EScrubbyKumanForm::GrownRecovery:
	{
		if (AI)
		{
			AI->StopMovement();
		}
		if ((Now - FormStartTime) >= static_cast<double>(GrownRecoveryDuration))
		{
			SetKumanFormOnServer(EScrubbyKumanForm::Resting);
		}
		return;
	}

	case EScrubbyKumanForm::Resting:
	{
		if ((Now - FormStartTime) >= static_cast<double>(PostGrownRestDuration))
		{
			SetKumanFormOnServer(EScrubbyKumanForm::Child);
		}
		return;
	}
	}
}

void UScrubbyKumanBehaviorComponent::SetKumanFormOnServer(EScrubbyKumanForm NewForm, bool bSyncGhostState)
{
	if (!HasOwnerAuthority() || KumanForm == NewForm)
	{
		return;
	}

	const EScrubbyKumanForm OldForm = KumanForm;
	KumanForm = NewForm;
	FormStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	LastMoveTarget.Reset();
	bLocationMoveActive = false;

	if (bSyncGhostState)
	{
		if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
		{
			SyncGhostStateToKumanForm(Ghost, NewForm);
		}
	}

	OnRep_KumanForm(OldForm);
}

void UScrubbyKumanBehaviorComponent::SyncGhostStateToKumanForm(AScrubbyGhostCharacter* Ghost, EScrubbyKumanForm Form) const
{
	if (!Ghost)
	{
		return;
	}

	switch (Form)
	{
	case EScrubbyKumanForm::Child:
	case EScrubbyKumanForm::Resting:
		Ghost->SetCurrentTarget(nullptr);
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::None);
		Ghost->SetGhostState(EScrubbyGhostState::Roaming);
		break;
	case EScrubbyKumanForm::Staring:
	case EScrubbyKumanForm::Transforming:
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::None);
		Ghost->SetGhostState(EScrubbyGhostState::Idle);
		break;
	case EScrubbyKumanForm::GrownChasing:
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::None);
		Ghost->SetGhostState(EScrubbyGhostState::Chasing);
		break;
	case EScrubbyKumanForm::GrownTelegraph:
		Ghost->SetGhostState(EScrubbyGhostState::Attack);
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Warning);
		break;
	case EScrubbyKumanForm::GrownLunge:
		Ghost->SetGhostState(EScrubbyGhostState::Attack);
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Hit);
		break;
	case EScrubbyKumanForm::GrownRecovery:
		Ghost->SetGhostState(EScrubbyGhostState::Attack);
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Recovery);
		break;
	}
}

void UScrubbyKumanBehaviorComponent::TryChildKickNearbyWork()
{
	AScrubbyGhostCharacter* Ghost = GetOwningGhost();
	UWorld* World = GetWorld();
	if (!Ghost || !World)
	{
		return;
	}

	UScrubbyCleaningProgressComponent* ProgressComp = UScrubbyCleaningProgressComponent::FindInWorld(this);
	if (!ProgressComp)
	{
		return;
	}

	const FVector GhostLoc = Ghost->GetActorLocation();
	const float SearchSq = FMath::Square(ChildKickSearchRadius);

	for (const TWeakObjectPtr<UScrubbyCleanableComponent>& WeakCleanable : ProgressComp->GetRegisteredCleanables())
	{
		UScrubbyCleanableComponent* Cleanable = WeakCleanable.Get();
		if (!IsValid(Cleanable))
		{
			continue;
		}

		const AActor* CleanableOwner = Cleanable->GetOwner();
		if (!IsValid(CleanableOwner) || FVector::DistSquared(GhostLoc, CleanableOwner->GetActorLocation()) > SearchSq)
		{
			continue;
		}

		if (Cleanable->IsCompleted() && ProgressComp->TryRedirtyCleanable(Cleanable, 0.0f, false))
		{
			Multicast_PlayKumanLaugh();
			return;
		}
	}
}

APawn* UScrubbyKumanBehaviorComponent::DetectPlayerBump() const
{
	const AScrubbyGhostCharacter* Ghost = GetOwningGhost();
	const UWorld* World = GetWorld();
	if (!Ghost || !World)
	{
		return nullptr;
	}

	const float BumpSq = FMath::Square(BumpTriggerRadius);
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* Candidate = PC ? PC->GetPawn() : nullptr;
		if (IsValidAliveTarget(Candidate) && FVector::DistSquared(Ghost->GetActorLocation(), Candidate->GetActorLocation()) <= BumpSq)
		{
			return Candidate;
		}
	}

	return nullptr;
}

void UScrubbyKumanBehaviorComponent::OnRep_KumanForm(EScrubbyKumanForm OldForm)
{
	OnKumanFormChanged.Broadcast(KumanForm, OldForm);
}

void UScrubbyKumanBehaviorComponent::Multicast_PlayKumanLaugh_Implementation()
{
	OnKumanLaugh.Broadcast();
}
