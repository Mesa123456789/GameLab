// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shared/ScrubbyGrabbableInterface.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "TimerManager.h"
#include "ScrubbyCleaningToolComponent.generated.h"

class AActor;
class APawn;
class UPrimitiveComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyToolHolderChanged, APawn*, NewHolder, int32, NewHandCount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyToolCleaningActiveChanged, bool, bActive);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyToolScrubTickApplied, AActor*, CleanedActor, float, NewProgress);

/**
 * Replicated component attached to BP_CleaningTool (Mop / CobwebBroom) that owns server-authoritative
 * holder locking, HeadCleanZone overlap scrubbing, and replicated cleaning active state.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyCleaningToolComponent : public UActorComponent, public IScrubbyGrabbableInterface
{
	GENERATED_BODY()

public:
	UScrubbyCleaningToolComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Fires on Server and all Clients when the tool's holder pawn or hand count changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Cleaning")
	FOnScrubbyToolHolderChanged OnHolderChanged;

	/** Fires on Server and all Clients when active scrubbing starts or stops (drive VFX/SFX/animations here). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Cleaning")
	FOnScrubbyToolCleaningActiveChanged OnCleaningActiveChanged;

	/** Fires on Server whenever a scrub tick applies progress to a valid overlapping cleanable target. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Cleaning")
	FOnScrubbyToolScrubTickApplied OnScrubTickApplied;

	/** Registers the tool's HeadCleanZone primitive component (call from BeginPlay in BP_CleaningTool). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Cleaning")
	void RegisterCleanZone(UPrimitiveComponent* InCleanZone);

	/** Returns true if a valid HeadCleanZone primitive component is currently registered. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	bool HasCleanZone() const { return CleanZoneComponent.IsValid(); }

	/** Returns the pawn currently holding this tool (null when dropped). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	APawn* GetCurrentHolder() const { return CurrentHolder; }

	/** Returns the number of hands currently gripping this tool. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	int32 GetHeldHandCount() const { return HeldHandCount; }

	/** Returns true while the server is actively scrubbing matching dirt targets with this tool. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	bool IsCleaningActive() const { return bIsCleaningActive; }

	/** Returns which cleanable category this tool can scrub. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	EScrubbyDirtType GetTargetDirtType() const { return TargetDirtType; }

	// ~ IScrubbyGrabbableInterface
	virtual bool CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide Hand, EScrubbyHoldMode& OutPreferredHoldMode) const override;
	virtual bool AllowsMultiPlayerGrab_Implementation() const override;
	virtual void OnServerGrabbed_Implementation(APawn* GrabberPawn, EScrubbyHandSide Hand, int32 TotalHandsOnActor) override;
	virtual void OnServerReleased_Implementation(APawn* PreviousGrabberPawn, EScrubbyHandSide Hand, int32 RemainingHandsOnActor) override;
	virtual void OnServerScrubInputChanged_Implementation(APawn* HolderPawn, bool bScrubHeld) override;

protected:
	/** Dirt category this tool cleans (e.g., Stain for BP_Mop, Cobweb for BP_CobwebBroom). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	EScrubbyDirtType TargetDirtType = EScrubbyDirtType::Stain;

	/** Total continuous scrub duration (seconds) to clean a target from 0% to 100%. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning", meta = (ClampMin = "0.05"))
	float CleaningDuration = 2.5f;

	/** Server timer interval (seconds) between overlap scrub ticks. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning", meta = (ClampMin = "0.02"))
	float CleaningInterval = 0.1f;

	/** When true, scrubbing requires holding primary use/scrub input (F) in addition to overlapping a target. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bRequireScrubInput = true;

	/** When false, only one player can hold this cleaning tool at a time. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bAllowMultiPlayerGrab = false;

	/** Replicated holder pawn owning this tool. */
	UPROPERTY(ReplicatedUsing = OnRep_CurrentHolder, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	TObjectPtr<APawn> CurrentHolder = nullptr;

	/** Replicated count of hands holding this tool. */
	UPROPERTY(ReplicatedUsing = OnRep_HeldHandCount, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	int32 HeldHandCount = 0;

	/** Replicated flag indicating whether the tool is currently scrubbing a target. */
	UPROPERTY(ReplicatedUsing = OnRep_IsCleaningActive, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bIsCleaningActive = false;

	UFUNCTION()
	void OnRep_CurrentHolder();

	UFUNCTION()
	void OnRep_HeldHandCount();

	UFUNCTION()
	void OnRep_IsCleaningActive();

private:
	void RefreshServerCleaningTimer();
	void StopServerCleaningTimer();
	void PerformServerCleaningTick();
	void SetCleaningActiveOnServer(bool bNewActive);
	bool HasOwnerAuthority() const;

	TWeakObjectPtr<UPrimitiveComponent> CleanZoneComponent;
	bool bScrubInputHeld = false;
	FTimerHandle CleaningTimerHandle;
};
