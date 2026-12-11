// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Cleaning/ScrubbyCleanableComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Systems/Cleaning/ScrubbyCleaningProgressComponent.h"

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

	if (TaskId.IsNone())
	{
		if (const AActor* OwnerActor = GetOwner())
		{
			TaskId = OwnerActor->GetFName();
		}
	}

	if (bIsCompleted)
	{
		ApplyCompletionSideEffects();
	}

	if (const AActor* OwnerActor = GetOwner())
	{
		if (OwnerActor->HasAuthority())
		{
			if (UScrubbyCleaningProgressComponent* ProgressComp = UScrubbyCleaningProgressComponent::FindInWorld(this))
			{
				ProgressComp->RegisterCleanable(this);
			}
		}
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
		LastCompletedServerTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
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

	if (UScrubbyCleaningProgressComponent* ProgressComp = UScrubbyCleaningProgressComponent::FindInWorld(this))
	{
		ProgressComp->RegisterCleanable(this);
	}

	CleaningProgress = 1.0f;
	OnRep_CleaningProgress();

	LastCompletedServerTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	bIsCompleted = true;
	OnRep_IsCompleted();
	return true;
}

bool UScrubbyCleanableComponent::IsOnRedirtyCooldown() const
{
	if (RedirtyCooldownSeconds <= 0.0f)
	{
		return false;
	}

	const UWorld* World = GetWorld();
	if (!World || LastCompletedServerTime < 0.0)
	{
		return false;
	}

	return (World->GetTimeSeconds() - LastCompletedServerTime) < static_cast<double>(RedirtyCooldownSeconds);
}

bool UScrubbyCleanableComponent::ServerRedirty(float NewProgress, bool bBypassCooldown)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return false;
	}

	if (!bBypassCooldown && IsOnRedirtyCooldown())
	{
		return false;
	}

	const float ClampedTarget = FMath::Clamp(NewProgress, 0.0f, 0.99f);
	if (!bIsCompleted && ClampedTarget >= CleaningProgress - KINDA_SMALL_NUMBER)
	{
		return false;
	}

	bIsCompleted = false;
	bCompletionBroadcasted = false;
	CleaningProgress = ClampedTarget;

	OnRep_IsCompleted();
	OnRep_CleaningProgress();
	OnRedirtied.Broadcast(OwnerActor, DirtType, CleaningProgress);
	return true;
}

void UScrubbyCleanableComponent::OnRep_CleaningProgress()
{
	OnProgressChanged.Broadcast(CleaningProgress);
}

void UScrubbyCleanableComponent::OnRep_IsCompleted()
{
	if (bIsCompleted)
	{
		ApplyCompletionSideEffects();
	}
	else
	{
		RestoreVisibilityAndCollision();
	}
}

void UScrubbyCleanableComponent::RestoreVisibilityAndCollision()
{
	bCompletionBroadcasted = false;

	if (AActor* OwnerActor = GetOwner())
	{
		if (bHideOwnerOnComplete)
		{
			OwnerActor->SetActorHiddenInGame(false);
		}
		if (bDisableCollisionOnComplete)
		{
			OwnerActor->SetActorEnableCollision(true);
		}
	}

	for (const TWeakObjectPtr<UPrimitiveComponent>& WeakPrim : PhysicsDisabledOnCompleteComponents)
	{
		if (UPrimitiveComponent* Prim = WeakPrim.Get())
		{
			Prim->SetEnableGravity(true);
			Prim->SetSimulatePhysics(true);
		}
	}
	PhysicsDisabledOnCompleteComponents.Reset();
}

void UScrubbyCleanableComponent::ApplyCompletionSideEffects()
{
	if (AActor* OwnerActor = GetOwner())
	{
		if (bDisableCollisionOnComplete)
		{
			PhysicsDisabledOnCompleteComponents.Reset();
			for (UActorComponent* Comp : OwnerActor->GetComponents())
			{
				if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp))
				{
					if (Prim->IsSimulatingPhysics())
					{
						PhysicsDisabledOnCompleteComponents.Add(Prim);
						Prim->SetPhysicsLinearVelocity(FVector::ZeroVector);
						Prim->SetEnableGravity(false);
						Prim->SetSimulatePhysics(false);
					}
				}
			}
			OwnerActor->SetActorEnableCollision(false);
		}
		if (bHideOwnerOnComplete)
		{
			OwnerActor->SetActorHiddenInGame(true);
		}
	}

	if (!bCompletionBroadcasted)
	{
		bCompletionBroadcasted = true;
		OnCompleted.Broadcast(GetOwner(), DirtType);
	}
}
