// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Cleaning/ScrubbyCleaningToolComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Systems/Cleaning/ScrubbyCleanableComponent.h"
#include "Systems/VoiceCasting/Gameplay/VoiceCastingComponent.h"

UScrubbyCleaningToolComponent::UScrubbyCleaningToolComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = false;
}

void UScrubbyCleaningToolComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyCleaningToolComponent, CurrentHolder);
	DOREPLIFETIME(UScrubbyCleaningToolComponent, HeldHandCount);
	DOREPLIFETIME(UScrubbyCleaningToolComponent, bIsCleaningActive);
	DOREPLIFETIME(UScrubbyCleaningToolComponent, ToolLevel);
}

void UScrubbyCleaningToolComponent::ServerSetToolLevel(int32 NewLevel)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	const int32 ClampedLevel = FMath::Clamp(NewLevel, 1, 3);
	if (ToolLevel == ClampedLevel)
	{
		return;
	}

	ToolLevel = ClampedLevel;
	OnRep_ToolLevel();
}

float UScrubbyCleaningToolComponent::GetEffectiveCleaningDuration() const
{
	const float BaseDuration = FMath::Max(CleaningDuration, 0.05f);
	if (ToolLevel <= 1)
	{
		return BaseDuration;
	}

	if (TargetDirtType == EScrubbyDirtType::Stain)
	{
		// Lv.2 and Lv.3 Mop both reduce strokes from 3 -> 2 (Lv.3 additionally unlocks Counter-Swing).
		return FMath::Max(0.05f, BaseDuration * MopLv2DurationMultiplier);
	}

	const float SpeedMult = (ToolLevel >= 3) ? BroomLv3SpeedMultiplier : BroomLv2SpeedMultiplier;
	return FMath::Max(0.05f, BaseDuration / FMath::Max(SpeedMult, 0.1f));
}

void UScrubbyCleaningToolComponent::OnRep_ToolLevel()
{
	OnToolLevelChanged.Broadcast(ToolLevel);
}

void UScrubbyCleaningToolComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopServerCleaningTimer();
	Super::EndPlay(EndPlayReason);
}

void UScrubbyCleaningToolComponent::RegisterCleanZone(UPrimitiveComponent* InCleanZone)
{
	CleanZoneComponent = InCleanZone;
}

bool UScrubbyCleaningToolComponent::CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide /*Hand*/, EScrubbyHoldMode& OutPreferredHoldMode) const
{
	OutPreferredHoldMode = EScrubbyHoldMode::ToolGrip;
	return IsValid(GrabberPawn);
}

bool UScrubbyCleaningToolComponent::AllowsMultiPlayerGrab_Implementation() const
{
	return bAllowMultiPlayerGrab;
}

void UScrubbyCleaningToolComponent::OnServerGrabbed_Implementation(APawn* GrabberPawn, EScrubbyHandSide /*Hand*/, int32 TotalHandsOnActor)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	const bool bHolderChanged = (CurrentHolder != GrabberPawn);
	const bool bCountChanged = (HeldHandCount != TotalHandsOnActor);

	CurrentHolder = GrabberPawn;
	HeldHandCount = FMath::Max(1, TotalHandsOnActor);

	if (bHolderChanged)
	{
		OnRep_CurrentHolder();
	}
	else if (bCountChanged)
	{
		OnRep_HeldHandCount();
	}

	RefreshServerCleaningTimer();
}

void UScrubbyCleaningToolComponent::OnServerReleased_Implementation(APawn* PreviousGrabberPawn, EScrubbyHandSide /*Hand*/, int32 RemainingHandsOnActor)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	HeldHandCount = FMath::Max(0, RemainingHandsOnActor);

	if (HeldHandCount <= 0)
	{
		const bool bWasHolding = (CurrentHolder != nullptr);
		CurrentHolder = nullptr;
		bScrubInputHeld = false;
		StopServerCleaningTimer();
		SetCleaningActiveOnServer(false);

		if (bWasHolding)
		{
			OnRep_CurrentHolder();
		}
		else
		{
			OnRep_HeldHandCount();
		}
	}
	else
	{
		if (CurrentHolder == PreviousGrabberPawn)
		{
			// Single-player tool stays held if the same player's other hand still grips it.
			OnRep_HeldHandCount();
		}
		RefreshServerCleaningTimer();
	}
}

void UScrubbyCleaningToolComponent::OnServerScrubInputChanged_Implementation(APawn* HolderPawn, bool bScrubHeld)
{
	if (!HasOwnerAuthority() || HolderPawn != CurrentHolder)
	{
		return;
	}

	bScrubInputHeld = bScrubHeld;
	RefreshServerCleaningTimer();
}

void UScrubbyCleaningToolComponent::OnRep_CurrentHolder()
{
	OnHolderChanged.Broadcast(CurrentHolder, HeldHandCount);
}

void UScrubbyCleaningToolComponent::OnRep_HeldHandCount()
{
	OnHolderChanged.Broadcast(CurrentHolder, HeldHandCount);
}

void UScrubbyCleaningToolComponent::OnRep_IsCleaningActive()
{
	OnCleaningActiveChanged.Broadcast(bIsCleaningActive);
}

void UScrubbyCleaningToolComponent::RefreshServerCleaningTimer()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	const bool bShouldRunTimer = IsValid(CurrentHolder) && (!bRequireScrubInput || bScrubInputHeld);
	if (!bShouldRunTimer)
	{
		StopServerCleaningTimer();
		SetCleaningActiveOnServer(false);
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (!World->GetTimerManager().IsTimerActive(CleaningTimerHandle))
	{
		World->GetTimerManager().SetTimer(
			CleaningTimerHandle,
			this,
			&UScrubbyCleaningToolComponent::PerformServerCleaningTick,
			FMath::Max(CleaningInterval, 0.02f),
			true);
	}
}

void UScrubbyCleaningToolComponent::StopServerCleaningTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CleaningTimerHandle);
	}
}

void UScrubbyCleaningToolComponent::PerformServerCleaningTick()
{
	if (!HasOwnerAuthority() || !IsValid(CurrentHolder) || (bRequireScrubInput && !bScrubInputHeld))
	{
		StopServerCleaningTimer();
		SetCleaningActiveOnServer(false);
		return;
	}

	// GDD §06: Players can walk while chanting, but cannot scrub stains/cobwebs during active voice casting.
	if (const UVoiceCastingComponent* VoiceCast = CurrentHolder->FindComponentByClass<UVoiceCastingComponent>())
	{
		const EVoiceChantPhase ChantPhase = VoiceCast->GetReplicatedChantState().Phase;
		if (ChantPhase == EVoiceChantPhase::Chanting || ChantPhase == EVoiceChantPhase::Casting)
		{
			SetCleaningActiveOnServer(false);
			return;
		}
	}

	UPrimitiveComponent* Zone = CleanZoneComponent.Get();
	if (!IsValid(Zone))
	{
		SetCleaningActiveOnServer(false);
		return;
	}

	TArray<AActor*> OverlappingActors;
	Zone->GetOverlappingActors(OverlappingActors);

	if (CleanZoneExtraReachPadding > 0.0f)
	{
		if (UWorld* World = GetWorld())
		{
			FCollisionObjectQueryParams ObjParams;
			ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);
			ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);

			FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyCleanZoneFallbackOverlap), false);
			QueryParams.AddIgnoredActor(GetOwner());
			QueryParams.AddIgnoredActor(CurrentHolder);

			const float ProbeRadius = FMath::Max(static_cast<float>(Zone->Bounds.SphereRadius), 12.0f) + CleanZoneExtraReachPadding;
			TArray<FOverlapResult> FallbackOverlaps;
			if (World->OverlapMultiByObjectType(
				FallbackOverlaps,
				Zone->GetComponentLocation(),
				FQuat::Identity,
				ObjParams,
				FCollisionShape::MakeSphere(ProbeRadius),
				QueryParams))
			{
				for (const FOverlapResult& Overlap : FallbackOverlaps)
				{
					if (AActor* OverlapActor = Overlap.GetActor())
					{
						OverlappingActors.AddUnique(OverlapActor);
					}
				}
			}
		}
	}

	const float DeltaProgress = CleaningInterval / GetEffectiveCleaningDuration();
	bool bCleanedAnyThisTick = false;

	for (AActor* OverlapActor : OverlappingActors)
	{
		if (!IsValid(OverlapActor) || OverlapActor == GetOwner())
		{
			continue;
		}

		UScrubbyCleanableComponent* Cleanable = OverlapActor->FindComponentByClass<UScrubbyCleanableComponent>();
		if (!Cleanable || Cleanable->IsCompleted() || Cleanable->GetDirtType() != TargetDirtType)
		{
			continue;
		}

		bCleanedAnyThisTick = true;
		Cleanable->AddCleaningProgress(DeltaProgress, CurrentHolder);
		OnScrubTickApplied.Broadcast(OverlapActor, Cleanable->GetCleaningProgress());
	}

	SetCleaningActiveOnServer(bCleanedAnyThisTick);
}

void UScrubbyCleaningToolComponent::SetCleaningActiveOnServer(bool bNewActive)
{
	if (bIsCleaningActive == bNewActive)
	{
		return;
	}

	bIsCleaningActive = bNewActive;
	OnRep_IsCleaningActive();
}

bool UScrubbyCleaningToolComponent::HasOwnerAuthority() const
{
	const AActor* OwnerActor = GetOwner();
	return OwnerActor && OwnerActor->HasAuthority();
}
