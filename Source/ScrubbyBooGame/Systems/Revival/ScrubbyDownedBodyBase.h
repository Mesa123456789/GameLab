// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shared/ScrubbyGrabbableInterface.h"
#include "TimerManager.h"
#include "ScrubbyDownedBodyBase.generated.h"

class APawn;
class APlayerState;
class USphereComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyDownedBodyRevivalProgress, float, NormalizedProgress, bool, bIsChanneling);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyDownedBodyRevived, APawn*, RevivedPawn, APawn*, ReviverPawn);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyDownedBodyInterrupted, AActor*, Interrupter);

/**
 * Replicated draggable physical vessel spawned when a player becomes Soul-Detached (จิตหลุด).
 * Teammates can drag it to safety and channel a 4-5s Revival Ritual (พิธีคืนร่าง);
 * any ghost with CanInterruptRevivalRitual() == true (all except Child Kuman) interrupts the ritual.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyDownedBodyBase : public AActor, public IScrubbyGrabbableInterface
{
	GENERATED_BODY()

public:
	AScrubbyDownedBodyBase();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Fires on Server and all Clients as revival progress updates [0..1]. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Revival")
	FOnScrubbyDownedBodyRevivalProgress OnRevivalProgressChanged;

	/** Fires on Server and all Clients when the revival completes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Revival")
	FOnScrubbyDownedBodyRevived OnRevivalCompleted;

	/** Fires on Server and all Clients when a ghost or push spell interrupts an active ritual. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Revival")
	FOnScrubbyDownedBodyInterrupted OnRevivalInterrupted;

	/** Server-only initialization binding this body to its Soul-Detached player. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Revival")
	void ServerInitializeForPlayer(APawn* InOwningPawn);

	/** Server-only attempt to begin channeling the 4-5s Revival Ritual. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Revival")
	bool ServerStartRevival(APawn* ReviverPawn);

	/** Server-only stop channeling without penalty (e.g., reviver released input). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Revival")
	void ServerStopRevival(APawn* ReviverPawn);

	/** Server-only interruption by a ghost or teammate Push Spell (resets progress). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Revival")
	void ServerInterruptRevival(AActor* Interrupter = nullptr);

	/** Returns normalized ritual progress [0.0..1.0]. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	float GetRevivalProgress() const { return RevivalProgress; }

	/** Returns true while a teammate is actively channeling the ritual. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	bool IsBeingRevived() const { return bIsBeingRevived; }

	/** Returns the Soul-Detached pawn belonging to this vessel. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	APawn* GetOwningSoulPawn() const { return OwningPawn; }

	// ~ IScrubbyGrabbableInterface
	virtual bool CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide Hand, EScrubbyHoldMode& OutPreferredHoldMode) const override;
	virtual bool AllowsMultiPlayerGrab_Implementation() const override { return true; }

protected:
	/** Physics collider/mesh representing the downed body (PhysicsDrag-enabled). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	/** Interaction sphere for locating/channeling revival on this body. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TObjectPtr<USphereComponent> RevivalTrigger;

	/** Total channel duration (seconds) to complete Revival Ritual (GDD: 4-5s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival", meta = (ClampMin = "1.0", ClampMax = "15.0"))
	float RevivalDurationSeconds = 4.5f;

	/** Maximum distance (cm) allowed between reviver and body during channeling. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival", meta = (ClampMin = "100.0"))
	float MaxReviveDistanceCm = 280.0f;

	/** Proximity (cm) at which an interrupting ghost automatically cancels the ritual. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival", meta = (ClampMin = "80.0"))
	float GhostInterruptRadius = 220.0f;

	/** If true, reviver must hold an AScrubbyRitualItemBase in at least one hand to channel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	bool bRequireRitualItem = false;

	/** Replicated Soul-Detached pawn linked to this body. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TObjectPtr<APawn> OwningPawn = nullptr;

	/** Replicated PlayerState linked to this body. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TObjectPtr<APlayerState> OwningPlayerState = nullptr;

	/** Replicated normalized ritual progress [0..1]. */
	UPROPERTY(ReplicatedUsing = OnRep_RevivalState, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	float RevivalProgress = 0.0f;

	/** Replicated active channeling flag. */
	UPROPERTY(ReplicatedUsing = OnRep_RevivalState, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	bool bIsBeingRevived = false;

	UFUNCTION()
	void OnRep_RevivalState();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnRevivalInterrupted(AActor* Interrupter);

private:
	void TickRevivalServer();
	bool DoesReviverHoldRitualItem(const APawn* ReviverPawn) const;
	AActor* FindInterruptingGhostInRange() const;

	TWeakObjectPtr<APawn> ActiveReviverPawn;
	FTimerHandle RevivalTimerHandle;
};
