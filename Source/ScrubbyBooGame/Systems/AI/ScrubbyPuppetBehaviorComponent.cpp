// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/ScrubbyPuppetBehaviorComponent.h"

#include "AIController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Systems/AI/GazeDetectionComponent.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/Cleaning/ScrubbyCleaningToolComponent.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Player/ScrubbyPlayerBase.h"

UScrubbyPuppetBehaviorComponent::UScrubbyPuppetBehaviorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UScrubbyPuppetBehaviorComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyPuppetBehaviorComponent, PuppetPhase);
	DOREPLIFETIME(UScrubbyPuppetBehaviorComponent, SkillCheckState);
	DOREPLIFETIME(UScrubbyPuppetBehaviorComponent, bPlayingAttackStrike);
}

void UScrubbyPuppetBehaviorComponent::BeginPlay()
{
	Super::BeginPlay();

	if (HasOwnerAuthority())
	{
		if (UWorld* World = GetWorld())
		{
			PhaseStartTime = World->GetTimeSeconds();
			World->GetTimerManager().SetTimer(
				LogicTimerHandle,
				this,
				&UScrubbyPuppetBehaviorComponent::TickPuppetServer,
				0.05f,
				true);
		}
	}
}

void UScrubbyPuppetBehaviorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseLocalPlayerQTELock();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LogicTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void UScrubbyPuppetBehaviorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bLocalInputLocked || !SkillCheckState.bActive || !IsValid(SkillCheckState.TargetPawn) || !SkillCheckState.TargetPawn->IsLocallyControlled())
	{
		ReleaseLocalPlayerQTELock();
		return;
	}

	APlayerController* PC = LockedLocalPC.Get();
	const AActor* OwnerActor = GetOwner();
	if (!PC || !OwnerActor)
	{
		ReleaseLocalPlayerQTELock();
		return;
	}

	const FVector EyeLoc = SkillCheckState.TargetPawn->GetPawnViewLocation();
	const FVector FocusLoc = OwnerActor->GetActorLocation() + FVector(0.0f, 0.0f, ForceFacePuppetFocusHeightOffset);
	FRotator DesiredRot = (FocusLoc - EyeLoc).Rotation();
	DesiredRot.Pitch = FMath::ClampAngle(DesiredRot.Pitch, -60.0f, 60.0f);
	DesiredRot.Roll = 0.0f;

	const FRotator SmoothedRot = FMath::RInterpTo(PC->GetControlRotation(), DesiredRot, DeltaTime, ForceFaceTurnSpeed);
	PC->SetControlRotation(SmoothedRot);
}

void UScrubbyPuppetBehaviorComponent::OnGhostCountered()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	if (SkillCheckState.bActive)
	{
		ServerCancelTugOfWar();
	}

	if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
	{
		Ghost->StunGhost();
	}
	SetPuppetPhaseOnServer(EScrubbyPuppetPhase::RetreatCooldown, false);
}

void UScrubbyPuppetBehaviorComponent::OnGhostStunned(float /*Duration*/)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	StunPauseStartTime = Now;
	LastMoveTarget.Reset();
	SetPlayingAttackStrikeOnServer(false);

	if (SkillCheckState.bActive)
	{
		ServerCancelTugOfWar();
	}

	if (PuppetPhase == EScrubbyPuppetPhase::Reaching)
	{
		UnwatchedStartTime = -1.0;
		SetPuppetPhaseOnServer(EScrubbyPuppetPhase::IdleFrozen, false);
	}
}

void UScrubbyPuppetBehaviorComponent::OnGhostStunEnded()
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
		StunPauseStartTime = -1.0;
	}

	if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
	{
		SyncGhostStateToPuppetPhase(Ghost, PuppetPhase);
	}
}

bool UScrubbyPuppetBehaviorComponent::OnGhostPushedByChant(FVector /*PushDirection*/, float /*PushDistanceCm*/, bool bInterruptTelegraph)
{
	if (!HasOwnerAuthority())
	{
		return false;
	}

	const bool bInTelegraphOrTug = (PuppetPhase == EScrubbyPuppetPhase::Reaching || PuppetPhase == EScrubbyPuppetPhase::TugOfWar);
	if (bInterruptTelegraph && bInTelegraphOrTug)
	{
		if (SkillCheckState.bActive)
		{
			ServerCancelTugOfWar();
		}
		if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
		{
			Ghost->StunGhost();
		}
		SetPuppetPhaseOnServer(EScrubbyPuppetPhase::RetreatCooldown);
		return true;
	}

	return false;
}

void UScrubbyPuppetBehaviorComponent::OnChaosDirectorStimulus(FVector /*TargetLocation*/, AActor* TargetActor, bool /*bUrgent*/)
{
	if (!HasOwnerAuthority() || PuppetPhase != EScrubbyPuppetPhase::IdleFrozen)
	{
		return;
	}

	if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
	{
		if (IsValidAliveTarget(TargetActor))
		{
			Ghost->SetCurrentTarget(TargetActor);
		}
	}
}

bool UScrubbyPuppetBehaviorComponent::ServerSubmitSkillCheckInput(APawn* SubmittingPawn)
{
	if (!HasOwnerAuthority() || !SkillCheckState.bActive || SubmittingPawn != ActiveTugTarget.Get())
	{
		return false;
	}

	const bool bInsideZone = (SkillCheckState.CursorPosition >= SkillCheckState.ZoneStart && SkillCheckState.CursorPosition <= SkillCheckState.ZoneEnd);
	ResolveTugOfWar(bInsideZone, !bInsideZone);
	return true;
}

void UScrubbyPuppetBehaviorComponent::ServerCancelTugOfWar()
{
	if (!HasOwnerAuthority() || !SkillCheckState.bActive)
	{
		return;
	}

	ResolveTugOfWar(true, false);
}

void UScrubbyPuppetBehaviorComponent::TickPuppetServer()
{
	AScrubbyGhostCharacter* Ghost = GetOwningGhost();
	AAIController* AI = GetOwningAIController();
	UWorld* World = GetWorld();
	if (!HasOwnerAuthority() || !Ghost || !World)
	{
		return;
	}

	if (Ghost->GetCurrentGhostState() == EScrubbyGhostState::Disabled || Ghost->GetCurrentGhostState() == EScrubbyGhostState::Stunned)
	{
		if (SkillCheckState.bActive)
		{
			ServerCancelTugOfWar();
		}
		return;
	}

	if (Ghost->IsInKnockbackStagger())
	{
		LastMoveTarget.Reset();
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
	const UGazeDetectionComponent* GazeComp = Ghost->FindComponentByClass<UGazeDetectionComponent>();
	const bool bWatched = GazeComp ? GazeComp->IsBeingWatched() : false;

	switch (PuppetPhase)
	{
	case EScrubbyPuppetPhase::IdleFrozen:
	{
		if (AI)
		{
			AI->StopMovement();
		}

		if (bWatched)
		{
			UnwatchedStartTime = -1.0;
			return;
		}

		if (UnwatchedStartTime < 0.0)
		{
			UnwatchedStartTime = Now;
			return;
		}

		if ((Now - UnwatchedStartTime) >= static_cast<double>(UnwatchedDelaySeconds))
		{
			if (APawn* TargetPawn = FindBestToolHolderTarget())
			{
				Ghost->SetCurrentTarget(TargetPawn);
				SetPuppetPhaseOnServer(EScrubbyPuppetPhase::Stalking);
			}
		}
		return;
	}

	case EScrubbyPuppetPhase::Stalking:
	{
		if (bWatched)
		{
			if (AI)
			{
				AI->StopMovement();
				AI->ClearFocus(EAIFocusPriority::Gameplay);
			}
			LastMoveTarget.Reset();
			return;
		}

		APawn* TargetPawn = Cast<APawn>(Ghost->GetCurrentTarget());
		if (!IsValidAliveTarget(TargetPawn))
		{
			TargetPawn = FindBestToolHolderTarget();
			Ghost->SetCurrentTarget(TargetPawn);
		}

		if (!TargetPawn)
		{
			SetPuppetPhaseOnServer(EScrubbyPuppetPhase::IdleFrozen);
			return;
		}

		if (Ghost->HasTerritoryBound() && !Ghost->IsPointInsideTerritory(TargetPawn->GetActorLocation()))
		{
			if (APawn* InTerritoryTarget = FindBestToolHolderTarget())
			{
				TargetPawn = InTerritoryTarget;
				Ghost->SetCurrentTarget(TargetPawn);
			}
			else if (FVector::DistSquared(Ghost->GetActorLocation(), TargetPawn->GetActorLocation()) > FMath::Square(Ghost->GetLoseSightRadius()))
			{
				Ghost->SetCurrentTarget(nullptr);
				if (AI)
				{
					AI->StopMovement();
					AI->ClearFocus(EAIFocusPriority::Gameplay);
				}
				UnwatchedStartTime = -1.0;
				SetPuppetPhaseOnServer(EScrubbyPuppetPhase::IdleFrozen);
				return;
			}
		}

		if (AI)
		{
			AI->SetFocus(TargetPawn);
			RequestMoveToActorIfNeeded(
				AI,
				TargetPawn,
				FMath::Max(45.0f, ReachTriggerDistance * 0.65f),
				LastMoveTarget,
				LastMoveTargetLocation);
		}

		const bool bTargetInsideTerritory = !Ghost->HasTerritoryBound() || Ghost->IsPointInsideTerritory(TargetPawn->GetActorLocation());
		if (bTargetInsideTerritory && FVector::DistSquared(Ghost->GetActorLocation(), TargetPawn->GetActorLocation()) <= FMath::Square(ReachTriggerDistance))
		{
			if (AI)
			{
				AI->StopMovement();
			}
			LastMoveTarget.Reset();
			SetPuppetPhaseOnServer(EScrubbyPuppetPhase::Reaching);
		}
		return;
	}

	case EScrubbyPuppetPhase::Reaching:
	{
		// Teammate gaze freezes reaching only before TugOfWar starts.
		if (bWatched)
		{
			if (AI)
			{
				AI->StopMovement();
				AI->ClearFocus(EAIFocusPriority::Gameplay);
			}
			bWatchedDuringReach = true;
			PhaseStartTime = Now;
			return;
		}

		if (bWatchedDuringReach)
		{
			bWatchedDuringReach = false;
			SetPuppetPhaseOnServer(EScrubbyPuppetPhase::Stalking);
			return;
		}

		if (AI)
		{
			AI->StopMovement();
			if (IsValidAliveTarget(Cast<APawn>(Ghost->GetCurrentTarget())))
			{
				AI->SetFocus(Ghost->GetCurrentTarget());
			}
		}

		APawn* TargetPawn = Cast<APawn>(Ghost->GetCurrentTarget());
		if (!IsValidAliveTarget(TargetPawn))
		{
			SetPuppetPhaseOnServer(EScrubbyPuppetPhase::RetreatCooldown);
			return;
		}

		if (Ghost->HasTerritoryBound() && !Ghost->IsPointInsideTerritory(TargetPawn->GetActorLocation()))
		{
			SetPuppetPhaseOnServer(EScrubbyPuppetPhase::Stalking);
			return;
		}

		if ((Now - PhaseStartTime) >= static_cast<double>(ReachTelegraphDuration))
		{
			if (bEnableTugSkillCheck)
			{
				StartTugOfWar(TargetPawn);
			}
			else
			{
				StartDirectAttack(TargetPawn);
			}
		}
		return;
	}

	case EScrubbyPuppetPhase::TugOfWar:
	{
		if (bPlayingAttackStrike)
		{
			if (AI)
			{
				AI->StopMovement();
			}

			if ((Now - PhaseStartTime) >= static_cast<double>(DirectAttackDuration))
			{
				SetPlayingAttackStrikeOnServer(false);
				SetPuppetPhaseOnServer(EScrubbyPuppetPhase::RetreatCooldown);
			}
			return;
		}

		if (!bEnableTugSkillCheck)
		{
			SetPuppetPhaseOnServer(EScrubbyPuppetPhase::RetreatCooldown);
			return;
		}
		// Teammate looking does NOT win or pause Tug-of-War (GDD §08).
		APawn* TargetPawn = ActiveTugTarget.Get();
		if (!IsValidAliveTarget(TargetPawn))
		{
			ServerCancelTugOfWar();
			return;
		}

		if (AI)
		{
			AI->StopMovement();
			AI->SetFocus(TargetPawn);
		}

		const float Delta = 0.05f;
		SkillCheckState.CursorPosition += SkillCheckCursorDir * SkillCheckCursorSpeed * Delta;
		if (SkillCheckState.CursorPosition >= 1.0f)
		{
			SkillCheckState.CursorPosition = 1.0f;
			SkillCheckCursorDir = -1.0f;
		}
		else if (SkillCheckState.CursorPosition <= 0.0f)
		{
			SkillCheckState.CursorPosition = 0.0f;
			SkillCheckCursorDir = 1.0f;
		}

		SkillCheckState.TimeRemaining = FMath::Max(0.0f, SkillCheckState.TimeRemaining - Delta);
		OnRep_SkillCheckState();

		if (SkillCheckState.TimeRemaining <= 0.0f)
		{
			ResolveTugOfWar(false, true);
		}
		return;
	}

	case EScrubbyPuppetPhase::RetreatCooldown:
	{
		if (AI)
		{
			AI->StopMovement();
		}

		if ((Now - PhaseStartTime) >= static_cast<double>(RetreatCooldownDuration))
		{
			UnwatchedStartTime = -1.0;
			SetPuppetPhaseOnServer(EScrubbyPuppetPhase::IdleFrozen);
		}
		return;
	}
	}
}

void UScrubbyPuppetBehaviorComponent::SetPuppetPhaseOnServer(EScrubbyPuppetPhase NewPhase, bool bSyncGhostState)
{
	if (!HasOwnerAuthority() || PuppetPhase == NewPhase)
	{
		return;
	}

	const EScrubbyPuppetPhase OldPhase = PuppetPhase;
	PuppetPhase = NewPhase;
	PhaseStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	LastMoveTarget.Reset();
	bWatchedDuringReach = false;

	if (NewPhase != EScrubbyPuppetPhase::TugOfWar && bPlayingAttackStrike)
	{
		SetPlayingAttackStrikeOnServer(false);
	}

	if (bSyncGhostState)
	{
		if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
		{
			SyncGhostStateToPuppetPhase(Ghost, NewPhase);
		}
	}

	OnRep_PuppetPhase(OldPhase);
}

void UScrubbyPuppetBehaviorComponent::SyncGhostStateToPuppetPhase(AScrubbyGhostCharacter* Ghost, EScrubbyPuppetPhase Phase) const
{
	if (!Ghost)
	{
		return;
	}

	switch (Phase)
	{
	case EScrubbyPuppetPhase::IdleFrozen:
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::None);
		Ghost->SetGhostState(EScrubbyGhostState::Idle);
		break;
	case EScrubbyPuppetPhase::Stalking:
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::None);
		Ghost->SetGhostState(EScrubbyGhostState::Chasing);
		break;
	case EScrubbyPuppetPhase::Reaching:
		Ghost->SetGhostState(EScrubbyGhostState::Attack);
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Warning);
		break;
	case EScrubbyPuppetPhase::TugOfWar:
		Ghost->SetGhostState(EScrubbyGhostState::Attack);
		Ghost->SetAttackPhase(bPlayingAttackStrike ? EScrubbyGhostAttackPhase::Hit : EScrubbyGhostAttackPhase::Warning);
		break;
	case EScrubbyPuppetPhase::RetreatCooldown:
		Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Recovery);
		Ghost->SetGhostState(EScrubbyGhostState::Roaming);
		break;
	}
}

APawn* UScrubbyPuppetBehaviorComponent::FindBestToolHolderTarget() const
{
	const AScrubbyGhostCharacter* Ghost = GetOwningGhost();
	const UWorld* World = GetWorld();
	if (!Ghost || !World)
	{
		return nullptr;
	}

	APawn* BestToolHolder = nullptr;
	float BestToolDistSq = MAX_flt;
	APawn* FallbackPawn = nullptr;
	float FallbackDistSq = MAX_flt;

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* Candidate = PC ? PC->GetPawn() : nullptr;
		if (!IsValidAliveTarget(Candidate))
		{
			continue;
		}

		if (Ghost->HasTerritoryBound() && !Ghost->IsPointInsideTerritory(Candidate->GetActorLocation()))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(Ghost->GetActorLocation(), Candidate->GetActorLocation());
		bool bHoldsTool = false;
		if (const UScrubbyGrabSyncComponent* GrabComp = Candidate->FindComponentByClass<UScrubbyGrabSyncComponent>())
		{
			auto CheckHand = [](const FScrubbyHandSyncState& Hand) -> bool
			{
				return Hand.IsHolding() && IsValid(Hand.HeldActor) && Hand.HeldActor->FindComponentByClass<UScrubbyCleaningToolComponent>() != nullptr;
			};
			bHoldsTool = CheckHand(GrabComp->GetHandState(EScrubbyHandSide::Left))
				|| CheckHand(GrabComp->GetHandState(EScrubbyHandSide::Right));
		}

		if (bHoldsTool && DistSq < BestToolDistSq)
		{
			BestToolDistSq = DistSq;
			BestToolHolder = Candidate;
		}
		else if (DistSq < FallbackDistSq)
		{
			FallbackDistSq = DistSq;
			FallbackPawn = Candidate;
		}
	}

	return BestToolHolder ? BestToolHolder : FallbackPawn;
}

void UScrubbyPuppetBehaviorComponent::StartDirectAttack(APawn* TargetPawn)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	SetPlayingAttackStrikeOnServer(true);
	SetPuppetPhaseOnServer(EScrubbyPuppetPhase::TugOfWar);

	if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
	{
		if (IsValid(TargetPawn))
		{
			Ghost->ApplyAttackHitToTarget(TargetPawn);
		}
	}
}

void UScrubbyPuppetBehaviorComponent::StartTugOfWar(APawn* TargetPawn)
{
	if (!HasOwnerAuthority() || !IsValid(TargetPawn))
	{
		SetPuppetPhaseOnServer(EScrubbyPuppetPhase::RetreatCooldown);
		return;
	}

	SetPlayingAttackStrikeOnServer(false);
	ActiveTugTarget = TargetPawn;
	const float ZoneWidth = IsSoloSession() ? SoloZoneWidth : CoopZoneWidth;
	const float Center = FMath::FRandRange(0.25f, 0.75f);

	SkillCheckState.bActive = true;
	SkillCheckState.TargetPawn = TargetPawn;
	SkillCheckState.CursorPosition = 0.0f;
	SkillCheckState.ZoneStart = FMath::Clamp(Center - (ZoneWidth * 0.5f), 0.05f, 0.90f);
	SkillCheckState.ZoneEnd = FMath::Clamp(SkillCheckState.ZoneStart + ZoneWidth, SkillCheckState.ZoneStart + 0.05f, 0.95f);
	SkillCheckState.TimeRemaining = SkillCheckDuration;
	SkillCheckCursorDir = 1.0f;

	SetPuppetPhaseOnServer(EScrubbyPuppetPhase::TugOfWar);
	OnRep_SkillCheckState();
}

void UScrubbyPuppetBehaviorComponent::ResolveTugOfWar(bool bPlayerWon, bool bApplyLossPenalty)
{
	APawn* TargetPawn = ActiveTugTarget.Get();
	ActiveTugTarget.Reset();

	SkillCheckState.bActive = false;
	SkillCheckState.TargetPawn = nullptr;
	SkillCheckState.TimeRemaining = 0.0f;
	OnRep_SkillCheckState();

	if (!bPlayerWon && bApplyLossPenalty && IsValid(TargetPawn))
	{
		if (UScrubbyGrabSyncComponent* GrabComp = TargetPawn->FindComponentByClass<UScrubbyGrabSyncComponent>())
		{
			GrabComp->ForceDropAll();
		}

		if (UScrubbyDurabilityComponent* DurabilityComp = TargetPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
		{
			DurabilityComp->ServerApplyDurabilityLoss(1, GetOwner());
		}

		if (AScrubbyPlayerBase* PlayerBase = Cast<AScrubbyPlayerBase>(TargetPawn))
		{
			const AActor* OwnerActor = GetOwner();
			const FVector AwayDir = OwnerActor
				? (PlayerBase->GetActorLocation() - OwnerActor->GetActorLocation()).GetSafeNormal2D()
				: -PlayerBase->GetActorForwardVector();
			PlayerBase->LaunchCharacter((AwayDir * TugLossKnockbackSpeed) + FVector(0.0f, 0.0f, 120.0f), false, false);
		}
	}

	Multicast_OnTugResolved(TargetPawn, bPlayerWon);

	if (!bPlayerWon && bApplyLossPenalty)
	{
		PhaseStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		SetPlayingAttackStrikeOnServer(true);
		if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
		{
			Ghost->SetGhostState(EScrubbyGhostState::Attack);
			Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::Hit);
		}
		return;
	}

	SetPlayingAttackStrikeOnServer(false);

	if (bPlayerWon)
	{
		if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
		{
			if (Ghost->GetCurrentGhostState() != EScrubbyGhostState::Stunned)
			{
				Ghost->SetAttackPhase(EScrubbyGhostAttackPhase::None);
				Ghost->StunGhost();
			}
		}
		SetPuppetPhaseOnServer(EScrubbyPuppetPhase::RetreatCooldown, false);
		return;
	}

	SetPuppetPhaseOnServer(EScrubbyPuppetPhase::RetreatCooldown);
}

bool UScrubbyPuppetBehaviorComponent::IsSoloSession() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	return GS ? (GS->PlayerArray.Num() <= 1) : true;
}

void UScrubbyPuppetBehaviorComponent::OnRep_PuppetPhase(EScrubbyPuppetPhase OldPhase)
{
	if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
	{
		Ghost->RefreshGazeFreezeVisuals();
	}

	OnPuppetPhaseChanged.Broadcast(PuppetPhase, OldPhase);
}

void UScrubbyPuppetBehaviorComponent::OnRep_SkillCheckState()
{
	UpdateLocalPlayerQTELock();
	DrawDebugQTEOnScreen();
	OnSkillCheckUpdated.Broadcast(SkillCheckState);
}

void UScrubbyPuppetBehaviorComponent::OnRep_PlayingAttackStrike()
{
	if (AScrubbyGhostCharacter* Ghost = GetOwningGhost())
	{
		Ghost->RefreshGazeFreezeVisuals();
	}
}

void UScrubbyPuppetBehaviorComponent::SetPlayingAttackStrikeOnServer(bool bNewPlaying)
{
	if (!HasOwnerAuthority() || bPlayingAttackStrike == bNewPlaying)
	{
		return;
	}

	bPlayingAttackStrike = bNewPlaying;
	OnRep_PlayingAttackStrike();
}

void UScrubbyPuppetBehaviorComponent::UpdateLocalPlayerQTELock()
{
	const bool bShouldLock = bForceTargetFacePuppetDuringQTE
		&& SkillCheckState.bActive
		&& IsValid(SkillCheckState.TargetPawn)
		&& SkillCheckState.TargetPawn->IsLocallyControlled();

	if (!bShouldLock)
	{
		ReleaseLocalPlayerQTELock();
		return;
	}

	APlayerController* TargetPC = Cast<APlayerController>(SkillCheckState.TargetPawn->GetController());
	if (!TargetPC)
	{
		ReleaseLocalPlayerQTELock();
		return;
	}

	if (bLocalInputLocked && LockedLocalPC.Get() == TargetPC)
	{
		SetComponentTickEnabled(true);
		return;
	}

	if (bLocalInputLocked && LockedLocalPC.Get() != TargetPC)
	{
		ReleaseLocalPlayerQTELock();
	}

	TargetPC->SetIgnoreMoveInput(true);
	TargetPC->SetIgnoreLookInput(true);
	LockedLocalPC = TargetPC;
	bLocalInputLocked = true;
	SetComponentTickEnabled(true);
}

void UScrubbyPuppetBehaviorComponent::ReleaseLocalPlayerQTELock()
{
	if (bLocalInputLocked)
	{
		if (APlayerController* PC = LockedLocalPC.Get())
		{
			PC->SetIgnoreMoveInput(false);
			PC->SetIgnoreLookInput(false);
		}
		LockedLocalPC.Reset();
		bLocalInputLocked = false;
	}

	SetComponentTickEnabled(false);
}

void UScrubbyPuppetBehaviorComponent::DrawDebugQTEOnScreen() const
{
#if !UE_BUILD_SHIPPING
	if (!bShowDebugQTEOnScreen || !GEngine)
	{
		return;
	}

	if (!SkillCheckState.bActive || !IsValid(SkillCheckState.TargetPawn) || !SkillCheckState.TargetPawn->IsLocallyControlled())
	{
		return;
	}

	constexpr int32 BarWidth = 20;
	const int32 CursorIdx = FMath::Clamp(FMath::RoundToInt(SkillCheckState.CursorPosition * (BarWidth - 1)), 0, BarWidth - 1);
	const int32 ZoneStartIdx = FMath::Clamp(FMath::FloorToInt(SkillCheckState.ZoneStart * (BarWidth - 1)), 0, BarWidth - 1);
	const int32 ZoneEndIdx = FMath::Clamp(FMath::CeilToInt(SkillCheckState.ZoneEnd * (BarWidth - 1)), 0, BarWidth - 1);

	FString Bar;
	Bar.Reserve(BarWidth);
	for (int32 i = 0; i < BarWidth; ++i)
	{
		if (i == CursorIdx)
		{
			Bar.AppendChar(TEXT('|'));
		}
		else if (i >= ZoneStartIdx && i <= ZoneEndIdx)
		{
			Bar.AppendChar(TEXT('='));
		}
		else
		{
			Bar.AppendChar(TEXT('-'));
		}
	}

	const uint64 MsgKey = static_cast<uint64>(GetUniqueID()) + 910000ULL;
	const FString Msg = FString::Printf(
		TEXT("PUPPET QTE [%s] %.1fs - Press QTE Key!"),
		*Bar,
		SkillCheckState.TimeRemaining);
	GEngine->AddOnScreenDebugMessage(MsgKey, 0.25f, FColor::Yellow, Msg);
#endif
}

void UScrubbyPuppetBehaviorComponent::Multicast_OnTugResolved_Implementation(APawn* TargetPawn, bool bPlayerWon)
{
	OnTugResolved.Broadcast(TargetPawn, bPlayerWon);
}
