// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Cleaning/ScrubbyCleaningProgressComponent.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "ScrubbyBooGame.h"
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
	FCleanableRegistrationMeta& Meta = RegisteredCleanableMeta.FindOrAdd(WeakCleanable);
	Meta.OwnerActorKey = FObjectKey(Cleanable->GetOwner());
	Meta.DirtType = Cleanable->GetDirtType();
	Meta.TaskWeight = FMath::Max(0.1f, Cleanable->GetTaskWeight());
	Meta.bMandatory = Cleanable->IsMandatory();
	Meta.bWasCompleted = Cleanable->IsCompleted();

	if (RegisteredCleanables.Contains(WeakCleanable))
	{
		return;
	}

	RegisteredCleanables.Add(WeakCleanable);
	Cleanable->OnCompleted.AddUniqueDynamic(this, &UScrubbyCleaningProgressComponent::HandleCleanableCompleted);
	Cleanable->OnProgressChanged.AddUniqueDynamic(this, &UScrubbyCleaningProgressComponent::HandleCleanableProgressChanged);
	Cleanable->OnRedirtied.AddUniqueDynamic(this, &UScrubbyCleaningProgressComponent::HandleCleanableRedirtied);
}

bool UScrubbyCleaningProgressComponent::CanAcceptRedirtyWeight(float AdditionalWeight, float EstimatedRollbackPercent) const
{
	if (AdditionalWeight <= 0.0f)
	{
		return true;
	}

	if (MaxProgressRollbackPerEvent > 0.0f && EstimatedRollbackPercent > MaxProgressRollbackPerEvent + KINDA_SMALL_NUMBER)
	{
		return false;
	}

	const float BudgetBase = (InitialBaseTotalWeight > 0.0f) ? InitialBaseTotalWeight : CleaningProgress.TotalWeight;
	if (BudgetBase <= 0.0f)
	{
		return true;
	}

	const float MaxAllowedWeight = BudgetBase * MaxRedirtyBudgetRatio;
	return (AccumulatedRedirtyWeight + AdditionalWeight) <= (MaxAllowedWeight + KINDA_SMALL_NUMBER);
}

bool UScrubbyCleaningProgressComponent::TryRedirtyCleanable(UScrubbyCleanableComponent* Cleanable, float NewProgress, bool bBypassCooldown)
{
	if (!HasOwnerAuthority() || !IsValid(Cleanable))
	{
		return false;
	}

	const float ClampedTarget = FMath::Clamp(NewProgress, 0.0f, 0.99f);
	const float CurrentProgress = Cleanable->IsCompleted() ? 1.0f : Cleanable->GetCleaningProgress();
	const float DeltaFraction = FMath::Max(0.0f, CurrentProgress - ClampedTarget);
	if (DeltaFraction <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	const float Weight = FMath::Max(0.1f, Cleanable->GetTaskWeight());
	const float AdditionalWeight = Weight * DeltaFraction;
	const float TotalWeight = FMath::Max(0.1f, CleaningProgress.TotalWeight);
	const float EstimatedRollbackPercent = (AdditionalWeight / TotalWeight) * 100.0f;

	if (!CanAcceptRedirtyWeight(AdditionalWeight, EstimatedRollbackPercent))
	{
		return false;
	}

	if (!Cleanable->ServerRedirty(ClampedTarget, bBypassCooldown))
	{
		return false;
	}

	AccumulatedRedirtyWeight += AdditionalWeight;
	RegisterCleanable(Cleanable);
	RecalculateCountsFromRegistered();
	return true;
}

bool UScrubbyCleaningProgressComponent::TryRegisterDynamicRedirtyCleanable(UScrubbyCleanableComponent* Cleanable)
{
	if (!HasOwnerAuthority() || !IsValid(Cleanable))
	{
		return false;
	}

	if (RegisteredCleanables.Contains(TWeakObjectPtr<UScrubbyCleanableComponent>(Cleanable)))
	{
		return true;
	}

	const float Weight = FMath::Max(0.1f, Cleanable->GetTaskWeight());
	const float CurrentTotal = FMath::Max(0.1f, CleaningProgress.TotalWeight);
	const float NewTotal = CurrentTotal + Weight;
	const float OldPercent = CleaningProgress.WeightedCompletedPercent;
	const float ProjectedPercent = (CleaningProgress.CompletedWeight / NewTotal) * 100.0f;
	const float EstimatedRollbackPercent = FMath::Max(0.0f, OldPercent - ProjectedPercent);

	if (!CanAcceptRedirtyWeight(Weight, EstimatedRollbackPercent))
	{
		return false;
	}

	AccumulatedRedirtyWeight += Weight;
	RegisterCleanable(Cleanable);
	RecalculateCountsFromRegistered();
	return true;
}

void UScrubbyCleaningProgressComponent::ServerApplyPlayerCountScalingAndSeed(int32 PlayerCount, int32 Seed)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	float TargetRatio = 1.0f;
	switch (FMath::Clamp(PlayerCount, 1, 4))
	{
	case 1:
		TargetRatio = 0.45f;
		break;
	case 2:
		TargetRatio = 0.65f;
		break;
	case 3:
		TargetRatio = 0.85f;
		break;
	case 4:
	default:
		TargetRatio = 1.0f;
		break;
	}

	TArray<UScrubbyCleanableComponent*> ActiveList;
	for (const TWeakObjectPtr<UScrubbyCleanableComponent>& WeakCleanable : RegisteredCleanables)
	{
		if (UScrubbyCleanableComponent* Cleanable = WeakCleanable.Get())
		{
			if (!Cleanable->IsCompleted())
			{
				ActiveList.Add(Cleanable);
			}
		}
	}

	if (ActiveList.Num() <= 1 || TargetRatio >= 1.0f - KINDA_SMALL_NUMBER)
	{
		RecalculateCountsFromRegistered();
		return;
	}

	// Deterministic Fisher-Yates shuffle seeded by match Seed.
	FRandomStream Stream(Seed);
	for (int32 i = ActiveList.Num() - 1; i > 0; --i)
	{
		const int32 j = Stream.RandRange(0, i);
		ActiveList.Swap(i, j);
	}

	const int32 KeepCount = FMath::Clamp(FMath::RoundToInt(static_cast<float>(ActiveList.Num()) * TargetRatio), 1, ActiveList.Num());
	for (int32 i = KeepCount; i < ActiveList.Num(); ++i)
	{
		UScrubbyCleanableComponent* Excess = ActiveList[i];
		const TWeakObjectPtr<UScrubbyCleanableComponent> WeakExcess(Excess);
		RegisteredCleanables.Remove(WeakExcess);
		RegisteredCleanableMeta.Remove(WeakExcess);
		if (AActor* OwnerActor = Excess->GetOwner())
		{
			OwnerActor->SetActorHiddenInGame(true);
			OwnerActor->SetActorEnableCollision(false);
		}
	}

	InitialBaseTotalWeight = 0.0f;
	RecalculateCountsFromRegistered();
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
	if (CleaningProgress.TotalWeight > 0.0f)
	{
		return CleaningProgress.WeightedCompletedPercent;
	}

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

	static TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<UScrubbyCleaningProgressComponent>> CachedByWorld;
	for (auto It = CachedByWorld.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid() || !It->Value.IsValid())
		{
			It.RemoveCurrent();
		}
	}

	if (const TWeakObjectPtr<UScrubbyCleaningProgressComponent>* FoundCached = CachedByWorld.Find(World))
	{
		if (UScrubbyCleaningProgressComponent* CachedComp = FoundCached->Get())
		{
			if (IsValid(CachedComp))
			{
				return CachedComp;
			}
		}
	}

	if (const AGameStateBase* GS = World->GetGameState())
	{
		if (UScrubbyCleaningProgressComponent* ProgressComp = GS->FindComponentByClass<UScrubbyCleaningProgressComponent>())
		{
			CachedByWorld.Add(World, ProgressComp);
			return ProgressComp;
		}
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (const AActor* Actor = *It)
		{
			if (UScrubbyCleaningProgressComponent* ProgressComp = Actor->FindComponentByClass<UScrubbyCleaningProgressComponent>())
			{
				CachedByWorld.Add(World, ProgressComp);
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

void UScrubbyCleaningProgressComponent::HandleCleanableCompleted(AActor* CleanableActor, EScrubbyDirtType /*CompletedDirtType*/)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	if (CleanableActor)
	{
		const FObjectKey ActorKey(CleanableActor);
		for (TPair<TWeakObjectPtr<UScrubbyCleanableComponent>, FCleanableRegistrationMeta>& Pair : RegisteredCleanableMeta)
		{
			if (Pair.Value.OwnerActorKey == ActorKey)
			{
				Pair.Value.bWasCompleted = true;
			}
		}
	}

	RecalculateCountsFromRegistered();

	UE_LOG(LogScrubbyBooGame, Log,
		TEXT("[CleaningProgress] Completed '%s' -> Garbage=%d/%d remaining, Overall=%.1f%%."),
		*GetNameSafe(CleanableActor),
		CleaningProgress.GarbageRemaining,
		CleaningProgress.GarbageTotal,
		CleaningProgress.WeightedCompletedPercent);
}

void UScrubbyCleaningProgressComponent::HandleCleanableProgressChanged(float /*NewProgress*/)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	RecalculateCountsFromRegistered();
}

void UScrubbyCleaningProgressComponent::HandleCleanableRedirtied(AActor* /*CleanableActor*/, EScrubbyDirtType /*DirtType*/, float /*NewProgress*/)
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
	NewProgress.StainTotal = ArchivedCompletedStainTotal;
	NewProgress.CobwebTotal = ArchivedCompletedCobwebTotal;
	NewProgress.GarbageTotal = ArchivedCompletedGarbageTotal;
	NewProgress.MandatoryTotal = ArchivedCompletedMandatoryTotal;
	NewProgress.TotalWeight = ArchivedCompletedWeight;
	NewProgress.CompletedWeight = ArchivedCompletedWeight;

	for (auto It = RegisteredCleanables.CreateIterator(); It; ++It)
	{
		const UScrubbyCleanableComponent* Cleanable = It->Get();
		if (!IsValid(Cleanable))
		{
			FCleanableRegistrationMeta Meta;
			if (RegisteredCleanableMeta.RemoveAndCopyValue(*It, Meta) && Meta.bWasCompleted)
			{
				const float ArchivedWeight = FMath::Max(0.1f, Meta.TaskWeight);
				ArchivedCompletedWeight += ArchivedWeight;
				NewProgress.TotalWeight += ArchivedWeight;
				NewProgress.CompletedWeight += ArchivedWeight;

				if (Meta.bMandatory)
				{
					++ArchivedCompletedMandatoryTotal;
					++NewProgress.MandatoryTotal;
				}

				switch (Meta.DirtType)
				{
				case EScrubbyDirtType::Stain:
					++ArchivedCompletedStainTotal;
					++NewProgress.StainTotal;
					break;
				case EScrubbyDirtType::Cobweb:
					++ArchivedCompletedCobwebTotal;
					++NewProgress.CobwebTotal;
					break;
				case EScrubbyDirtType::Garbage:
					++ArchivedCompletedGarbageTotal;
					++NewProgress.GarbageTotal;
					break;
				default:
					break;
				}
			}
			It.RemoveCurrent();
			continue;
		}

		const bool bCompleted = Cleanable->IsCompleted();
		const bool bRemaining = !bCompleted;
		const float Weight = FMath::Max(0.1f, Cleanable->GetTaskWeight());
		const float CleanFraction = bCompleted ? 1.0f : FMath::Clamp(Cleanable->GetCleaningProgress(), 0.0f, 1.0f);

		FCleanableRegistrationMeta& Meta = RegisteredCleanableMeta.FindOrAdd(*It);
		Meta.OwnerActorKey = FObjectKey(Cleanable->GetOwner());
		Meta.DirtType = Cleanable->GetDirtType();
		Meta.TaskWeight = Weight;
		Meta.bMandatory = Cleanable->IsMandatory();
		Meta.bWasCompleted = bCompleted;

		NewProgress.TotalWeight += Weight;
		NewProgress.CompletedWeight += Weight * CleanFraction;

		if (Cleanable->IsMandatory())
		{
			++NewProgress.MandatoryTotal;
			if (bRemaining)
			{
				++NewProgress.MandatoryRemaining;
			}
		}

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

	if (InitialBaseTotalWeight <= 0.0f && NewProgress.TotalWeight > 0.0f)
	{
		InitialBaseTotalWeight = NewProgress.TotalWeight;
	}

	const int32 TotalAll = NewProgress.StainTotal + NewProgress.CobwebTotal + NewProgress.GarbageTotal;
	const int32 RemainingAll = NewProgress.StainRemaining + NewProgress.CobwebRemaining + NewProgress.GarbageRemaining;

	NewProgress.bAllCompleted = (NewProgress.MandatoryTotal > 0)
		? (NewProgress.MandatoryRemaining == 0)
		: (TotalAll > 0 && RemainingAll == 0);

	const float RawPercent = (NewProgress.TotalWeight > 0.0f)
		? (NewProgress.CompletedWeight / NewProgress.TotalWeight) * 100.0f
		: 100.0f;

	NewProgress.WeightedCompletedPercent = NewProgress.bAllCompleted
		? 100.0f
		: FMath::Clamp(FMath::Min(RawPercent, 99.9f), 0.0f, 99.9f);

	if (InitialBaseTotalWeight > 0.0f && MaxRedirtyBudgetRatio > 0.0f)
	{
		NewProgress.RedirtyBudgetUsedRatio = FMath::Clamp(
			AccumulatedRedirtyWeight / (InitialBaseTotalWeight * MaxRedirtyBudgetRatio),
			0.0f,
			1.0f);
	}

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
