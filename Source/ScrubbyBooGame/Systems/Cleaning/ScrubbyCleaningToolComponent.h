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
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyToolLevelChanged, int32, NewToolLevel);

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

	/** Fires on Server and all Clients whenever ToolLevel changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Cleaning")
	FOnScrubbyToolLevelChanged OnToolLevelChanged;

	/** Server-only setter to apply a player's upgraded equipment level (1..3). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Cleaning")
	void ServerSetToolLevel(int32 NewLevel);

	/** Returns the current replicated equipment level (1..3). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	int32 GetToolLevel() const { return ToolLevel; }

	/** Returns true when this tool is a Mop upgraded to Lv.3, unlocking Mop Counter-Swing (GDD: ม็อบฟาดสวน). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	bool CanMopCounterSwing() const { return TargetDirtType == EScrubbyDirtType::Stain && ToolLevel >= 3; }

	/** Returns effective scrub duration (seconds) after applying ToolLevel speed scaling. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	float GetEffectiveCleaningDuration() const;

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

	/** Extra sphere-overlap padding (cm) around HeadCleanZone so thin ceiling cobwebs and floor stains remain reachable against surfaces. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float CleanZoneExtraReachPadding = 10.0f;

	/** Equipment upgrade level (1..3). Lv.2 speeds up cleaning; Lv.3 Mop unlocks Counter-Swing. */
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_ToolLevel, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning", meta = (ClampMin = "1", ClampMax = "3"))
	int32 ToolLevel = 1;

	/** Duration multiplier at Lv.2 for Mop (3 strokes -> 2 strokes = 0.667). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning|Upgrades", meta = (ClampMin = "0.1", ClampMax = "2.0"))
	float MopLv2DurationMultiplier = 0.667f;

	/** Speed multiplier at Lv.2 for Broom (Cobweb). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning|Upgrades", meta = (ClampMin = "0.5", ClampMax = "5.0"))
	float BroomLv2SpeedMultiplier = 1.35f;

	/** Speed multiplier at Lv.3 for Broom (Cobweb). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning|Upgrades", meta = (ClampMin = "0.5", ClampMax = "5.0"))
	float BroomLv3SpeedMultiplier = 1.75f;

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

	UFUNCTION()
	void OnRep_ToolLevel();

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
