// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/Gameplay/ScrubbyPushSpellBase.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/AI/ScrubbyPuppetBehaviorComponent.h"
#include "Systems/Player/ScrubbyPlayerBase.h"
#include "Systems/Revival/ScrubbyRevivalComponent.h"
#include "Systems/VoiceCasting/Gameplay/VoiceCastingComponent.h"

AScrubbyPushSpellBase::AScrubbyPushSpellBase()
{
}

float AScrubbyPushSpellBase::ComputePushRangeFromSyllables(int32 SyllableCount) const
{
	if (SyllableCount >= GrandPushMinSyllables)
	{
		return GrandPushRangeCm;
	}
	if (SyllableCount >= 9)
	{
		return LongPushRangeCm;
	}
	if (SyllableCount >= 5)
	{
		return MediumPushRangeCm;
	}
	return ShortPushRangeCm;
}

int32 AScrubbyPushSpellBase::GetPushTierFromSyllables(int32 SyllableCount) const
{
	if (SyllableCount >= GrandPushMinSyllables)
	{
		return 4;
	}
	if (SyllableCount >= 9)
	{
		return 3;
	}
	if (SyllableCount >= 5)
	{
		return 2;
	}
	return 1;
}

int32 AScrubbyPushSpellBase::GetPushTierFromCleanLines(int32 CleanLinesCompleted) const
{
	if (CleanLinesCompleted >= GrandPushMinCleanLines)
	{
		return 4;
	}
	if (CleanLinesCompleted >= 5)
	{
		return 3;
	}
	if (CleanLinesCompleted >= 3)
	{
		return 2;
	}
	return 1;
}

void AScrubbyPushSpellBase::ExecuteVoiceSpell_Implementation(const FVoiceSpellCastContext& InContext)
{
	Super::ExecuteVoiceSpell_Implementation(InContext);

	UWorld* World = GetWorld();
	if (!HasAuthority() || !World)
	{
		return;
	}

	const int32 EffectiveSyllables = (InContext.SyllableCount > 0)
		? InContext.SyllableCount
		: UVoiceCastingComponent::EstimateSyllableCount(InContext.SpokenIncantation, InContext.LanguageCode);

	float EffectiveRangeCm = MediumPushRangeCm;
	bool bIsGrandAria = false;
	if (InContext.CastInputMode == EVoiceCastInputMode::NoMicHold)
	{
		EffectiveRangeCm = MediumPushRangeCm;
		bIsGrandAria = false;
	}
	else if (InContext.LinePowerMultiplier > 0.0f)
	{
		EffectiveRangeCm = FMath::Clamp(ShortPushRangeCm * InContext.LinePowerMultiplier, ShortPushRangeCm, GrandPushRangeCm);
		bIsGrandAria = (InContext.CleanLinesCompleted >= GrandPushMinCleanLines);
	}
	else
	{
		EffectiveRangeCm = ComputePushRangeFromSyllables(EffectiveSyllables);
		bIsGrandAria = (EffectiveSyllables >= GrandPushMinSyllables);
	}

	const FVector Epicenter = IsValid(InContext.Caster) ? InContext.Caster->GetActorLocation() : FVector(InContext.CastOrigin);

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyPushSpell), false);
	if (IsValid(InContext.Caster))
	{
		QueryParams.AddIgnoredActor(InContext.Caster);
	}

	World->OverlapMultiByObjectType(
		Overlaps,
		Epicenter,
		FQuat::Identity,
		FCollisionObjectQueryParams::AllObjects,
		FCollisionShape::MakeSphere(EffectiveRangeCm),
		QueryParams);

	TSet<AActor*> ProcessedActors;
	int32 GhostsHit = 0;
	int32 AlliesHit = 0;
	bool bTooLateToInterruptAnyGhost = false;

	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* HitActor = Overlap.GetActor();
		if (!IsValid(HitActor) || HitActor == InContext.Caster || ProcessedActors.Contains(HitActor))
		{
			continue;
		}
		ProcessedActors.Add(HitActor);

		FVector PushDir = HitActor->GetActorLocation() - Epicenter;
		PushDir.Z = 0.0f;
		if (!PushDir.Normalize())
		{
			PushDir = FVector(InContext.CastDirection).GetSafeNormal2D();
			if (PushDir.IsNearlyZero())
			{
				PushDir = FVector::ForwardVector;
			}
		}

		if (AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(HitActor))
		{
			++GhostsHit;
			const bool bWasPastTelegraph = (Ghost->GetCurrentGhostState() == EScrubbyGhostState::Attack
				&& Ghost->GetCurrentAttackPhase() == EScrubbyGhostAttackPhase::Hit);
			const bool bInterrupted = Ghost->TryPushStaggerGhost(PushDir, EffectiveRangeCm, true);
			if (bIsGrandAria)
			{
				Ghost->StunGhost(GrandPushGhostStunDuration);
			}
			if (!bInterrupted && bWasPastTelegraph)
			{
				bTooLateToInterruptAnyGhost = true;
			}
			continue;
		}

		if (AScrubbyPlayerBase* AllyPlayer = Cast<AScrubbyPlayerBase>(HitActor))
		{
			++AlliesHit;

			// Interrupt active Revival Ritual if ally is channeling (per P2/P3 chaotic friendly-fire rule).
			if (UScrubbyRevivalComponent* AllyRevival = AllyPlayer->GetRevivalComponent())
			{
				AllyRevival->ServerInterruptActiveRevival();
			}

			// Interrupt any Puppet Tug-of-War holding this ally (also breaks active tug safely).
			for (TActorIterator<AScrubbyGhostCharacter> GhostIt(World); GhostIt; ++GhostIt)
			{
				if (const AScrubbyGhostCharacter* Ghost = *GhostIt)
				{
					if (UScrubbyPuppetBehaviorComponent* Puppet = Ghost->FindComponentByClass<UScrubbyPuppetBehaviorComponent>())
					{
						if (Puppet->GetSkillCheckState().bActive && Puppet->GetSkillCheckState().TargetPawn == AllyPlayer)
						{
							Puppet->ServerCancelTugOfWar();
						}
					}
				}
			}

			// Friendly-fire push causes ragdoll & drops held items with 0 durability loss.
			const float LaunchSpeed = FMath::Clamp(EffectiveRangeCm * 1.45f, 320.0f, 750.0f);
			const FVector LaunchImpulse = (PushDir * LaunchSpeed) + FVector(0.0f, 0.0f, 180.0f);
			AllyPlayer->ServerEnterRagdoll(LaunchImpulse, AllyRagdollDuration);
			continue;
		}

		if (UPrimitiveComponent* PrimComp = Overlap.GetComponent())
		{
			if (PrimComp->IsSimulatingPhysics())
			{
				const float EffectivePropImpulse = PropPushImpulse * (bIsGrandAria ? GrandPropImpulseMultiplier : 1.0f);
				PrimComp->AddImpulse((PushDir * EffectivePropImpulse) + FVector(0.0f, 0.0f, 120.0f), NAME_None, true);
			}
		}
	}

	if (bTooLateToInterruptAnyGhost && IsValid(InContext.Caster))
	{
		if (UVoiceCastingComponent* CasterVoice = InContext.Caster->FindComponentByClass<UVoiceCastingComponent>())
		{
			CasterVoice->NotifyChantFeedback(EVoiceChantFeedbackReason::TooLateToInterrupt);
		}
	}

	Multicast_OnPushSpellExecuted(EffectiveRangeCm, GhostsHit, AlliesHit);
}

void AScrubbyPushSpellBase::Multicast_OnPushSpellExecuted_Implementation(float EffectiveRangeCm, int32 GhostsHit, int32 AlliesHit)
{
	BP_OnPushSpellExecuted(EffectiveRangeCm, GhostsHit, AlliesHit);
}
