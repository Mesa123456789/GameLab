// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/ScrubbyNoblemanBehaviorComponent.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Navigation/PathFollowingComponent.h"
#include "Systems/AI/ScrubbyGhostAIController.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"

UScrubbyNoblemanBehaviorComponent::UScrubbyNoblemanBehaviorComponent()
{
}

void UScrubbyNoblemanBehaviorComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyNoblemanBehaviorComponent, AngerLevel);
	DOREPLIFETIME(UScrubbyNoblemanBehaviorComponent, NoblemanPhase);
}

void UScrubbyNoblemanBehaviorComponent::BeginPlay()
{
	Super::BeginPlay();

	if (HasOwnerAuthority())
	{
		if (UWorld* World = GetWorld())
		{
			const double Now = World->GetTimeSeconds();
			PhaseStartTime = Now;
			LastStimulusTime = Now;
			LastLogicTickTime = Now;

			World->GetTimerManager().SetTimer(
				LogicTimerHandle,
				this,
				&UScrubbyNoblemanBehaviorComponent::TickNoblemanServer,
				0.08f,
				true);
		}
	}
}

void UScrubbyNoblemanBehaviorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LogicTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void UScrubbyNoblemanBehaviorComponent::OnGhostCountered()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
	{
		Ghost->StunGhost();
	}

	SetAngerOnServer(0);
	SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::Patrolling, false);
}

void UScrubbyNoblemanBehaviorComponent::OnGhostStunned(float /*Duration*/)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	StunPauseStartTime = Now;
	LastMoveTarget.Reset();
	bLocationMoveActive = false;

	if (NoblemanPhase == EScrubbyNoblemanPhase::EnragedWindup)
	{
		// Cancel enraged windup cleanly back to chase without overwriting Stunned state.
		SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::EnragedChase, false);
	}
}

void UScrubbyNoblemanBehaviorComponent::OnGhostStunEnded()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	if (StunPauseStartTime >= 0.0)
	{
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : StunPauseStartTime;
		const double StunPausedDuration = FMath::Max(0.0, Now - StunPauseStartTime);
		PhaseStartTime += StunPausedDuration;
		LastSawTargetTime += StunPausedDuration;
		StunPauseStartTime = -1.0;
	}

	if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
	{
		SyncGhostStateToNoblemanPhase(Ghost, NoblemanPhase);
	}
}

bool UScrubbyNoblemanBehaviorComponent::OnGhostPushedByChant(FVector /*PushDirection*/, float /*PushDistanceCm*/, bool bInterruptTelegraph)
{
	if (!HasOwnerAuthority())
	{
		return false;
	}

	if (bInterruptTelegraph && NoblemanPhase == EScrubbyNoblemanPhase::EnragedWindup)
	{
		if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
		{
			Ghost->StunGhost();
		}
		SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::EnragedChase);
		return true;
	}

	return false;
}

void UScrubbyNoblemanBehaviorComponent::OnChaosDirectorStimulus(FVector TargetLocation, AActor* TargetActor, bool bUrgent)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	if (bUrgent)
	{
		ServerAddAnger(1, TargetLocation, TargetActor, true);
	}
	else if (NoblemanPhase == EScrubbyNoblemanPhase::Patrolling)
	{
		PendingInvestigateLoc = TargetLocation;
		bHasInvestigateGoal = true;
		bLocationMoveActive = false;
		StuckElapsedSeconds = 0.0f;
		SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::Investigating);
	}
}

bool UScrubbyNoblemanBehaviorComponent::ServerAddAnger(int32 Delta, FVector StimulusLocation, AActor* Instigator, bool bBypassCooldown)
{
	const UWorld* World = GetWorld();
	if (!HasOwnerAuthority() || Delta <= 0 || !World)
	{
		return false;
	}

	const double Now = World->GetTimeSeconds();
	if (!bBypassCooldown && (Now - LastNoiseAngerTime) < static_cast<double>(NoiseAngerCooldownSeconds))
	{
		return false;
	}

	LastNoiseAngerTime = Now;
	LastStimulusTime = Now;

	const int32 NewAnger = FMath::Clamp(AngerLevel + Delta, 0, MaxAngerLevel);
	SetAngerOnServer(NewAnger);

	PendingInvestigateLoc = StimulusLocation;
	bHasInvestigateGoal = true;
	bLocationMoveActive = false;
	StuckElapsedSeconds = 0.0f;

	if (APawn* InstigatorPawn = Cast<APawn>(Instigator))
	{
		if (IsValidAliveTarget(InstigatorPawn))
		{
			ChaseTarget = InstigatorPawn;
		}
	}

	if (NewAnger >= MaxAngerLevel)
	{
		if (!ChaseTarget.IsValid())
		{
			ChaseTarget = FindClosestAlivePlayer(2500.0f);
		}
		LastSawTargetTime = Now;
		SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::EnragedWindup);
	}
	else if (NoblemanPhase == EScrubbyNoblemanPhase::Patrolling || NoblemanPhase == EScrubbyNoblemanPhase::Investigating)
	{
		SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::Investigating);
	}

	return true;
}

void UScrubbyNoblemanBehaviorComponent::ReportNoblemanNoise(UObject* WorldContextObject, FVector StimulusLocation, AActor* Instigator)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World || World->GetNetMode() == NM_Client)
	{
		return;
	}

	for (TActorIterator<AScrubbyGhostCharacter> It(World); It; ++It)
	{
		if (AScrubbyGhostCharacter* Ghost = *It)
		{
			if (UScrubbyNoblemanBehaviorComponent* Nobleman = Ghost->FindComponentByClass<UScrubbyNoblemanBehaviorComponent>())
			{
				const float Range = Ghost->GetHearingRange();
				if (FVector::DistSquared(Ghost->GetActorLocation(), StimulusLocation) <= FMath::Square(Range))
				{
					Nobleman->ServerAddAnger(1, StimulusLocation, Instigator, false);
				}
			}
		}
	}
}

void UScrubbyNoblemanBehaviorComponent::ReportBreakableCollectible(UObject* WorldContextObject, FVector StimulusLocation, AActor* Instigator)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World || World->GetNetMode() == NM_Client)
	{
		return;
	}

	for (TActorIterator<AScrubbyGhostCharacter> It(World); It; ++It)
	{
		if (AScrubbyGhostCharacter* Ghost = *It)
		{
			if (UScrubbyNoblemanBehaviorComponent* Nobleman = Ghost->FindComponentByClass<UScrubbyNoblemanBehaviorComponent>())
			{
				Nobleman->ServerAddAnger(2, StimulusLocation, Instigator, true);
			}
		}
	}
}

void UScrubbyNoblemanBehaviorComponent::TickNoblemanServer()
{
	AScrubbyGhostCharacter* Ghost = GetOwningGhost();
	AScrubbyGhostAIController* AI = Cast<AScrubbyGhostAIController>(GetOwningAIController());
	UWorld* World = GetWorld();
	if (!HasOwnerAuthority() || !Ghost || !World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	const float DeltaSeconds = static_cast<float>(FMath::Max(0.0, Now - LastLogicTickTime));
	LastLogicTickTime = Now;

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

	switch (NoblemanPhase)
	{
	case EScrubbyNoblemanPhase::Patrolling:
	{
		if (AngerLevel > 0 && (Now - LastStimulusTime) >= static_cast<double>(SilenceDecayIntervalSeconds))
		{
			LastStimulusTime = Now;
			SetAngerOnServer(FMath::Max(0, AngerLevel - 1));
		}

		if (AI && AI->GetMoveStatus() != EPathFollowingStatus::Moving)
		{
			FVector NextPoint;
			if (AI->SelectNextRoamDestination(NextPoint))
			{
				bool bAlreadyAtGoal = false;
				RequestMoveToLocationIfNeeded(AI, NextPoint, Ghost->GetAcceptanceRadius(), bLocationMoveActive, LastMoveDestination, bAlreadyAtGoal);
			}
		}
		return;
	}

	case EScrubbyNoblemanPhase::Investigating:
	{
		if (AI && bHasInvestigateGoal)
		{
			const bool bWasMovingBefore = bLocationMoveActive;
			bool bAlreadyAtGoal = false;
			const bool bMoveAccepted = RequestMoveToLocationIfNeeded(
				AI,
				PendingInvestigateLoc,
				Ghost->GetAcceptanceRadius(),
				bLocationMoveActive,
				LastMoveDestination,
				bAlreadyAtGoal);

			if (!bWasMovingBefore)
			{
				LastStuckCheckLocation = Ghost->GetActorLocation();
				StuckElapsedSeconds = 0.0f;
			}

			if (FVector::DistSquared(Ghost->GetActorLocation(), LastStuckCheckLocation) < FMath::Square(25.0f))
			{
				StuckElapsedSeconds += DeltaSeconds;
			}
			else
			{
				StuckElapsedSeconds = 0.0f;
				LastStuckCheckLocation = Ghost->GetActorLocation();
			}

			const bool bReachedDest = bAlreadyAtGoal
				|| FVector::DistSquared(Ghost->GetActorLocation(), PendingInvestigateLoc) <= FMath::Square(Ghost->GetAcceptanceRadius() + 75.0f)
				|| (bWasMovingBefore && AI->GetMoveStatus() == EPathFollowingStatus::Idle);
			const bool bTimedOutOrStuck = !bMoveAccepted
				|| ((Now - PhaseStartTime) >= 10.0)
				|| (StuckElapsedSeconds >= 2.5f);

			if (bReachedDest || bTimedOutOrStuck)
			{
				bHasInvestigateGoal = false;
				bLocationMoveActive = false;
				AI->StopMovement();
				SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::Scolding);
			}
		}
		else
		{
			SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::Scolding);
		}
		return;
	}

	case EScrubbyNoblemanPhase::Scolding:
	{
		if (AI)
		{
			AI->StopMovement();
		}
		if ((Now - PhaseStartTime) >= static_cast<double>(ScoldDurationSeconds))
		{
			SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::Patrolling);
		}
		return;
	}

	case EScrubbyNoblemanPhase::EnragedWindup:
	{
		if (AI)
		{
			AI->StopMovement();
			if (IsValidAliveTarget(ChaseTarget.Get()))
			{
				AI->SetFocus(ChaseTarget.Get());
			}
		}
		if ((Now - PhaseStartTime) >= static_cast<double>(EnragedWindupDuration))
		{
			SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::EnragedSweep);
		}
		return;
	}

	case EScrubbyNoblemanPhase::EnragedSweep:
	{
		const float SweepSq = FMath::Square(SweepReachRadius);
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* PC = It->Get();
			APawn* Candidate = PC ? PC->GetPawn() : nullptr;
			if (!IsValidAliveTarget(Candidate))
			{
				continue;
			}

			const float DistSq = FVector::DistSquared(Ghost->GetActorLocation(), Candidate->GetActorLocation());
			if (DistSq <= SweepSq && Ghost->HasMeleeLineOfSightTo(Candidate))
			{
				if (UScrubbyDurabilityComponent* DurabilityComp = Candidate->FindComponentByClass<UScrubbyDurabilityComponent>())
				{
					if (DistSq <= FMath::Square(SweepReachRadius * 0.55f))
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

		SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::EnragedRecovery);
		return;
	}

	case EScrubbyNoblemanPhase::EnragedRecovery:
	{
		if (AI)
		{
			AI->StopMovement();
		}
		if ((Now - PhaseStartTime) >= static_cast<double>(EnragedRecoveryDuration))
		{
			SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::EnragedChase);
		}
		return;
	}

	case EScrubbyNoblemanPhase::EnragedChase:
	{
		APawn* TargetPawn = ChaseTarget.Get();
		if (!IsValidAliveTarget(TargetPawn))
		{
			TargetPawn = FindClosestAlivePlayer(Ghost->GetSightRadius());
			ChaseTarget = TargetPawn;
		}

		if (!TargetPawn)
		{
			SetAngerOnServer(0);
			SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::Patrolling);
			return;
		}

		const float DistSq = FVector::DistSquared(Ghost->GetActorLocation(), TargetPawn->GetActorLocation());
		if (DistSq <= FMath::Square(Ghost->GetSightRadius()))
		{
			LastSawTargetTime = Now;
		}
		else if ((Now - LastSawTargetTime) >= static_cast<double>(EnragedEscapeDuration))
		{
			ChaseTarget.Reset();
			Ghost->SetCurrentTarget(nullptr);
			SetAngerOnServer(0);
			SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::Patrolling);
			return;
		}

		Ghost->SetCurrentTarget(TargetPawn);
		if (AI)
		{
			AI->SetFocus(TargetPawn);
			RequestMoveToActorIfNeeded(
				AI,
				TargetPawn,
				FMath::Max(60.0f, SweepReachRadius * 0.6f),
				LastMoveTarget,
				LastMoveTargetLocation);
		}

		if (DistSq <= FMath::Square(SweepReachRadius * 0.85f))
		{
			SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase::EnragedWindup);
		}
		return;
	}
	}
}

void UScrubbyNoblemanBehaviorComponent::SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase NewPhase, bool bSyncGhostState)
{
	if (!HasOwnerAuthority() || NoblemanPhase == NewPhase)
	{
		return;
	}

	const EScrubbyNoblemanPhase OldPhase = NoblemanPhase;
	NoblemanPhase = NewPhase;
	PhaseStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	LastMoveTarget.Reset();
	bLocationMoveActive = false;
	StuckElapsedSeconds = 0.0f;

	if (bSyncGhostState)
	{
		if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
		{
			SyncGhostStateToNoblemanPhase(Ghost, NewPhase);
		}
	}

	OnRep_NoblemanPhase(OldPhase);
}

void UScrubbyNoblemanBehaviorComponent::SyncGhostStateToNoblemanPhase(AScrubbyGhostCharacter* Ghost, EScrubbyNoblemanPhase Phase) const
{
	if (!Ghost)
	{
		return;
	}

	switch (Phase)
	{
	case EScrubbyNoblemanPhase::Patrolling:
	case EScrubbyNoblemanPhase::Investigating:
	case EScrubbyNoblemanPhase::Scolding:
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::None);
		Ghost->SetGhostState(EScrubbyGhostState::Roaming);
		break;
	case EScrubbyNoblemanPhase::EnragedWindup:
		Ghost->SetGhostState(EScrubbyGhostState::Attack);
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Warning);
		break;
	case EScrubbyNoblemanPhase::EnragedSweep:
		Ghost->SetGhostState(EScrubbyGhostState::Attack);
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Hit);
		break;
	case EScrubbyNoblemanPhase::EnragedRecovery:
		Ghost->SetGhostState(EScrubbyGhostState::Attack);
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Recovery);
		break;
	case EScrubbyNoblemanPhase::EnragedChase:
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::None);
		Ghost->SetGhostState(EScrubbyGhostState::Chasing);
		break;
	}
}

void UScrubbyNoblemanBehaviorComponent::SetAngerOnServer(int32 NewAnger)
{
	if (!HasOwnerAuthority() || AngerLevel == NewAnger)
	{
		return;
	}

	const int32 OldAnger = AngerLevel;
	AngerLevel = NewAnger;
	OnRep_AngerLevel(OldAnger);
}

APawn* UScrubbyNoblemanBehaviorComponent::FindClosestAlivePlayer(float MaxDistance) const
{
	const AScrubbyGhostCharacter* Ghost = GetOwningGhost();
	const UWorld* World = GetWorld();
	if (!Ghost || !World)
	{
		return nullptr;
	}

	APawn* BestPawn = nullptr;
	float BestDistSq = FMath::Square(MaxDistance);
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* Candidate = PC ? PC->GetPawn() : nullptr;
		if (!IsValidAliveTarget(Candidate))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(Ghost->GetActorLocation(), Candidate->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestPawn = Candidate;
		}
	}

	return BestPawn;
}

void UScrubbyNoblemanBehaviorComponent::OnRep_AngerLevel(int32 OldAngerLevel)
{
	OnNoblemanAngerChanged.Broadcast(AngerLevel, OldAngerLevel);
}

void UScrubbyNoblemanBehaviorComponent::OnRep_NoblemanPhase(EScrubbyNoblemanPhase OldPhase)
{
	OnNoblemanPhaseChanged.Broadcast(NoblemanPhase, OldPhase);
}
