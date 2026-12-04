// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "ScrubbyCleanableBase.generated.h"

class AActor;
class APawn;
class UScrubbyCleanableComponent;

/**
 * Thin server-authoritative C++ multiplayer base for BP_Stain, BP_Cobweb, and BP_Garbage.
 * Inherits AStaticMeshActor to preserve Blueprint StaticMeshComponent, materials, and physics on reparent.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyCleanableBase : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	AScrubbyCleanableBase();

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;

	/** Returns the replicated cleanable progress/completion component owned by this actor. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	UScrubbyCleanableComponent* GetCleanableComponent() const { return CleanableComponent; }

	/** Server-only convenience helper forwarding normalized progress increment (0..1) to CleanableComponent. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Cleaning")
	bool ApplyServerCleaningProgress(float DeltaProgress, APawn* InstigatorPawn = nullptr);

	/** Server-only convenience helper marking this cleanable complete (e.g., garbage collected). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Cleaning")
	bool CompleteServerCollection(APawn* InstigatorPawn = nullptr);

protected:
	/** Replicated cleaning progress (0..1) and completion state component. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Components")
	TObjectPtr<UScrubbyCleanableComponent> CleanableComponent;

	/** When true and CleanableComponent DirtType is Garbage, automatically enables Movable + ReplicateMovement for physics pickup sync. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Replication")
	bool bAutoReplicateMovementForGarbage = true;

	/** Blueprint hook fired on Server and all Clients whenever normalized CleaningProgress (0..1) changes (update material opacity here). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Cleaning")
	void BP_OnCleanableProgressChanged(float NewProgress);

	/** Blueprint hook fired once on Server and all Clients when this cleanable finishes cleaning or collection. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Cleaning")
	void BP_OnCleanableCompleted(EScrubbyDirtType CompletedDirtType);

private:
	UFUNCTION()
	void HandleProgressChanged(float NewProgress);

	UFUNCTION()
	void HandleCompleted(AActor* CleanableActor, EScrubbyDirtType CompletedDirtType);
};
