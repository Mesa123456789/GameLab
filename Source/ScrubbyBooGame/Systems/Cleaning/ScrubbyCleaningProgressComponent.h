// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "ScrubbyCleaningProgressComponent.generated.h"

class AActor;
class UScrubbyCleanableComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyCleaningProgressUpdated, const FScrubbyCleaningProgress&, Progress);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnScrubbyAllCleaningCompleted);

/**
 * Replicated match-wide Cleaning Task tracker. Attach to GameState (or BP_CleaningTaskManager with bAlwaysRelevant = true).
 * Server scans and listens to UScrubbyCleanableComponent instances and replicates categorized counts to all clients.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyCleaningProgressComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyCleaningProgressComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	/** Fires on Server and all Clients whenever any cleaning category count changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Cleaning")
	FOnScrubbyCleaningProgressUpdated OnCleaningProgressUpdated;

	/** Fires once on Server and all Clients when all registered cleaning targets reach zero remaining. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Cleaning")
	FOnScrubbyAllCleaningCompleted OnAllCleaningCompleted;

	/** Server-only full scan of all UScrubbyCleanableComponent instances in the current level. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Cleaning")
	void RefreshTotalsFromWorld();

	/** Server-only registration for dynamically spawned cleanables. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Cleaning")
	void RegisterCleanable(UScrubbyCleanableComponent* Cleanable);

	/** Returns the latest replicated categorized cleaning progress snapshot. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	const FScrubbyCleaningProgress& GetCleaningProgress() const { return CleaningProgress; }

	/** Returns remaining Stain percentage in [0.0, 100.0]. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	float GetStainRemainingPercent() const;

	/** Returns remaining Cobweb percentage in [0.0, 100.0]. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	float GetCobwebRemainingPercent() const;

	/** Returns remaining Garbage percentage in [0.0, 100.0]. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	float GetGarbageRemainingPercent() const;

	/** Returns overall completed percentage across all categories in [0.0, 100.0]. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	float GetOverallCompletedPercent() const;

	/** Finds the replicated UScrubbyCleaningProgressComponent in the world (checks GameState first). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning", meta = (WorldContext = "WorldContextObject"))
	static UScrubbyCleaningProgressComponent* FindInWorld(const UObject* WorldContextObject);

protected:
	/** If true, Server automatically scans the level at BeginPlay for all cleanables. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bAutoScanWorldOnBeginPlay = true;

	/** Replicated snapshot of total and remaining counts per category. */
	UPROPERTY(ReplicatedUsing = OnRep_CleaningProgress, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	FScrubbyCleaningProgress CleaningProgress;

	UFUNCTION()
	void OnRep_CleaningProgress();

	UFUNCTION()
	void HandleCleanableCompleted(AActor* CleanableActor, EScrubbyDirtType CompletedDirtType);

private:
	void RecalculateCountsFromRegistered();
	bool HasOwnerAuthority() const;
	static float ComputeRemainingPercent(int32 Total, int32 Remaining);

	TSet<TWeakObjectPtr<UScrubbyCleanableComponent>> RegisteredCleanables;
	bool bAllCompletedBroadcasted = false;
};
