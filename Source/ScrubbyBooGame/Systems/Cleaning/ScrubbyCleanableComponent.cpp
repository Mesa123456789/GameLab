// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Cleaning/ScrubbyCleanableComponent.h"

#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"

UScrubbyCleanableComponent::UScrubbyCleanableComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = false;
}

void UScrubbyCleanableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyCleanableComponent, CleaningProgress);
	DOREPLIFETIME(UScrubbyCleanableComponent, bIsCompleted);
}

void UScrubbyCleanableComponent::BeginPlay()
{
	Super::BeginPlay();

	if (bIsCompleted)
	{
		ApplyCompletionSideEffects();
	}
}

bool UScrubbyCleanableComponent::AddCleaningProgress(float DeltaProgress, APawn* /*InstigatorPawn*/)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() || bIsCompleted || DeltaProgress <= 0.0f)
	{
		return false;
	}

	const float ClampedProgress = FMath::Clamp(CleaningProgress + DeltaProgress, 0.0f, 1.0f);
	if (!FMath::IsNearlyEqual(ClampedProgress, CleaningProgress))
	{
		CleaningProgress = ClampedProgress;
		OnRep_CleaningProgress();
	}

	if (CleaningProgress >= 1.0f - KINDA_SMALL_NUMBER)
	{
		CleaningProgress = 1.0f;
		bIsCompleted = true;
		OnRep_IsCompleted();
		return true;
	}

	return false;
}

bool UScrubbyCleanableComponent::CompleteCollection(APawn* /*InstigatorPawn*/)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() || bIsCompleted)
	{
		return false;
	}

	CleaningProgress = 1.0f;
	OnRep_CleaningProgress();

	bIsCompleted = true;
	OnRep_IsCompleted();
	return true;
}

void UScrubbyCleanableComponent::OnRep_CleaningProgress()
{
	OnProgressChanged.Broadcast(CleaningProgress);
}

void UScrubbyCleanableComponent::OnRep_IsCompleted()
{
	if (!bIsCompleted)
	{
		return;
	}

	ApplyCompletionSideEffects();
}

void UScrubbyCleanableComponent::ApplyCompletionSideEffects()
{
	if (AActor* OwnerActor = GetOwner())
	{
		if (bHideOwnerOnComplete)
		{
			OwnerActor->SetActorHiddenInGame(true);
		}
		if (bDisableCollisionOnComplete)
		{
			OwnerActor->SetActorEnableCollision(false);
		}
	}

	if (!bCompletionBroadcasted)
	{
		bCompletionBroadcasted = true;
		OnCompleted.Broadcast(GetOwner(), DirtType);
	}
}
