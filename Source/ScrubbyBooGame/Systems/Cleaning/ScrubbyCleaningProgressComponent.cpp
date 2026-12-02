// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Cleaning/ScrubbyCleaningProgressComponent.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "Systems/Cleaning/ScrubbyCleanableComponent.h"

UScrubbyCleaningProgressComponent::UScrubbyCleaningProgressComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = false;
}

void UScrubbyCleaningProgressComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyCleaningProgressComponent, CleaningProgress);
}

void UScrubbyCleaningProgressComponent::BeginPlay()
{
	Super::BeginPlay();

	if (HasOwnerAuthority() && bAutoScanWorldOnBeginPlay)
	{
		RefreshTotalsFromWorld();
	}
}

void UScrubbyCleaningProgressComponent::RefreshTotalsFromWorld()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Candidate = *It;
		if (!IsValid(Candidate))
		{
			continue;
		}

		TInlineComponentArray<UScrubbyCleanableComponent*> Cleanables;
		Candidate->GetComponents<UScrubbyCleanableComponent>(Cleanables);
		for (UScrubbyCleanableComponent* Cleanable : Cleanables)
		{
			RegisterCleanable(Cleanable);
		}
	}

	RecalculateCountsFromRegistered();
}

void UScrubbyCleaningProgressComponent::RegisterCleanable(UScrubbyCleanableComponent* Cleanable)
{
	if (!HasOwnerAuthority() || !IsValid(Cleanable))
	{
		return;
	}

	const TWeakObjectPtr<UScrubbyCleanableComponent> WeakCleanable(Cleanable);
	if (RegisteredCleanables.Contains(WeakCleanable))
	{
		return;
	}

	RegisteredCleanables.Add(WeakCleanable);
	Cleanable->OnCompleted.AddUniqueDynamic(this, &UScrubbyCleaningProgressComponent::HandleCleanableCompleted);
}

float UScrubbyCleaningProgressComponent::GetStainRemainingPercent() const
{
	return ComputeRemainingPercent(CleaningProgress.StainTotal, CleaningProgress.StainRemaining);
}

float UScrubbyCleaningProgressComponent::GetCobwebRemainingPercent() const
{
	return ComputeRemainingPercent(CleaningProgress.CobwebTotal, CleaningProgress.CobwebRemaining);
}

float UScrubbyCleaningProgressComponent::GetGarbageRemainingPercent() const
{
	return ComputeRemainingPercent(CleaningProgress.GarbageTotal, CleaningProgress.GarbageRemaining);
}

float UScrubbyCleaningProgressComponent::GetOverallCompletedPercent() const
{
	const int32 TotalCount = CleaningProgress.StainTotal + CleaningProgress.CobwebTotal + CleaningProgress.GarbageTotal;
	if (TotalCount <= 0)
	{
		return 100.0f;
	}

	const int32 RemainingCount = CleaningProgress.StainRemaining + CleaningProgress.CobwebRemaining + CleaningProgress.GarbageRemaining;
	const int32 CompletedCount = FMath::Clamp(TotalCount - RemainingCount, 0, TotalCount);
	return (static_cast<float>(CompletedCount) / static_cast<float>(TotalCount)) * 100.0f;
}

UScrubbyCleaningProgressComponent* UScrubbyCleaningProgressComponent::FindInWorld(const UObject* WorldContextObject)
{
	if (!GEngine || !WorldContextObject)
	{
		return nullptr;
	}

	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	if (!World)
	{
		return nullptr;
	}

	if (const AGameStateBase* GS = World->GetGameState())
	{
		if (UScrubbyCleaningProgressComponent* ProgressComp = GS->FindComponentByClass<UScrubbyCleaningProgressComponent>())
		{
			return ProgressComp;
		}
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (const AActor* Actor = *It)
		{
			if (UScrubbyCleaningProgressComponent* ProgressComp = Actor->FindComponentByClass<UScrubbyCleaningProgressComponent>())
			{
				return ProgressComp;
			}
		}
	}

	return nullptr;
}

void UScrubbyCleaningProgressComponent::OnRep_CleaningProgress()
{
	OnCleaningProgressUpdated.Broadcast(CleaningProgress);

	if (CleaningProgress.bAllCompleted && !bAllCompletedBroadcasted)
	{
		bAllCompletedBroadcasted = true;
		OnAllCleaningCompleted.Broadcast();
	}
	else if (!CleaningProgress.bAllCompleted)
	{
		bAllCompletedBroadcasted = false;
	}
}

void UScrubbyCleaningProgressComponent::HandleCleanableCompleted(AActor* /*CleanableActor*/, EScrubbyDirtType /*CompletedDirtType*/)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	RecalculateCountsFromRegistered();
}

void UScrubbyCleaningProgressComponent::RecalculateCountsFromRegistered()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	FScrubbyCleaningProgress NewProgress;

	for (auto It = RegisteredCleanables.CreateIterator(); It; ++It)
	{
		const UScrubbyCleanableComponent* Cleanable = It->Get();
		if (!IsValid(Cleanable))
		{
			It.RemoveCurrent();
			continue;
		}

		const bool bRemaining = !Cleanable->IsCompleted();
		switch (Cleanable->GetDirtType())
		{
		case EScrubbyDirtType::Stain:
			++NewProgress.StainTotal;
			if (bRemaining)
			{
				++NewProgress.StainRemaining;
			}
			break;

		case EScrubbyDirtType::Cobweb:
			++NewProgress.CobwebTotal;
			if (bRemaining)
			{
				++NewProgress.CobwebRemaining;
			}
			break;

		case EScrubbyDirtType::Garbage:
			++NewProgress.GarbageTotal;
			if (bRemaining)
			{
				++NewProgress.GarbageRemaining;
			}
			break;

		default:
			break;
		}
	}

	const int32 TotalAll = NewProgress.StainTotal + NewProgress.CobwebTotal + NewProgress.GarbageTotal;
	const int32 RemainingAll = NewProgress.StainRemaining + NewProgress.CobwebRemaining + NewProgress.GarbageRemaining;
	NewProgress.bAllCompleted = (TotalAll > 0 && RemainingAll == 0);

	CleaningProgress = NewProgress;
	OnRep_CleaningProgress();
}

bool UScrubbyCleaningProgressComponent::HasOwnerAuthority() const
{
	const AActor* OwnerActor = GetOwner();
	return OwnerActor && OwnerActor->HasAuthority();
}

float UScrubbyCleaningProgressComponent::ComputeRemainingPercent(int32 Total, int32 Remaining)
{
	if (Total <= 0)
	{
		return 0.0f;
	}

	return FMath::Clamp((static_cast<float>(Remaining) / static_cast<float>(Total)) * 100.0f, 0.0f, 100.0f);
}
