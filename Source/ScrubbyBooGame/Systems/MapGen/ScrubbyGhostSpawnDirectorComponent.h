// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Systems/AI/ScrubbyGhostTypes.h"
#include "Systems/MapGen/ScrubbyMapGenTypes.h"
#include "Systems/Mission/ScrubbyMissionTypes.h"
#include "TimerManager.h"
#include "ScrubbyGhostSpawnDirectorComponent.generated.h"

class AScrubbyMissionGameState;
class UScrubbyMapThemeDataAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyGhostRosterRolled, int32, TotalSlotCount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnScrubbyGhostSlotSpawned, int32, SlotIndex, AActor*, SpawnedGhost, bool, bIsRespawn);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyGhostSlotDespawned, int32, SlotIndex, bool, bWasKilled);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnScrubbyExtractionEscalationStarted);

/**
 * Server-authoritative R.E.P.O.-style Ghost Spawn & Relocation Director.
 * Pre-rolls a difficulty-scaled Tier roster at level start (with optional Tier 3 swarm substitution),
 * spawns ghosts at the furthest room from the Bus/Van (or an explicit preferred room), manages
 * level-scaled Idle Grace and Active Grace windows, pauses off-screen despawn within 20m of any
 * alive player, respawns ghosts safely away from players' current and adjacent rooms, accelerates
 * cooldowns on noise, triples cooldowns on ghost kills, and escalates during ReadyToExtract.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyGhostSpawnDirectorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyGhostSpawnDirectorComponent();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// --- Blueprint Delegates ---

	/** Fired on Server after the tier roster has been rolled at match start. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|GhostDirector")
	FOnScrubbyGhostRosterRolled OnGhostRosterRolled;

	/** Fired on Server whenever a roster slot spawns or relocates/respawns a ghost. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|GhostDirector")
	FOnScrubbyGhostSlotSpawned OnGhostSlotSpawned;

	/** Fired on Server whenever a roster slot's ghost despawns off-screen or is killed externally. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|GhostDirector")
	FOnScrubbyGhostSlotDespawned OnGhostSlotDespawned;

	/** Fired on Server when final extraction escalation begins (ReadyToExtract). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|GhostDirector")
	FOnScrubbyExtractionEscalationStarted OnExtractionEscalationStarted;

	// --- Server Lifecycle API ---

	/** Initializes and starts the director on the server for a freshly generated map layout. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|GhostDirector")
	void StartDirector(
		const UScrubbyMapThemeDataAsset* Theme,
		const FScrubbyMapGenLayout& Layout,
		const FTransform& GeneratorTransform,
		EScrubbyMissionDifficulty Difficulty,
		int32 MatchSeed);

	/** Stops all director timers, unbinds global hooks, and destroys active director-managed ghosts. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|GhostDirector")
	void StopAndClearDirector();

	/** Marks an active ghost as killed (applies 3x respawn cooldown multiplier and emits despawn event). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|GhostDirector")
	void NotifyGhostKilled(AActor* GhostActor);

	/** Reduces remaining RespawnCooldown timers across cooling slots (rate-limited by config). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|GhostDirector")
	void NotifyNoiseEvent(FVector NoiseLocation, float Loudness = 1.0f);

	/** Immediately escalates timers (<= 1s respawns) and starts silent extraction pings toward alive players. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|GhostDirector")
	void TriggerExtractionEscalation();

	/** Returns true while the director is actively running on the server. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|GhostDirector")
	bool IsDirectorRunning() const { return bIsRunning; }

	/** Returns number of roster slots rolled for this match. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|GhostDirector")
	int32 GetRosterSlotCount() const { return Slots.Num(); }

	/** Returns count of currently spawned live ghost actors managed by this director. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|GhostDirector")
	int32 GetActiveGhostCount() const;

	/** Returns a readable server-side diagnostic string of every slot's state and timer. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|GhostDirector")
	FString BuildDebugStatusString() const;

	// --- Pure Deterministic Helpers (Also Unit-Tested) ---

	/** Resolves difficulty roster counts + equal-weight tier rolls + Tier 3 swarm substitutions. */
	static TArray<FScrubbyGhostPoolEntry> RollRosterEntries(
		const FScrubbyGhostDirectorConfig& Config,
		EScrubbyMissionDifficulty Difficulty,
		FRandomStream& Stream);

	/** Computes match-time-decayed respawn cooldown, multiplied by KillRespawnCooldownMultiplier if killed. */
	static float ComputeDecayedRespawnCooldown(
		const FScrubbyGhostDirectorConfig& Config,
		float ElapsedMatchSeconds,
		FRandomStream& Stream,
		bool bWasKilled);

	/** Returns the non-start PlacedRoom index furthest in 2D from AnchorWorldLoc. */
	static int32 FindFurthestRoomIndexFromAnchor(
		const FScrubbyMapGenLayout& Layout,
		const FVector& AnchorWorldLoc,
		const FTransform& GeneratorTransform = FTransform::Identity);

	/** Returns all non-start PlacedRoom indices sorted descending by 2D distance from AnchorWorldLoc. */
	static TArray<int32> GatherRoomsSortedFurthestFromAnchor(
		const FScrubbyMapGenLayout& Layout,
		const FVector& AnchorWorldLoc,
		const FTransform& GeneratorTransform = FTransform::Identity,
		bool bExcludePuppetSpawnRoom = false);

	/**
	 * Returns all non-start PlacedRoom indices safe for relocation respawns:
	 * strictly excludes every alive player's current room and its graph/door-adjacent rooms.
	 */
	static TArray<int32> GatherSafeRespawnRoomIndices(
		const FScrubbyMapGenLayout& Layout,
		const TArray<FVector>& AlivePlayerLocations,
		const FTransform& GeneratorTransform = FTransform::Identity);

	/** Computes the world-space floor center of Layout.PlacedRooms[RoomIndex] from grid coordinates + GeneratorTransform. */
	static FVector ComputeRoomWorldCenter(
		const FScrubbyMapGenLayout& Layout,
		const FTransform& GeneratorTransform,
		int32 RoomIndex);

private:
	struct FDirectorSlot
	{
		FScrubbyGhostPoolEntry PoolEntry;
		TSubclassOf<AActor> ResolvedGhostClass;
		EScrubbyGhostSlotState State = EScrubbyGhostSlotState::PendingInitialSpawn;
		TWeakObjectPtr<AActor> ActiveActor;
		int32 AssignedInitialRoomIndex = INDEX_NONE;
		float TimerRemaining = 0.0f;
		float PendingIdleGraceDuration = 0.0f;
		bool bDespawnedIntentionally = false;
	};

	void TickDirector();
	void SendSilentExtractionPings();
	void WakeAllIdleGraceSlots();
	void TransitionSlotToRespawnCooldown(int32 SlotIndex, bool bWasKilled);
	AActor* SpawnGhostForSlot(int32 SlotIndex, int32 RoomIndex, bool bStartDormantIdle);
	int32 FindPreferredRoomIndex(const FScrubbyGhostPoolEntry& Entry) const;
	int32 ResolveInitialSpawnRoomIndex(const FScrubbyGhostPoolEntry& Entry) const;
	TArray<FVector> GatherAlivePlayerLocations(TArray<APawn*>* OutAlivePawns = nullptr) const;
	float PickRange(float MinVal, float MaxVal);
	void UnbindExternalHooks();

	void HandleGlobalNoiseReported(UWorld* World, FVector NoiseLocation, float Loudness, AActor* NoiseInstigator);

	UFUNCTION()
	void HandleManagedGhostStateChanged(EScrubbyGhostState NewState, EScrubbyGhostState OldState);

	UFUNCTION()
	void HandleMissionPhaseChanged(EScrubbyMissionPhase NewPhase);

	FScrubbyGhostDirectorConfig CachedConfig;
	FScrubbyMapGenLayout CachedLayout;
	FTransform CachedGeneratorTransform = FTransform::Identity;
	EScrubbyMissionDifficulty CachedDifficulty = EScrubbyMissionDifficulty::Normal;
	FRandomStream DirectorStream;

	TArray<FDirectorSlot> Slots;
	bool bIsRunning = false;
	bool bExtractionEscalated = false;
	double DirectorStartServerTime = 0.0;
	double LastNoiseReductionServerTime = -1000.0;

	FTimerHandle DirectorTickTimerHandle;
	FTimerHandle ExtractionPingTimerHandle;
	FDelegateHandle NoiseDelegateHandle;
	TWeakObjectPtr<AScrubbyMissionGameState> BoundMissionGameState;
};
