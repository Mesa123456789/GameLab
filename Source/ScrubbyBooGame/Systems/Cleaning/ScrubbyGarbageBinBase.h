// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "Shared/ScrubbyGrabbableInterface.h"
#include "TimerManager.h"
#include "ScrubbyGarbageBinBase.generated.h"

class AActor;
class APawn;
class UPrimitiveComponent;
struct FHitResult;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyBinDragStateChanged, bool, bIsDragged, int32, ActiveHandCount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyBinGarbageCollected, int32, NewCollectedCount);

/**
 * Thin server-authoritative C++ multiplayer base for BP_GarbageBin.
 * Inherits AStaticMeshActor to preserve Blueprint StaticMeshComponent, physics setup, HandleGrab, and CollectTrigger on reparent.
 * Implements IScrubbyGrabbableInterface (EScrubbyHoldMode::PhysicsDrag) and owns server-authoritative garbage collection.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyGarbageBinBase : public AStaticMeshActor, public IScrubbyGrabbableInterface
{
	GENERATED_BODY()

public:
	AScrubbyGarbageBinBase();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Fires on Server and all Clients whenever drag hand count changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Cleaning")
	FOnScrubbyBinDragStateChanged OnDragStateChanged;

	/** Fires on Server and all Clients whenever a piece of garbage is collected by this bin. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Cleaning")
	FOnScrubbyBinGarbageCollected OnGarbageCollected;

	/** Registers the bin's intake trigger primitive (optional if component is named AutoCollectionZoneComponentName). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Cleaning")
	void RegisterCollectionZone(UPrimitiveComponent* InCollectionZone);

	/** Server-only attempt to collect CandidateActor if it has an uncompleted Garbage UScrubbyCleanableComponent. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Cleaning")
	bool ServerCollectGarbageActor(AActor* CandidateActor, APawn* InstigatorPawn = nullptr);

	/** Returns the replicated total count of garbage items collected into this bin. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	int32 GetCollectedGarbageCount() const { return CollectedGarbageCount; }

	/** Returns the replicated number of hands currently dragging this bin. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	int32 GetActiveDragHandCount() const { return ActiveDragHandCount; }

	/** Returns true while at least one player hand is actively dragging this bin. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	bool IsBeingDragged() const { return ActiveDragHandCount > 0; }

	// ~ IScrubbyGrabbableInterface
	virtual bool CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide Hand, EScrubbyHoldMode& OutPreferredHoldMode) const override;
	virtual bool AllowsMultiPlayerGrab_Implementation() const override;
	virtual void OnServerGrabbed_Implementation(APawn* GrabberPawn, EScrubbyHandSide Hand, int32 TotalHandsOnActor) override;
	virtual void OnServerReleased_Implementation(APawn* PreviousGrabberPawn, EScrubbyHandSide Hand, int32 RemainingHandsOnActor) override;
	virtual void OnServerScrubInputChanged_Implementation(APawn* HolderPawn, bool bScrubHeld) override;

protected:
	/** Component name automatically bound in BeginPlay when Blueprint has not explicitly called RegisterCollectionZone. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	FName AutoCollectionZoneComponentName = FName(TEXT("CollectTrigger"));

	/** When true, multiple players can drag the bin simultaneously. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bAllowMultiPlayerDrag = true;

	/** When true, garbage overlapping the collection zone is collected immediately even if still held in hand. When false, it waits until released. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bCollectWhileHeld = false;

	/** Polling interval (seconds) on Server for garbage released while already inside the collection zone. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float PendingGarbageCheckInterval = 0.15f;

	/** When true, sets StaticMeshComponent collision response to Pawn to Ignore while dragged (restored safely once clear of pawns) across Server and Clients. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bIgnorePawnCollisionWhileDragged = true;

	/** Polling interval (seconds) while waiting to restore Pawn blocking after release if the bin overlaps a player capsule. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning", meta = (ClampMin = "0.05", ClampMax = "0.5"))
	float PawnCollisionRestoreCheckInterval = 0.1f;

	/** Replicated number of hands currently dragging this bin. */
	UPROPERTY(ReplicatedUsing = OnRep_ActiveDragHandCount, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	int32 ActiveDragHandCount = 0;

	/** Replicated number of garbage items collected into this bin. */
	UPROPERTY(ReplicatedUsing = OnRep_CollectedGarbageCount, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	int32 CollectedGarbageCount = 0;

	UFUNCTION()
	void OnRep_ActiveDragHandCount();

	UFUNCTION()
	void OnRep_CollectedGarbageCount();

	/** Blueprint hook fired on Server and all Clients whenever bin drag state changes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Cleaning")
	void BP_OnDragStateChanged(bool bIsDragged, int32 NewActiveHandCount);

	/** Blueprint hook fired on Server and all Clients whenever a piece of garbage is collected (play deposit SFX/VFX here). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Cleaning")
	void BP_OnGarbageCollected(int32 NewCollectedCount);

private:
	UFUNCTION()
	void HandleCollectionZoneBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleCollectionZoneEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	void UnbindCollectionZone();
	void RefreshPendingGarbageTimer();
	void CheckPendingGarbageActors();
	bool IsActorCurrentlyHeld(AActor* CandidateActor) const;
	void ApplyDragPawnCollisionState();
	bool IsOverlappingAnyPawn() const;
	void TryRestorePawnCollision();

	TWeakObjectPtr<UPrimitiveComponent> CollectionZoneComponent;
	TSet<TWeakObjectPtr<AActor>> PendingGarbageActors;
	FTimerHandle PendingGarbageTimerHandle;
	FTimerHandle PawnCollisionRestoreTimerHandle;

	bool bSavedPawnCollisionResponse = false;
	ECollisionResponse SavedPawnCollisionResponse = ECR_Block;
};
