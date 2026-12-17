// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "ScrubbyCleaningTaskManagerBase.generated.h"

class UScrubbyCleaningProgressComponent;

/**
 * Thin server-authoritative C++ multiplayer base for BP_CleaningTaskManager.
 * Configures bReplicates = true and bAlwaysRelevant = true so all clients and late-joiners
 * receive categorized cleaning task counts regardless of distance from this actor.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyCleaningTaskManagerBase : public AActor
{
	GENERATED_BODY()

public:
	AScrubbyCleaningTaskManagerBase();

	virtual void BeginPlay() override;

	/** Returns the replicated cleaning progress component owned by this manager actor. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	UScrubbyCleaningProgressComponent* GetCleaningProgressComponent() const { return CleaningProgressComponent; }

	/** Returns the latest replicated categorized cleaning progress snapshot. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	FScrubbyCleaningProgress GetReplicatedCleaningProgress() const;

protected:
	/** Replicated match-wide cleaning task scanner and counter component. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	TObjectPtr<UScrubbyCleaningProgressComponent> CleaningProgressComponent;

	/** Blueprint hook fired on Server and all Clients whenever any cleaning category count changes (update WBP_CleaningTask here). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Cleaning")
	void BP_OnCleaningProgressUpdated(const FScrubbyCleaningProgress& Progress);

	/** Blueprint hook fired once on Server and all Clients when all registered cleaning targets reach zero remaining. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Cleaning")
	void BP_OnAllCleaningCompleted();

private:
	UFUNCTION()
	void HandleCleaningProgressUpdated(const FScrubbyCleaningProgress& Progress);

	UFUNCTION()
	void HandleAllCleaningCompleted();
};
