// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "ScrubbyCleanableComponent.generated.h"

class AActor;
class APawn;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyCleanableProgressChanged, float, NewProgress);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyCleanableCompleted, AActor*, CleanableActor, EScrubbyDirtType, CompletedDirtType);

/**
 * Replicated component attached to Stain, Cobweb, and Garbage Blueprints to synchronize cleaning
 * progress and completion visuals/collision across Server, Clients, and Late-Joiners.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyCleanableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyCleanableComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	/** Fires on Server and all Clients whenever normalized CleaningProgress (0..1) changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Cleaning")
	FOnScrubbyCleanableProgressChanged OnProgressChanged;

	/** Fires once on Server and all Clients when this target finishes cleaning or collection. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Cleaning")
	FOnScrubbyCleanableCompleted OnCompleted;

	/** Server-only increment of cleaning progress (0..1). Returns true when this call completed the target. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Cleaning")
	bool AddCleaningProgress(float DeltaProgress, APawn* InstigatorPawn = nullptr);

	/** Server-only instant completion (e.g., garbage collected into bin or bag). Returns true on first completion. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Cleaning")
	bool CompleteCollection(APawn* InstigatorPawn = nullptr);

	/** Returns normalized cleaning progress in [0.0, 1.0]. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	float GetCleaningProgress() const { return CleaningProgress; }

	/** Returns true once this cleanable target has finished cleaning or collection. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	bool IsCompleted() const { return bIsCompleted; }

	/** Returns which category this cleanable counts toward in the task HUD. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	EScrubbyDirtType GetDirtType() const { return DirtType; }

protected:
	/** Category of this cleanable (Stain, Cobweb, or Garbage). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	EScrubbyDirtType DirtType = EScrubbyDirtType::Stain;

	/** Automatically hides the owning actor on Server and all Clients once completed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bHideOwnerOnComplete = true;

	/** Automatically disables collision on the owning actor on Server and all Clients once completed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bDisableCollisionOnComplete = true;

	/** Normalized progress from 0.0 (dirty) to 1.0 (clean). */
	UPROPERTY(ReplicatedUsing = OnRep_CleaningProgress, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	float CleaningProgress = 0.0f;

	/** Server-authoritative completion flag replicated to all clients and late-joiners. */
	UPROPERTY(ReplicatedUsing = OnRep_IsCompleted, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bIsCompleted = false;

	UFUNCTION()
	void OnRep_CleaningProgress();

	UFUNCTION()
	void OnRep_IsCompleted();

private:
	void ApplyCompletionSideEffects();

	bool bCompletionBroadcasted = false;
};
