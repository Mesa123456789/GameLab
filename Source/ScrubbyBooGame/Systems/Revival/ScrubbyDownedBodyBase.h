// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shared/ScrubbyGrabbableInterface.h"
#include "TimerManager.h"
#include "ScrubbyDownedBodyBase.generated.h"

class APawn;
class APlayerState;
class UAnimSequenceBase;
class USceneComponent;
class UScrubbyGrabSyncComponent;
class USkeletalMeshComponent;
class USphereComponent;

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

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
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

	/** Server-only attempt to begin a voice-chant Revival Ritual (requires holding a talisman, floored body, and no interrupting ghost). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Revival")
	bool ServerBeginVoiceRevival(APawn* ReviverPawn);

	/** Server-only completion of a voice-chant Revival Ritual after the chant resolves cleanly. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Revival")
	bool ServerCompleteVoiceRevival(APawn* ReviverPawn);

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

	/** Returns the live world location of the ragdolled body (pelvis bone when simulating, or actor root). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	FVector GetBodyWorldLocation() const;

	/** Returns the ragdoll skeletal mesh representing this downed body. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	USkeletalMeshComponent* GetRagdollMesh() const { return RagdollMesh; }

	/** Returns true while a teammate is carrying this downed body. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	bool IsCarried() const { return bIsCarried; }

	/** Returns maximum distance (cm) allowed between reviver and this body during revival. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	float GetMaxReviveDistanceCm() const { return MaxReviveDistanceCm; }

	/** Returns true if an interrupting ghost is currently within GhostInterruptRadius of this body. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	bool HasInterruptingGhostInRange() const;

	// ~ IScrubbyGrabbableInterface
	virtual bool CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide Hand, EScrubbyHoldMode& OutPreferredHoldMode) const override;
	virtual bool AllowsMultiPlayerGrab_Implementation() const override { return false; }
	virtual bool ManagesOwnHeldPhysics_Implementation() const override { return true; }
	virtual void OnServerGrabbed_Implementation(APawn* GrabberPawn, EScrubbyHandSide Hand, int32 TotalHandsOnActor) override;
	virtual void OnServerReleased_Implementation(APawn* PreviousGrabberPawn, EScrubbyHandSide Hand, int32 RemainingHandsOnActor) override;

protected:
	/** Ragdoll skeletal mesh (root) representing the downed player body. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TObjectPtr<USkeletalMeshComponent> RagdollMesh;

	/** Pelvis/root physics bone tracked for carry grip, revival proximity, and teleport placement. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	FName PelvisBoneName = TEXT("pelvis");

	/** Local offset (cm) applied to RagdollMesh relative to the carrier's hold point so the waist/pelvis sits cleanly at hand height. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	FVector CarriedMeshOffset = FVector(0.0f, 0.0f, -80.0f);

	/** Optional rotation offset applied to the carried body mesh relative to the carry grip point. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	FRotator CarriedMeshRotationOffset = FRotator::ZeroRotator;

	/** If true, keeps the carried body upright (yaw-only, zero pitch/roll) with its grip offset locked straight down in world space so pitching the camera up/down never swings or tilts it out of hand. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	bool bKeepUprightWhileCarried = true;

	/** Optional looping animation/pose played while carried; if null, resets cleanly to reference pose centered on origin. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TObjectPtr<UAnimSequenceBase> CarriedPoseAnimation = nullptr;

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
	UPROPERTY(ReplicatedUsing = OnRep_OwningPawn, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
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

	/** Replicated flag indicating a teammate is currently carrying this body. */
	UPROPERTY(ReplicatedUsing = OnRep_IsCarried, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	bool bIsCarried = false;

	UFUNCTION()
	void OnRep_OwningPawn();

	UFUNCTION()
	void OnRep_RevivalState();

	UFUNCTION()
	void OnRep_IsCarried();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnRevivalInterrupted(AActor* Interrupter);

private:
	void TickRevivalServer();
	void TickVoiceRevivalValidationServer();
	void ExecuteSuccessfulRevivalServer(APawn* Reviver);
	void ApplyAppearanceFromOwningPawn();
	void ConfigureRagdollPhysics();
	void ApplyCarriedRagdollState(bool bNewCarried);
	void TryApplyCarryOffsetToAttachParent();
	void ClearHolderTickPrerequisite();
	bool DoesReviverHoldRitualItem(const APawn* ReviverPawn) const;
	AActor* FindInterruptingGhostInRange() const;

	TWeakObjectPtr<APawn> ActiveReviverPawn;
	TWeakObjectPtr<USceneComponent> LastAppliedCarryAttachParent;
	TWeakObjectPtr<UScrubbyGrabSyncComponent> RegisteredHolderGrabSync;
	FTimerHandle RevivalTimerHandle;
	bool bAppearanceApplied = false;
	bool bVoiceRevivalChannelActive = false;
};
