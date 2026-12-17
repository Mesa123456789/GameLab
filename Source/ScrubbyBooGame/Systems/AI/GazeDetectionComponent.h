// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "TimerManager.h"
#include "GazeDetectionComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyGazeWatchedChanged, bool, bNowWatched);

/**
 * Optional modular component for stare-reactive ghosts (e.g., freeze when any player has unobstructed sight).
 * Runs server-authoritative gaze checks across all connected players and replicates bIsBeingWatched to all clients.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UGazeDetectionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGazeDetectionComponent();

	/** Fires on both server and clients whenever bIsBeingWatched transitions. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI")
	FOnScrubbyGazeWatchedChanged OnWatchedStateChanged;

	/** Enables or disables server gaze evaluation on this component. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	bool bEnableGazeFreeze = true;

	/** If true, gaze freeze also pauses Attack Warning/Hit phases (classic Weeping Angel behavior). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	bool bFreezeDuringAttack = true;

	/** Maximum distance from a player's camera at which their gaze can freeze this ghost (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI", meta = (ClampMin = "100.0"))
	float MaxGazeDistance = 2500.0f;

	/** Half-angle of each player's viewing cone considered "looking at" the ghost (degrees). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI", meta = (ClampMin = "5.0", ClampMax = "90.0"))
	float PlayerHalfFOVDegrees = 42.0f;

	/** Server polling interval for gaze checks (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI", meta = (ClampMin = "0.02"))
	float CheckIntervalSeconds = 0.08f;

	/** Brief grace buffer before unfreezing so small camera jitters don't cause animation flicker (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI", meta = (ClampMin = "0.0"))
	float UnfreezeGraceSeconds = 0.15f;

	/** Collision channel used for wall/occlusion line traces from player camera to ghost. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	TEnumAsByte<ECollisionChannel> GazeTraceChannel = ECC_Visibility;

	/** Returns true while at least one alive player has unobstructed sight on this ghost. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool IsBeingWatched() const { return bIsBeingWatched; }

	/** Returns how many players are currently staring at this ghost. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	int32 GetWatcherCount() const { return WatcherCount; }

	/** Returns whether gaze freeze should pause the ghost even during Attack states. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI")
	bool ShouldFreezeDuringAttack() const { return bFreezeDuringAttack; }

protected:
	/** Replicated flag indicating at least one player is watching this ghost. */
	UPROPERTY(ReplicatedUsing = OnRep_IsBeingWatched, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	bool bIsBeingWatched = false;

	/** Number of players currently staring at this ghost. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|AI")
	int32 WatcherCount = 0;

	UFUNCTION()
	void OnRep_IsBeingWatched();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	void EvaluateGazeOnServer();
	bool IsPlayerWatchingOwner(const APawn* InPlayerPawn) const;
	void SetWatchedStateOnServer(bool bNewWatched, int32 InWatcherCount);

	FTimerHandle GazeCheckTimerHandle;
	double LastWatchedTimeSeconds = -1.0;
};
