// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/ScrubbyGhostCharacter.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Perception/AISense_Hearing.h"
#include "Systems/AI/GazeDetectionComponent.h"
#include "Systems/AI/ScrubbyGhostAIController.h"
#include "Systems/AI/ScrubbyGhostBehaviorBase.h"
#include "Systems/AI/ScrubbyGhostTerritoryVolume.h"
#include "Systems/Cleaning/ScrubbyCleaningToolComponent.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"

FOnScrubbyGlobalGhostNoiseReported AScrubbyGhostCharacter::OnGlobalGhostNoiseReported;

AScrubbyGhostCharacter::AScrubbyGhostCharacter()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);

	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AScrubbyGhostAIController::StaticClass();

	bUseControllerRotationYaw = false;
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->RotationRate = FRotator(0.0, 420.0, 0.0);
		MoveComp->MaxWalkSpeed = 220.0f;
	}

	ApplyGhostPhysicsPropCollisionRules();
}

void AScrubbyGhostCharacter::BeginPlay()
{
	Super::BeginPlay();

	ApplyGhostPhysicsPropCollisionRules();

	if (HasAuthority())
	{
		if (bStartDisabled)
		{
			CurrentGhostState = EScrubbyGhostState::Disabled;
			CachedPreviousState = EScrubbyGhostState::Disabled;
			OnRep_GhostState();

			if (InitialAppearDelay > 0.0f)
			{
				if (UWorld* World = GetWorld())
				{
					World->GetTimerManager().SetTimer(
						DisableAutoAppearTimerHandle,
						this,
						&AScrubbyGhostCharacter::AppearGhost,
						InitialAppearDelay,
						false);
				}
			}
		}
		else
		{
			ApplyMovementSpeedForState(CurrentGhostState);
		}
	}
	else if (CurrentGhostState == EScrubbyGhostState::Disabled)
	{
		ApplyDisabledStateVisuals(true);
	}
}

void AScrubbyGhostCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DisableAutoAppearTimerHandle);
		World->GetTimerManager().ClearTimer(StunRecoveryTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void AScrubbyGhostCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyGhostCharacter, CurrentGhostState);
	DOREPLIFETIME(AScrubbyGhostCharacter, CurrentAttackPhase);
	DOREPLIFETIME(AScrubbyGhostCharacter, CurrentTarget);
}

void AScrubbyGhostCharacter::SetGhostState(EScrubbyGhostState NewState)
{
	if (!HasAuthority() || CurrentGhostState == NewState)
	{
		return;
	}

	CurrentGhostState = NewState;
	ApplyMovementSpeedForState(NewState);

	// Listen server does not automatically invoke OnRep_ on local property changes.
	OnRep_GhostState();
}

void AScrubbyGhostCharacter::SetAttackPhase(EScrubbyGhostAttackPhase NewPhase)
{
	if (!HasAuthority() || CurrentAttackPhase == NewPhase)
	{
		return;
	}

	CurrentAttackPhase = NewPhase;
	OnRep_AttackPhase();
}

void AScrubbyGhostCharacter::SetCurrentTarget(AActor* NewTarget)
{
	if (!HasAuthority())
	{
		return;
	}

	CurrentTarget = NewTarget;
}

void AScrubbyGhostCharacter::AppearGhost()
{
	if (!HasAuthority())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DisableAutoAppearTimerHandle);
		World->GetTimerManager().ClearTimer(StunRecoveryTimerHandle);
	}

	if (CurrentGhostState == EScrubbyGhostState::Disabled)
	{
		LastBonkStunTime = -1000.0;
		LastBonkKnockbackTime = -1000.0;
		KnockbackStaggerEndTime = 0.0;
		SetAttackPhase(EScrubbyGhostAttackPhase::None);
		SetGhostState(EScrubbyGhostState::Appear);
	}
}

void AScrubbyGhostCharacter::DisableGhost(float OverrideDuration)
{
	if (!HasAuthority())
	{
		return;
	}

	const float DefaultDur = GhostConfig ? GhostConfig->DefaultDisableDuration : 20.0f;
	const float EffectiveDuration = (OverrideDuration >= 0.0f) ? OverrideDuration : DefaultDur;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DisableAutoAppearTimerHandle);
		World->GetTimerManager().ClearTimer(StunRecoveryTimerHandle);
		if (EffectiveDuration > 0.0f)
		{
			World->GetTimerManager().SetTimer(
				DisableAutoAppearTimerHandle,
				this,
				&AScrubbyGhostCharacter::AppearGhost,
				EffectiveDuration,
				false);
		}
	}

	const bool bResetJumpScare = GhostConfig ? GhostConfig->bResetJumpScareOnDisable : true;
	if (bResetJumpScare)
	{
		JumpScaredTargets.Empty();
	}

	LastBonkStunTime = -1000.0;
	LastBonkKnockbackTime = -1000.0;
	KnockbackStaggerEndTime = 0.0;
	SetCurrentTarget(nullptr);
	SetAttackPhase(EScrubbyGhostAttackPhase::None);
	SetGhostState(EScrubbyGhostState::Disabled);
	Multicast_OnGhostDisabled(EffectiveDuration);
}

bool AScrubbyGhostCharacter::StunGhost(float OverrideDuration)
{
	if (!HasAuthority() || CurrentGhostState == EScrubbyGhostState::Disabled)
	{
		return false;
	}

	if (CurrentGhostState == EScrubbyGhostState::Attack)
	{
		const bool bAllowWarning = GhostConfig ? GhostConfig->bCanStunDuringWarning : true;
		const bool bAllowHit = GhostConfig ? GhostConfig->bCanStunDuringHit : false;
		const bool bAllowRecovery = GhostConfig ? GhostConfig->bCanStunDuringRecovery : true;

		if ((CurrentAttackPhase == EScrubbyGhostAttackPhase::Warning && !bAllowWarning) ||
			(CurrentAttackPhase == EScrubbyGhostAttackPhase::Hit && !bAllowHit) ||
			(CurrentAttackPhase == EScrubbyGhostAttackPhase::Recovery && !bAllowRecovery))
		{
			return false;
		}
	}

	const float DefaultStun = GhostConfig ? GhostConfig->StunDuration : 0.8f;
	const float EffectiveDuration = (OverrideDuration >= 0.0f) ? OverrideDuration : DefaultStun;
	if (EffectiveDuration <= 0.0f)
	{
		return false;
	}

	if (UWorld* World = GetWorld())
	{
		StunEndTime = World->GetTimeSeconds() + EffectiveDuration;
		World->GetTimerManager().ClearTimer(StunRecoveryTimerHandle);
		World->GetTimerManager().SetTimer(
			StunRecoveryTimerHandle,
			this,
			&AScrubbyGhostCharacter::HandleStunDurationFinished,
			EffectiveDuration,
			false);
	}

	SetAttackPhase(EScrubbyGhostAttackPhase::None);
	SetGhostState(EScrubbyGhostState::Stunned);
	Multicast_OnGhostStunned(EffectiveDuration);

	if (UScrubbyGhostBehaviorBase* BehaviorComp = FindComponentByClass<UScrubbyGhostBehaviorBase>())
	{
		BehaviorComp->OnGhostStunned(EffectiveDuration);
	}
	return true;
}

bool AScrubbyGhostCharacter::IsInCounterWindow() const
{
	if (const UScrubbyGhostBehaviorBase* BehaviorComp = FindComponentByClass<UScrubbyGhostBehaviorBase>())
	{
		if (BehaviorComp->HandlesCustomAI())
		{
			return BehaviorComp->IsInCustomCounterWindow();
		}
	}

	if (CurrentGhostState != EScrubbyGhostState::Attack)
	{
		return false;
	}

	const bool bAllowWarning = GhostConfig ? GhostConfig->bCanStunDuringWarning : true;
	const bool bAllowRecovery = GhostConfig ? GhostConfig->bCanStunDuringRecovery : true;
	return (CurrentAttackPhase == EScrubbyGhostAttackPhase::Warning && bAllowWarning)
		|| (CurrentAttackPhase == EScrubbyGhostAttackPhase::Recovery && bAllowRecovery);
}

bool AScrubbyGhostCharacter::CanInterruptRevivalRitual() const
{
	if (CurrentGhostState == EScrubbyGhostState::Disabled || CurrentGhostState == EScrubbyGhostState::Stunned)
	{
		return false;
	}

	if (const UScrubbyGhostBehaviorBase* BehaviorComp = FindComponentByClass<UScrubbyGhostBehaviorBase>())
	{
		return BehaviorComp->CanInterruptRevivalRitual();
	}

	return true;
}

bool AScrubbyGhostCharacter::HasCustomBehaviorController() const
{
	const UScrubbyGhostBehaviorBase* BehaviorComp = FindComponentByClass<UScrubbyGhostBehaviorBase>();
	return BehaviorComp && BehaviorComp->HandlesCustomAI();
}

bool AScrubbyGhostCharacter::TryPushStaggerGhost(FVector PushDirection, float PushDistanceCm, bool bInterruptTelegraph)
{
	if (!HasAuthority() || CurrentGhostState == EScrubbyGhostState::Disabled)
	{
		return false;
	}

	FVector Dir = PushDirection;
	Dir.Z = 0.0f;
	if (!Dir.Normalize())
	{
		Dir = -GetActorForwardVector();
		Dir.Z = 0.0f;
		Dir.Normalize();
	}

	// Convert target push distance (200..500 cm) to horizontal launch speed.
	const float LaunchSpeed = FMath::Clamp(PushDistanceCm * 2.4f, 350.0f, 1250.0f);
	LaunchCharacter((Dir * LaunchSpeed) + FVector(0.0f, 0.0f, 90.0f), true, false);

	bool bInterrupted = false;
	if (UScrubbyGhostBehaviorBase* BehaviorComp = FindComponentByClass<UScrubbyGhostBehaviorBase>())
	{
		if (BehaviorComp->HandlesCustomAI())
		{
			bInterrupted = BehaviorComp->OnGhostPushedByChant(Dir, PushDistanceCm, bInterruptTelegraph);
			return bInterrupted;
		}
	}

	if (bInterruptTelegraph && CurrentGhostState == EScrubbyGhostState::Attack && CurrentAttackPhase == EScrubbyGhostAttackPhase::Warning)
	{
		bInterrupted = StunGhost();
	}

	return bInterrupted;
}

void AScrubbyGhostCharacter::HandleStunDurationFinished()
{
	if (!HasAuthority() || CurrentGhostState != EScrubbyGhostState::Stunned)
	{
		return;
	}

	if (UScrubbyGhostBehaviorBase* BehaviorComp = FindComponentByClass<UScrubbyGhostBehaviorBase>())
	{
		BehaviorComp->OnGhostStunEnded();
	}

	if (CurrentGhostState == EScrubbyGhostState::Stunned)
	{
		SetGhostState(IsValid(CurrentTarget) ? EScrubbyGhostState::Chasing : EScrubbyGhostState::Roaming);
	}
}

bool AScrubbyGhostCharacter::CanJumpScareTarget(AActor* TargetPlayer) const
{
	if (!IsValid(TargetPlayer))
	{
		return false;
	}

	const EScrubbyJumpScareMode Mode = GhostConfig ? GhostConfig->JumpScareMode : EScrubbyJumpScareMode::OncePerPlayer;
	if (Mode == EScrubbyJumpScareMode::Disabled)
	{
		return false;
	}

	const double* LastScareTime = JumpScaredTargets.Find(TargetPlayer);
	if (!LastScareTime)
	{
		return true;
	}

	if (Mode == EScrubbyJumpScareMode::OncePerPlayer)
	{
		return false;
	}

	const float Cooldown = GhostConfig ? GhostConfig->JumpScareCooldownDuration : 45.0f;
	const double CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	return (CurrentTime - *LastScareTime) >= Cooldown;
}

bool AScrubbyGhostCharacter::TryTriggerJumpScare(AActor* TargetPlayer)
{
	if (!HasAuthority() || !CanJumpScareTarget(TargetPlayer))
	{
		return false;
	}

	const double CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	JumpScaredTargets.Add(TargetPlayer, CurrentTime);

	const float ScareDamage = GhostConfig ? GhostConfig->JumpScareDamage : 0.0f;
	if (ScareDamage > 0.0f)
	{
		UGameplayStatics::ApplyDamage(
			TargetPlayer,
			ScareDamage,
			GetController(),
			this,
			nullptr);
	}

	Multicast_OnJumpScare(TargetPlayer);
	return true;
}

float AScrubbyGhostCharacter::ApplyAttackHitToTarget(AActor* TargetPlayer)
{
	if (!HasAuthority() || !IsValid(TargetPlayer))
	{
		return 0.0f;
	}

	const float Reach = GetAttackRange() * 1.25f;
	if (FVector::DistSquared(GetActorLocation(), TargetPlayer->GetActorLocation()) > FMath::Square(Reach))
	{
		return 0.0f;
	}

	if (!HasMeleeLineOfSightTo(TargetPlayer))
	{
		return 0.0f;
	}

	const float Damage = GhostConfig ? GhostConfig->AttackDamage : 35.0f;
	float AppliedDamage = 0.0f;
	if (Damage > 0.0f)
	{
		AppliedDamage = UGameplayStatics::ApplyDamage(
			TargetPlayer,
			Damage,
			GetController(),
			this,
			nullptr);
	}

	OnGhostAttackHit.Broadcast(TargetPlayer, AppliedDamage);
	BP_OnDealAttackHit(TargetPlayer, AppliedDamage);
	return AppliedDamage;
}

void AScrubbyGhostCharacter::StartAttackCooldown()
{
	if (!HasAuthority())
	{
		return;
	}

	const float Cooldown = GhostConfig ? GhostConfig->AttackCooldownDuration : 7.0f;
	const double CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	AttackCooldownEndTime = CurrentTime + Cooldown;
}

bool AScrubbyGhostCharacter::IsAttackCooldownReady() const
{
	const double CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	return CurrentTime >= AttackCooldownEndTime;
}

bool AScrubbyGhostCharacter::IsInKnockbackStagger() const
{
	const UWorld* World = GetWorld();
	return World && (World->GetTimeSeconds() < KnockbackStaggerEndTime);
}

bool AScrubbyGhostCharacter::HasMeleeLineOfSightTo(const AActor* TargetActor) const
{
	const UWorld* World = GetWorld();
	if (!World || !IsValid(TargetActor))
	{
		return false;
	}

	const FVector TraceStart = GetPawnViewLocation();
	const FVector TraceEnd = TargetActor->GetActorLocation() + FVector(0.0f, 0.0f, 35.0f);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(GhostMeleeLOS), false);
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(TargetActor);

	FHitResult Hit;
	return !World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Params);
}

bool AScrubbyGhostCharacter::ShouldFreezeCurrentState() const
{
	if (!bIsFrozenByGaze)
	{
		return false;
	}

	if (CurrentGhostState == EScrubbyGhostState::Disabled || CurrentGhostState == EScrubbyGhostState::Stunned)
	{
		return false;
	}

	if (const UScrubbyGhostBehaviorBase* BehaviorComp = FindComponentByClass<UScrubbyGhostBehaviorBase>())
	{
		if (BehaviorComp->ShouldBlockGazeFreeze())
		{
			return false;
		}
	}

	if (CurrentGhostState == EScrubbyGhostState::Attack || CurrentGhostState == EScrubbyGhostState::JumpScare)
	{
		if (const UGazeDetectionComponent* GazeComp = FindComponentByClass<UGazeDetectionComponent>())
		{
			return GazeComp->ShouldFreezeDuringAttack();
		}
	}

	return true;
}

void AScrubbyGhostCharacter::HandleGazeFreezeChanged(bool bNowWatched)
{
	bIsFrozenByGaze = bNowWatched;
	RefreshGazeFreezeVisuals();
}

void AScrubbyGhostCharacter::OnRep_GhostState()
{
	const EScrubbyGhostState OldState = CachedPreviousState;
	CachedPreviousState = CurrentGhostState;

	ApplyDisabledStateVisuals(CurrentGhostState == EScrubbyGhostState::Disabled);
	ApplyMovementSpeedForState(CurrentGhostState);
	RefreshGazeFreezeVisuals();

	OnGhostStateChanged.Broadcast(CurrentGhostState, OldState);
	BP_OnGhostStateChanged(CurrentGhostState, OldState);
}

void AScrubbyGhostCharacter::OnRep_AttackPhase()
{
	RefreshGazeFreezeVisuals();
	OnGhostAttackPhaseChanged.Broadcast(CurrentAttackPhase);
	BP_OnAttackPhaseChanged(CurrentAttackPhase);
}

void AScrubbyGhostCharacter::Multicast_OnJumpScare_Implementation(AActor* TargetPlayer)
{
	OnGhostJumpScare.Broadcast(TargetPlayer);
	BP_OnJumpScare(TargetPlayer);
}

void AScrubbyGhostCharacter::Multicast_OnGhostStunned_Implementation(float Duration)
{
	BP_OnGhostStunned(Duration);
}

void AScrubbyGhostCharacter::Multicast_OnGhostDisabled_Implementation(float Duration)
{
	BP_OnGhostDisabled(Duration);
}

void AScrubbyGhostCharacter::Multicast_OnHitByTool_Implementation(FVector_NetQuantize10 ImpactLocation, float SwingSpeed, bool bWasStunned)
{
	BP_OnHitByTool(FVector(ImpactLocation), SwingSpeed, bWasStunned);
}

void AScrubbyGhostCharacter::Multicast_OnBonkImpact_Implementation(FVector_NetQuantize10 ImpactLocation, float SwingSpeed, EScrubbyGhostBonkResult BonkResult)
{
	const FVector Loc(ImpactLocation);
	OnGhostBonkImpact.Broadcast(Loc, SwingSpeed, BonkResult);
	BP_OnBonkImpact(Loc, SwingSpeed, BonkResult);
}

bool AScrubbyGhostCharacter::OnServerToolSwingImpact_Implementation(const FScrubbySwingImpactInfo& ImpactInfo)
{
	if (!HasAuthority() || CurrentGhostState == EScrubbyGhostState::Disabled)
	{
		return false;
	}

	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;

	bool bIsMopLv3 = false;
	if (IsValid(ImpactInfo.SwungActor))
	{
		if (const UScrubbyCleaningToolComponent* ToolComp = ImpactInfo.SwungActor->FindComponentByClass<UScrubbyCleaningToolComponent>())
		{
			bIsMopLv3 = ToolComp->CanMopCounterSwing();
		}
	}

	const bool bToolQualified = bAllowAnyToolStunForTesting || !bRequireMopLv3ForCounterStun || bIsMopLv3;
	const bool bHasStunSpeed = ImpactInfo.SwingSpeed >= GhostBonkMinStunSwingSpeed;
	const bool bInCounterWindow = IsInCounterWindow();
	const bool bIsCounterParry = bToolQualified && bHasStunSpeed && bInCounterWindow;

	const bool bInAttackHitPoise = bIgnoreKnockbackDuringAttackHit
		&& (CurrentGhostState == EScrubbyGhostState::Attack)
		&& (CurrentAttackPhase == EScrubbyGhostAttackPhase::Hit);
	const bool bKnockbackReady = (Now - LastBonkKnockbackTime) >= static_cast<double>(BonkKnockbackCooldownDuration);
	const bool bShouldApplyKnockback = bIsCounterParry || (!bInAttackHitPoise && bKnockbackReady);

	if (bShouldApplyKnockback)
	{
		FVector KnockbackDir = ImpactInfo.SwingVelocity;
		KnockbackDir.Z = 0.0f;
		if (KnockbackDir.IsNearlyZero() && IsValid(ImpactInfo.InstigatorPawn))
		{
			KnockbackDir = GetActorLocation() - ImpactInfo.InstigatorPawn->GetActorLocation();
			KnockbackDir.Z = 0.0f;
		}

		if (KnockbackDir.IsNearlyZero())
		{
			KnockbackDir = -GetActorForwardVector();
			KnockbackDir.Z = 0.0f;
		}
		KnockbackDir.Normalize();

		// Interrupt active AI path-following velocity briefly so knockback launches cleanly.
		if (AAIController* AICon = Cast<AAIController>(GetController()))
		{
			AICon->StopMovement();
		}

		const float SpeedAlpha = FMath::Clamp(ImpactInfo.SwingSpeed / 850.0f, 0.45f, 1.0f);
		const FVector KnockbackVel = (KnockbackDir * (GhostBonkMaxKnockbackSpeed * SpeedAlpha)) + FVector(0.0f, 0.0f, GhostBonkUpwardHopSpeed);
		LaunchCharacter(KnockbackVel, true, true);
		LastBonkKnockbackTime = Now;
		KnockbackStaggerEndTime = Now + static_cast<double>(BonkKnockbackStaggerDuration);
	}

	bool bWasStunned = false;
	if (bToolQualified && bHasStunSpeed)
	{
		if (bInCounterWindow)
		{
			if (UScrubbyGhostBehaviorBase* BehaviorComp = FindComponentByClass<UScrubbyGhostBehaviorBase>())
			{
				if (BehaviorComp->HandlesCustomAI())
				{
					BehaviorComp->OnGhostCountered();
					bWasStunned = true;
				}
				else
				{
					const float BaseStun = GhostConfig ? GhostConfig->StunDuration : 0.8f;
					bWasStunned = StunGhost(BaseStun * FMath::Max(1.0f, CounterWindowStunDurationMultiplier));
				}
			}
			else
			{
				const float BaseStun = GhostConfig ? GhostConfig->StunDuration : 0.8f;
				bWasStunned = StunGhost(BaseStun * FMath::Max(1.0f, CounterWindowStunDurationMultiplier));
			}

			if (bWasStunned)
			{
				LastBonkStunTime = Now;
			}
		}
		else if (bAllowNonCounterMopLv3Stun
			&& CurrentGhostState != EScrubbyGhostState::Stunned
			&& (Now - LastBonkStunTime) >= static_cast<double>(BonkStunCooldownDuration))
		{
			bWasStunned = StunGhost();
			if (bWasStunned)
			{
				LastBonkStunTime = Now;
			}
		}
	}

	const EScrubbyGhostBonkResult BonkResult = bWasStunned
		? EScrubbyGhostBonkResult::Stunned
		: (bShouldApplyKnockback ? EScrubbyGhostBonkResult::KnockedBack : EScrubbyGhostBonkResult::PoiseBlocked);

	Multicast_OnHitByTool(ImpactInfo.ImpactLocation, ImpactInfo.SwingSpeed, bWasStunned);
	Multicast_OnBonkImpact(ImpactInfo.ImpactLocation, ImpactInfo.SwingSpeed, BonkResult);
	return true;
}

void AScrubbyGhostCharacter::ApplyGhostPhysicsPropCollisionRules()
{
	if (!bIgnorePhysicsBodyProps)
	{
		return;
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bEnablePhysicsInteraction = false;
	}

	if (UCapsuleComponent* CapsuleComp = GetCapsuleComponent())
	{
		CapsuleComp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
	}

	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
	}
}

void AScrubbyGhostCharacter::ApplyDisabledStateVisuals(bool bDisabled)
{
	SetActorHiddenInGame(bDisabled);
	SetActorEnableCollision(!bDisabled);

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		if (bDisabled)
		{
			MoveComp->StopMovementImmediately();
			MoveComp->DisableMovement();
		}
		else if (MoveComp->MovementMode == MOVE_None)
		{
			MoveComp->SetMovementMode(MOVE_Walking);
		}
	}
}

void AScrubbyGhostCharacter::ApplyMovementSpeedForState(EScrubbyGhostState InState)
{
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp)
	{
		return;
	}

	const bool bFocusTarget = (InState == EScrubbyGhostState::Chasing ||
		InState == EScrubbyGhostState::JumpScare ||
		InState == EScrubbyGhostState::Attack);

	MoveComp->bOrientRotationToMovement = !bFocusTarget;
	MoveComp->bUseControllerDesiredRotation = bFocusTarget;

	switch (InState)
	{
	case EScrubbyGhostState::Chasing:
		MoveComp->MaxWalkSpeed = GetChaseSpeed();
		break;
	case EScrubbyGhostState::Roaming:
	default:
		MoveComp->MaxWalkSpeed = GetRoamSpeed();
		break;
	}
}

void AScrubbyGhostCharacter::RefreshGazeFreezeVisuals()
{
	const bool bShouldFreeze = ShouldFreezeCurrentState();
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->bPauseAnims = bShouldFreeze;
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		if (bShouldFreeze)
		{
			MoveComp->StopMovementImmediately();
		}
	}

	if (bCachedGazeFreezeApplied != bShouldFreeze)
	{
		bCachedGazeFreezeApplied = bShouldFreeze;
		OnGhostFreezeChanged.Broadcast(bShouldFreeze);
		BP_OnGazeFreezeChanged(bShouldFreeze);
	}
}

float AScrubbyGhostCharacter::GetAppearDuration() const { return GhostConfig ? GhostConfig->AppearDuration : 1.5f; }
float AScrubbyGhostCharacter::GetIdleMinDuration() const { return GhostConfig ? GhostConfig->IdleMinDuration : 1.5f; }
float AScrubbyGhostCharacter::GetIdleMaxDuration() const { return GhostConfig ? FMath::Max(GhostConfig->IdleMaxDuration, GhostConfig->IdleMinDuration) : 3.5f; }
float AScrubbyGhostCharacter::GetRoamSpeed() const { return GhostConfig ? GhostConfig->RoamSpeed : 220.0f; }
float AScrubbyGhostCharacter::GetInvestigateSpeed() const { return GhostConfig ? GhostConfig->InvestigateSpeed : 280.0f; }
float AScrubbyGhostCharacter::GetChaseSpeed() const { return GhostConfig ? GhostConfig->ChaseSpeed : 420.0f; }
float AScrubbyGhostCharacter::GetRoamRadius() const { return GhostConfig ? GhostConfig->RoamRadius : 1200.0f; }
float AScrubbyGhostCharacter::GetAcceptanceRadius() const { return GhostConfig ? GhostConfig->AcceptanceRadius : 75.0f; }
float AScrubbyGhostCharacter::GetMaxRoamMoveDuration() const { return GhostConfig ? GhostConfig->MaxRoamMoveDuration : 10.0f; }
float AScrubbyGhostCharacter::GetSightRadius() const { return GhostConfig ? GhostConfig->SightRadius : 1600.0f; }
float AScrubbyGhostCharacter::GetLoseSightRadius() const { return GhostConfig ? FMath::Max(GhostConfig->LoseSightRadius, GhostConfig->SightRadius) : 2000.0f; }
float AScrubbyGhostCharacter::GetSightFOVDegrees() const { return GhostConfig ? GhostConfig->SightFOVDegrees : 75.0f; }
float AScrubbyGhostCharacter::GetHearingRange() const { return GhostConfig ? GhostConfig->HearingRange : 1400.0f; }
float AScrubbyGhostCharacter::GetMinHearingLoudness() const { return GhostConfig ? GhostConfig->MinHearingLoudness : 0.1f; }
float AScrubbyGhostCharacter::GetLoudNoiseSprintThreshold() const { return GhostConfig ? GhostConfig->LoudNoiseSprintThreshold : 0.8f; }
float AScrubbyGhostCharacter::GetTargetSwitchDistanceRatio() const { return GhostConfig ? GhostConfig->TargetSwitchDistanceRatio : 0.75f; }
float AScrubbyGhostCharacter::GetCloseAwarenessRadius() const { return GhostConfig ? GhostConfig->CloseAwarenessRadius : 350.0f; }
float AScrubbyGhostCharacter::GetLoseSightGraceDuration() const { return GhostConfig ? GhostConfig->LoseSightGraceDuration : 2.0f; }
float AScrubbyGhostCharacter::GetMaxChaseDuration() const { return GhostConfig ? GhostConfig->MaxChaseDuration : 0.0f; }
float AScrubbyGhostCharacter::GetInvestigateWaitDuration() const { return GhostConfig ? GhostConfig->InvestigateWaitDuration : 2.5f; }
float AScrubbyGhostCharacter::GetJumpScareRange() const { return GhostConfig ? GhostConfig->JumpScareRange : 220.0f; }
float AScrubbyGhostCharacter::GetJumpScareDuration() const { return GhostConfig ? GhostConfig->JumpScareDuration : 1.2f; }
float AScrubbyGhostCharacter::GetAttackRange() const { return GhostConfig ? GhostConfig->AttackRange : 175.0f; }
float AScrubbyGhostCharacter::GetAttackWarningDuration() const { return GhostConfig ? GhostConfig->AttackWarningDuration : 0.5f; }
float AScrubbyGhostCharacter::GetAttackHitDuration() const { return GhostConfig ? GhostConfig->AttackHitDuration : 0.25f; }
float AScrubbyGhostCharacter::GetAttackRecoveryDuration() const { return GhostConfig ? GhostConfig->AttackRecoveryDuration : 1.4f; }
float AScrubbyGhostCharacter::GetCooldownStalkDistance() const { return GhostConfig ? GhostConfig->CooldownStalkDistance : 280.0f; }

bool AScrubbyGhostCharacter::HasTerritoryBound() const
{
	return IsValid(TerritoryVolume);
}

bool AScrubbyGhostCharacter::IsPointInsideTerritory(const FVector& WorldPoint) const
{
	return !IsValid(TerritoryVolume) || TerritoryVolume->IsPointInsideTerritory(WorldPoint);
}

FVector AScrubbyGhostCharacter::ClampPointToTerritory(const FVector& WorldPoint) const
{
	return IsValid(TerritoryVolume) ? TerritoryVolume->ClampPointToTerritory(WorldPoint) : WorldPoint;
}

bool AScrubbyGhostCharacter::GetRandomPointInTerritory(FVector& OutLocation) const
{
	return IsValid(TerritoryVolume) && TerritoryVolume->GetRandomReachablePointInTerritory(OutLocation);
}

bool AScrubbyGhostCharacter::BP_CanTargetActor_Implementation(const AActor* Candidate) const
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

void AScrubbyGhostCharacter::ReportGhostNoise(UObject* WorldContextObject, FVector NoiseLocation, float Loudness, AActor* NoiseInstigator, float MaxRange)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World || World->GetNetMode() == NM_Client)
	{
		return;
	}

	const float ClampedLoudness = FMath::Clamp(Loudness, 0.0f, 10.0f);
	UAISense_Hearing::ReportNoiseEvent(
		World,
		NoiseLocation,
		ClampedLoudness,
		NoiseInstigator,
		MaxRange,
		NAME_None);

	OnGlobalGhostNoiseReported.Broadcast(World, NoiseLocation, ClampedLoudness, NoiseInstigator);
}

void AScrubbyGhostCharacter::SetDirectorDormantIdle(bool bInDormant)
{
	if (!HasAuthority())
	{
		return;
	}

	bIsDirectorDormantIdle = bInDormant;
	if (bInDormant)
	{
		SetCurrentTarget(nullptr);
		SetGhostState(EScrubbyGhostState::Idle);
		if (AController* C = GetController())
		{
			C->StopMovement();
		}
	}
	else if (CurrentGhostState == EScrubbyGhostState::Idle)
	{
		SetGhostState(EScrubbyGhostState::Roaming);
	}
}
