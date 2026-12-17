// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ScrubbyGrabRegistrySubsystem.generated.h"

class AActor;
class APawn;

/**
 * Per-world server-side registry tracking which pawn(s) are currently holding each grabbable actor.
 * Prevents two players from grabbing exclusive tools simultaneously while allowing two-hand holds
 * by the same player and optional multi-player shared grabs on heavy objects.
 */
UCLASS()
class SCRUBBYBOOGAME_API UScrubbyGrabRegistrySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Returns true if RequesterPawn is allowed to acquire TargetActor (same-pawn two-hand always permitted). */
	bool CanAcquireActor(AActor* TargetActor, const APawn* RequesterPawn, bool bAllowMultiPlayer) const;

	/** Records one hand hold by HolderPawn on TargetActor and returns the resulting total hand count on that actor. */
	int32 RegisterHold(AActor* TargetActor, APawn* HolderPawn);

	/** Removes one hand hold by HolderPawn from TargetActor and returns the remaining total hand count. */
	int32 UnregisterHold(AActor* TargetActor, APawn* HolderPawn);

	/** Removes all holds owned by HolderPawn (e.g., disconnect, stun, or forced drop) and returns affected actors. */
	void UnregisterAllForPawn(APawn* HolderPawn, TArray<AActor*>& OutReleasedActors);

	/** Returns true if any pawn other than QueryPawn is currently holding TargetActor. */
	bool IsActorHeldByOtherPawn(AActor* TargetActor, const APawn* QueryPawn) const;

	/** Returns the total number of active hand holds across all players on TargetActor. */
	int32 GetTotalHoldCount(AActor* TargetActor) const;

	/** Returns how many hands QueryPawn currently has on TargetActor. */
	int32 GetPawnHoldCount(AActor* TargetActor, const APawn* QueryPawn) const;

	/** Fills OutHolders with the unique valid pawns currently holding TargetActor. */
	void GetHoldersForActor(AActor* TargetActor, TArray<APawn*>& OutHolders) const;

	/** Removes stale/destroyed actor or pawn entries from the registry. */
	void PruneStaleEntries();

private:
	/** Each entry in the value array represents one active hand hold by that pawn. */
	TMap<TWeakObjectPtr<AActor>, TArray<TWeakObjectPtr<APawn>>> ActiveHolds;
};
