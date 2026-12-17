// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Grab/ScrubbyGrabRegistrySubsystem.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"

bool UScrubbyGrabRegistrySubsystem::CanAcquireActor(AActor* TargetActor, const APawn* RequesterPawn, bool bAllowMultiPlayer) const
{
	if (!IsValid(TargetActor) || !IsValid(RequesterPawn))
	{
		return false;
	}

	if (bAllowMultiPlayer)
	{
		return true;
	}

	return !IsActorHeldByOtherPawn(TargetActor, RequesterPawn);
}

int32 UScrubbyGrabRegistrySubsystem::RegisterHold(AActor* TargetActor, APawn* HolderPawn)
{
	if (!IsValid(TargetActor) || !IsValid(HolderPawn))
	{
		return 0;
	}

	PruneStaleEntries();

	TArray<TWeakObjectPtr<APawn>>& Holders = ActiveHolds.FindOrAdd(TargetActor);
	Holders.Add(HolderPawn);
	return Holders.Num();
}

int32 UScrubbyGrabRegistrySubsystem::UnregisterHold(AActor* TargetActor, APawn* HolderPawn)
{
	PruneStaleEntries();

	if (!TargetActor)
	{
		return 0;
	}

	TArray<TWeakObjectPtr<APawn>>* Holders = ActiveHolds.Find(TargetActor);
	if (!Holders)
	{
		return 0;
	}

	for (int32 Index = Holders->Num() - 1; Index >= 0; --Index)
	{
		if ((*Holders)[Index].Get() == HolderPawn || !(*Holders)[Index].IsValid())
		{
			Holders->RemoveAtSwap(Index);
			break;
		}
	}

	const int32 RemainingCount = Holders->Num();
	if (RemainingCount <= 0)
	{
		ActiveHolds.Remove(TargetActor);
	}

	return RemainingCount;
}

void UScrubbyGrabRegistrySubsystem::UnregisterAllForPawn(APawn* HolderPawn, TArray<AActor*>& OutReleasedActors)
{
	OutReleasedActors.Reset();
	PruneStaleEntries();

	if (!HolderPawn)
	{
		return;
	}

	TArray<TWeakObjectPtr<AActor>> EmptyKeys;
	for (TPair<TWeakObjectPtr<AActor>, TArray<TWeakObjectPtr<APawn>>>& Pair : ActiveHolds)
	{
		bool bRemovedAny = false;
		for (int32 Index = Pair.Value.Num() - 1; Index >= 0; --Index)
		{
			if (Pair.Value[Index].Get() == HolderPawn)
			{
				Pair.Value.RemoveAtSwap(Index);
				bRemovedAny = true;
			}
		}

		if (bRemovedAny && Pair.Key.IsValid())
		{
			OutReleasedActors.Add(Pair.Key.Get());
		}

		if (Pair.Value.IsEmpty())
		{
			EmptyKeys.Add(Pair.Key);
		}
	}

	for (const TWeakObjectPtr<AActor>& Key : EmptyKeys)
	{
		ActiveHolds.Remove(Key);
	}
}

bool UScrubbyGrabRegistrySubsystem::IsActorHeldByOtherPawn(AActor* TargetActor, const APawn* QueryPawn) const
{
	if (!IsValid(TargetActor))
	{
		return false;
	}

	const TArray<TWeakObjectPtr<APawn>>* Holders = ActiveHolds.Find(TargetActor);
	if (!Holders)
	{
		return false;
	}

	for (const TWeakObjectPtr<APawn>& WeakPawn : *Holders)
	{
		const APawn* Holder = WeakPawn.Get();
		if (IsValid(Holder) && Holder != QueryPawn)
		{
			return true;
		}
	}

	return false;
}

int32 UScrubbyGrabRegistrySubsystem::GetTotalHoldCount(AActor* TargetActor) const
{
	if (!IsValid(TargetActor))
	{
		return 0;
	}

	const TArray<TWeakObjectPtr<APawn>>* Holders = ActiveHolds.Find(TargetActor);
	if (!Holders)
	{
		return 0;
	}

	int32 ValidCount = 0;
	for (const TWeakObjectPtr<APawn>& WeakPawn : *Holders)
	{
		if (WeakPawn.IsValid())
		{
			++ValidCount;
		}
	}
	return ValidCount;
}

int32 UScrubbyGrabRegistrySubsystem::GetPawnHoldCount(AActor* TargetActor, const APawn* QueryPawn) const
{
	if (!IsValid(TargetActor) || !IsValid(QueryPawn))
	{
		return 0;
	}

	const TArray<TWeakObjectPtr<APawn>>* Holders = ActiveHolds.Find(TargetActor);
	if (!Holders)
	{
		return 0;
	}

	int32 Count = 0;
	for (const TWeakObjectPtr<APawn>& WeakPawn : *Holders)
	{
		if (WeakPawn.Get() == QueryPawn)
		{
			++Count;
		}
	}
	return Count;
}

void UScrubbyGrabRegistrySubsystem::GetHoldersForActor(AActor* TargetActor, TArray<APawn*>& OutHolders) const
{
	OutHolders.Reset();
	if (!IsValid(TargetActor))
	{
		return;
	}

	const TArray<TWeakObjectPtr<APawn>>* Holders = ActiveHolds.Find(TargetActor);
	if (!Holders)
	{
		return;
	}

	for (const TWeakObjectPtr<APawn>& WeakPawn : *Holders)
	{
		if (APawn* Holder = WeakPawn.Get())
		{
			if (IsValid(Holder))
			{
				OutHolders.AddUnique(Holder);
			}
		}
	}
}

void UScrubbyGrabRegistrySubsystem::PruneStaleEntries()
{
	TArray<TWeakObjectPtr<AActor>> KeysToRemove;
	for (TPair<TWeakObjectPtr<AActor>, TArray<TWeakObjectPtr<APawn>>>& Pair : ActiveHolds)
	{
		if (!Pair.Key.IsValid())
		{
			KeysToRemove.Add(Pair.Key);
			continue;
		}

		for (int32 Index = Pair.Value.Num() - 1; Index >= 0; --Index)
		{
			if (!Pair.Value[Index].IsValid())
			{
				Pair.Value.RemoveAtSwap(Index);
			}
		}

		if (Pair.Value.IsEmpty())
		{
			KeysToRemove.Add(Pair.Key);
		}
	}

	for (const TWeakObjectPtr<AActor>& Key : KeysToRemove)
	{
		ActiveHolds.Remove(Key);
	}
}
