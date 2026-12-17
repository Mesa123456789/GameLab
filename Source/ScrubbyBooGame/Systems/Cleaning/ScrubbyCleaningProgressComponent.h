// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "UObject/ObjectKey.h"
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

	/** Server-only check verifying whether additional re-dirty weight and rollback stay within the round cap. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning|Redirty")
	bool CanAcceptRedirtyWeight(float AdditionalWeight, float EstimatedRollbackPercent = 0.0f) const;

	/** Server-only budget-capped re-dirty of an existing cleanable. Returns true if applied. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Cleaning|Redirty")
	bool TryRedirtyCleanable(UScrubbyCleanableComponent* Cleanable, float NewProgress = 0.0f, bool bBypassCooldown = false);

	/** Server-only budget-capped registration for a newly spawned re-dirty cleanable (e.g., kicked trash or broken prop). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Cleaning|Redirty")
	bool TryRegisterDynamicRedirtyCleanable(UScrubbyCleanableComponent* Cleanable);

	/** Server-only deterministic 1-4 player task scaling (1P=45%, 2P=65%, 3P=85%, 4P=100%) using Seed. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Cleaning")
	void ServerApplyPlayerCountScalingAndSeed(int32 PlayerCount, int32 Seed);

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

	/** C++ fast access to all currently registered cleanables without scanning the world. */
	const TSet<TWeakObjectPtr<UScrubbyCleanableComponent>>& GetRegisteredCleanables() const { return RegisteredCleanables; }

protected:
	/** If true, Server automatically scans the level at BeginPlay for all cleanables. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bAutoScanWorldOnBeginPlay = true;

	/** Maximum fraction of initial base task weight that ghosts/spills/breaks can re-dirty per round (GDD: 10-15%). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning|Redirty", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxRedirtyBudgetRatio = 0.15f;

	/** Maximum overall percentage points a single re-dirty event is allowed to roll back (GDD: <= 5%). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning|Redirty", meta = (ClampMin = "0.0", ClampMax = "100.0"))
	float MaxProgressRollbackPerEvent = 5.0f;

	/** Replicated snapshot of total and remaining counts per category. */
	UPROPERTY(ReplicatedUsing = OnRep_CleaningProgress, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	FScrubbyCleaningProgress CleaningProgress;

	UFUNCTION()
	void OnRep_CleaningProgress();

	UFUNCTION()
	void HandleCleanableCompleted(AActor* CleanableActor, EScrubbyDirtType CompletedDirtType);

	UFUNCTION()
	void HandleCleanableProgressChanged(float NewProgress);

	UFUNCTION()
	void HandleCleanableRedirtied(AActor* CleanableActor, EScrubbyDirtType DirtType, float NewProgress);

private:
	struct FCleanableRegistrationMeta
	{
		FObjectKey OwnerActorKey;
		EScrubbyDirtType DirtType = EScrubbyDirtType::Stain;
		float TaskWeight = 1.0f;
		bool bMandatory = true;
		bool bWasCompleted = false;
	};

	void RecalculateCountsFromRegistered();
	bool HasOwnerAuthority() const;
	static float ComputeRemainingPercent(int32 Total, int32 Remaining);

	TSet<TWeakObjectPtr<UScrubbyCleanableComponent>> RegisteredCleanables;
	TMap<TWeakObjectPtr<UScrubbyCleanableComponent>, FCleanableRegistrationMeta> RegisteredCleanableMeta;
	int32 ArchivedCompletedStainTotal = 0;
	int32 ArchivedCompletedCobwebTotal = 0;
	int32 ArchivedCompletedGarbageTotal = 0;
	int32 ArchivedCompletedMandatoryTotal = 0;
	float ArchivedCompletedWeight = 0.0f;
	bool bAllCompletedBroadcasted = false;
	float InitialBaseTotalWeight = 0.0f;
	float AccumulatedRedirtyWeight = 0.0f;
};
