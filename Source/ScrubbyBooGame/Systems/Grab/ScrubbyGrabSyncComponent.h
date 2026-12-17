// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "ScrubbyGrabSyncComponent.generated.h"

class AActor;
class APawn;
class APlayerController;
class UPhysicsHandleComponent;
class UPrimitiveComponent;
class USceneComponent;
class UObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyLocalPlayerReady, APlayerController*, LocalController);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyHandStateChanged, EScrubbyHandSide, Hand, const FScrubbyHandSyncState&, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyScrubbingChanged, bool, bNewScrubbing);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnScrubbyGrabRejected, EScrubbyHandSide, Hand, AActor*, TargetActor, const FString&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyHeldItemImpact, const FScrubbySwingImpactInfo&, ImpactInfo);

struct FScrubbyShaftSampleState
{
	FVector PrevLoc = FVector::ZeroVector;
	FVector SmoothedRelVel = FVector::ZeroVector;
	FVector SmoothedWorldVel = FVector::ZeroVector;
	FVector LastRelDir = FVector::ZeroVector;
	float AccumulatedRelArc = 0.0f;
	bool bInitialized = false;

	void Reset()
	{
		PrevLoc = FVector::ZeroVector;
		SmoothedRelVel = FVector::ZeroVector;
		SmoothedWorldVel = FVector::ZeroVector;
		LastRelDir = FVector::ZeroVector;
		AccumulatedRelArc = 0.0f;
		bInitialized = false;
	}
};

struct FScrubbyHandSwingFilter
{
	FScrubbyShaftSampleState Samples[3];

	void ResetSamples()
	{
		for (FScrubbyShaftSampleState& Sample : Samples)
		{
			Sample.Reset();
		}
	}
};

struct FScrubbyLocalAntiClipState
{
	TWeakObjectPtr<USceneComponent> LastAttachParent;
	TWeakObjectPtr<AActor> LastEvaluatedHeldActor;
	FVector LastAppliedLocalOffset = FVector::ZeroVector;
	FVector LastPostClampRelLocation = FVector::ZeroVector;
	FVector SmoothedWorldPullback = FVector::ZeroVector;
	FVector LastEvaluatedDesiredWorldLoc = FVector::ZeroVector;
	FVector LastEvaluatedOwnerLoc = FVector::ZeroVector;
	FVector LastSafeWorldLoc = FVector::ZeroVector;
	bool bHasState = false;
	bool bHasEvaluatedSafeLoc = false;

	void Reset()
	{
		LastAttachParent.Reset();
		LastEvaluatedHeldActor.Reset();
		LastAppliedLocalOffset = FVector::ZeroVector;
		LastPostClampRelLocation = FVector::ZeroVector;
		SmoothedWorldPullback = FVector::ZeroVector;
		LastEvaluatedDesiredWorldLoc = FVector::ZeroVector;
		LastEvaluatedOwnerLoc = FVector::ZeroVector;
		LastSafeWorldLoc = FVector::ZeroVector;
		bHasState = false;
		bHasEvaluatedSafeLoc = false;
	}
};

struct FScrubbyHeldGeometryCache
{
	TWeakObjectPtr<AActor> CachedActor;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> SolidPrimitives;
	TWeakObjectPtr<USceneComponent> HeadCleanZoneComp;
	TWeakObjectPtr<USceneComponent> GripPointAComp;

	void Reset()
	{
		CachedActor.Reset();
		SolidPrimitives.Reset();
		HeadCleanZoneComp.Reset();
		GripPointAComp.Reset();
	}
};

struct FScrubbyDeferredPawnRestore
{
	TWeakObjectPtr<UPrimitiveComponent> Primitive;
	TWeakObjectPtr<AActor> ReleasedActor;
	ECollisionResponse SavedPawnResponse = ECR_Block;
	double NextCheckTime = 0.0;
	double ExpireTime = 0.0;
};

/**
 * Replicated component owned by AScrubbyPlayerBase (or attached to BP_PlayerFoundation) to synchronize
 * Left/Right hand grab states, cleaning tool notifications, server-authoritative held-actor transforms,
 * server-side physics drag handles, and remote IK targets across clients.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyGrabSyncComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyGrabSyncComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Fires once on the locally controlled client (even if Controller replicates after BeginPlay / Seamless Travel). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Grab")
	FOnScrubbyLocalPlayerReady OnLocalPlayerReady;

	/** Fires on Server and all Clients whenever Left or Right hand grab state changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Grab")
	FOnScrubbyHandStateChanged OnHandStateChanged;

	/** Fires on Server and all Clients whenever primary scrub input state toggles. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Grab")
	FOnScrubbyScrubbingChanged OnScrubbingChanged;

	/** Fires on the owning client if the server rejects a grab request (e.g., locked by another player or out of reach). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Grab")
	FOnScrubbyGrabRejected OnGrabRejected;

	/** Fires on Server and all Clients whenever a swung held tool/item strikes a teammate, ghost, or physics prop. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Grab")
	FOnScrubbyHeldItemImpact OnHeldItemImpact;

	/** Owning client / Blueprint entry point to request grabbing TargetActor with the specified hand. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Grab")
	void RequestGrab(EScrubbyHandSide Hand, AActor* TargetActor, UPrimitiveComponent* TargetComponent = nullptr, EScrubbyHoldMode RequestedHoldMode = EScrubbyHoldMode::GenericCameraHold);

	/** Owning client / Blueprint entry point to release whatever the specified hand is holding or dragging. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Grab")
	void RequestRelease(EScrubbyHandSide Hand);

	/** Owning client / Blueprint entry point to update whether a hand is extending toward a target. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Grab")
	void RequestSetReaching(EScrubbyHandSide Hand, bool bReaching);

	/**
	 * Owning client / Blueprint entry point for a timed empty-air reach pulse (used in Toggle Grab mode).
	 * Extends the hand toward the cursor and automatically retracts after Duration if nothing was grabbed.
	 */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Grab")
	void TriggerEmptyReachPulse(EScrubbyHandSide Hand, float Duration = -1.0f);

	/**
	 * Computes live first-person visual reach endpoints and smooth extension alpha (0..1) for a hidden-body FPS hand or grab beam.
	 * Returns true while the hand is actively extending, reaching, or holding an actor.
	 */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	bool GetLocalReachVisualState(
		EScrubbyHandSide Hand,
		FVector& OutWorldStart,
		FVector& OutWorldEnd,
		float& OutExtendAlpha,
		bool& bOutIsHolding) const;

	/** Owning client / Blueprint entry point to update primary scrub/use input (e.g., holding F). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Grab")
	void RequestSetScrubInput(bool bScrubHeld);

	/** Submits local world-space IK/drag target transforms at HoldTargetSendRateHz while reaching or holding. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Grab")
	void SubmitLocalHoldTargets(bool bHasLeft, FVector LeftLoc, FRotator LeftRot, bool bHasRight, FVector RightLoc, FRotator RightRot, float AimPitch);

	/**
	 * Optional explicit world-space transform for the actor held by Hand (throttled at HoldTargetSendRateHz).
	 * Use when the held actor's pivot/orientation (e.g., floor-tilted BP_Mop) differs from the hand IK grip point.
	 * When not called, bDriveHeldActorTransformOnServer falls back to SubmitLocalHoldTargets.
	 */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Grab")
	void SubmitLocalHeldActorTransform(EScrubbyHandSide Hand, FVector ActorLocation, FRotator ActorRotation);

	/**
	 * Submits the desired world-space pull target for an active EScrubbyHoldMode::PhysicsDrag handle
	 * (e.g., BP_GarbageBin or future draggable props), decoupled from visual hand-IK targets.
	 * When bControlRotation is false (default), updates target location only so floor-dragged props stay naturally upright.
	 */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Grab")
	void SubmitLocalPhysicsDragTarget(EScrubbyHandSide Hand, FVector TargetLocation, FRotator TargetRotation = FRotator::ZeroRotator, bool bControlRotation = false);

	/** Server-only forced release of both hands (auto-called on EndPlay/UnPossessed; callable by Ghost AI hits/stuns). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Grab")
	void ForceDropAll();

	/** Server-only forced release of any hand currently holding TargetActor (e.g., garbage collected into bin). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Grab")
	void ForceReleaseActor(AActor* TargetActor);

	/** Triggers an immediate local-controller readiness check (called by AScrubbyPlayerBase on possession/controller replication). */
	void NotifyControllerChanged();

	/** Returns the replicated grab state for the given hand. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	FScrubbyHandSyncState GetHandState(EScrubbyHandSide Hand) const;

	/** Returns true when the given hand is either reaching or holding/dragging an actor. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	bool IsHandActive(EScrubbyHandSide Hand) const;

	/** Returns true when the given hand is currently holding or dragging an actor. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	bool IsHandHolding(EScrubbyHandSide Hand) const;

	/** Returns the replicated actor currently held by the given hand, or nullptr if empty. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	AActor* GetHeldActor(EScrubbyHandSide Hand) const;

	/** Returns true when both hands of this player are holding the exact same valid actor. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	bool IsHoldingTwoHanded() const;

	/** Returns the current replicated scrub input state. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	bool IsScrubbing() const { return bIsScrubbing; }

	/** Returns smoothed remote world-space hand IK target for non-owning observers (ABP_PlayerGrabIK). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	bool GetSmoothedRemoteHandTarget(EScrubbyHandSide Hand, FVector& OutLocation, FRotator& OutRotation) const;

	/**
	 * Convenience IK query for ABP_PlayerGrabIK on remote observers.
	 * Returns smoothed remote hand target when active, falling back to the held component/actor location on late-join/first frame.
	 */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	bool GetHandIKContact(EScrubbyHandSide Hand, FVector& OutWorldLocation, FRotator& OutWorldRotation) const;

	/** Returns smoothed remote aim pitch in degrees for non-owning third-person arm/spine animation. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	float GetSmoothedRemoteAimPitch() const { return SmoothedAimPitch; }

	/** Local helper check mirroring server acquisition rules (used for crosshair/assisted grab filtering). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	bool CanLocallyGrabActor(AActor* CandidateActor) const;

	/** Returns true once OnLocalPlayerReady has fired on the owning local client. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	bool IsLocalSetupReady() const { return bLocalSetupReady; }

	/** Pulls a desired world-space held location back slightly if it pokes into another player's capsule. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Grab")
	FVector ComputeSafeHeldLocation(FVector DesiredWorldLocation, AActor* HeldActor = nullptr, float ProbeRadius = 16.0f) const;

protected:
	/** Maximum server-validated reach distance (cm) from player pawn to target component/actor (includes latency buffer). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "50.0", ClampMax = "600.0"))
	float MaxGrabReachDistance = 260.0f;

	/** Maximum distance (cm) before an active server physics drag handle auto-releases. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "100.0", ClampMax = "800.0"))
	float MaxPhysicsDragDistance = 300.0f;

	/** Network send cap (Hz) for unreliable world-space hold/drag target updates from the owning client. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "5.0", ClampMax = "60.0"))
	float HoldTargetSendRateHz = 20.0f;

	/** Interpolation speed on remote observers smoothing RemoteAimState into ABP_PlayerGrabIK. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "1.0", ClampMax = "40.0"))
	float RemoteAimInterpSpeed = 16.0f;

	/** Default multi-player grab permission when target does not implement IScrubbyGrabbableInterface. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bDefaultAllowMultiPlayerGrab = false;

	/** When false, prevents the same player's Left and Right hands from grabbing the same actor simultaneously. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bAllowSamePlayerTwoHandGrab = false;

	/** When true, the server drives the world transform of actors held in GenericCameraHold or ToolGrip modes so movement replicates to all players. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bDriveHeldActorTransformOnServer = true;

	/** When true, switches solid physics primitives on held GenericCameraHold/ToolGrip actors to QueryOnly and ignores Pawn blocking across Server and all Clients while held, restoring originals on release. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bDisableHeldActorSolidCollision = true;

	/** When true, physics simulation is temporarily disabled on GenericCameraHold/ToolGrip actors while held and restored on final release. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bDisableHeldActorPhysics = true;

	/** When true, temporarily pauses local ReplicateMovement on the owning client while holding a GenericCameraHold/ToolGrip actor so stale server movement packets do not fight local attachment or mop tilt. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bPauseClientMovementRepWhileHolding = true;

	/** Server-side interpolation speed (0 = instant snap) when driving held actor transforms under bDriveHeldActorTransformOnServer. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float HeldActorServerInterpSpeed = 25.0f;

	/** Maximum distance (cm) from player pawn that a server-driven held actor may be positioned (clamped radially on server). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "50.0", ClampMax = "600.0"))
	float MaxHeldActorDistance = 260.0f;

	/** When true, EScrubbyHoldMode::PhysicsDrag requests drive a server-authoritative PhysicsHandleComponent. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bEnableServerPhysicsDrag = true;

	/** Linear stiffness applied to the server-side physics drag handle. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "10.0"))
	float ServerPhysicsHandleLinearStiffness = 750.0f;

	/** Linear damping applied to the server-side physics drag handle. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "1.0"))
	float ServerPhysicsHandleLinearDamping = 200.0f;

	/** Brief grace window (seconds) holding remote arm IK pose across transient packet jitter so SetGrabArmPhysics does not flicker. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float RemoteIKReleaseGraceSeconds = 0.08f;

	/** Fraction of owner pawn velocity inherited by a released physics prop so tossing garbage into the bin feels natural. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DropInheritedVelocityScale = 0.4f;

	/** Maximum inherited release speed (cm/s) applied to dropped physics props on the server. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "800.0"))
	float MaxDropInheritedSpeed = 250.0f;

	/** When true, pulls held actors clear of blocking walls/floors before re-enabling physics on server release. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bPreventDropWallPenetration = true;

	/** When true, gives tall thin props (e.g., BP_Mop / BP_CobwebBroom) a gentle nudge if dropped nearly upright so they do not balance vertically. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bTipUprightTallPropsOnDrop = true;

	/** When true, fast swings of held QueryOnly tools/items dispatch bonk impacts against teammates, ghosts, and physics props on the server. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bEnableHeldSwingImpacts = true;

	/** Minimum tip swing speed (cm/s) required before a held item triggers a swing impact. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "50.0", ClampMax = "2000.0"))
	float SwingImpactMinSpeed = 260.0f;

	/** Tip swing speed (cm/s) that maps to maximum prop/bonk impulse. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "150.0", ClampMax = "4000.0"))
	float SwingImpactMaxSpeed = 1000.0f;

	/** Per-target cooldown (seconds) between repeated swing impacts from this player. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float SwingImpactCooldownSeconds = 0.35f;

	/** Brief grace period (seconds) after grabbing before swing impacts start checking (prevents pickup snap bonks). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SwingGraceAfterGrabSeconds = 0.15f;

	/** Sphere sweep radius (cm) used around the held item tip when detecting swing impacts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "5.0", ClampMax = "60.0"))
	float SwingSweepRadius = 22.0f;

	/** Minimum network send rate (Hz) used by clients for held-actor transforms so swings feel crisp in multiplayer. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "15.0", ClampMax = "60.0"))
	float HeldActorTransformSendRateHz = 35.0f;

	/** Minimum directional relative swing arc distance (cm) required before triggering a full bonk (filters out mouse micro-jitter). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "200.0"))
	float MinSwingArcDistance = 28.0f;

	/** Decay window (seconds) for directional swing arc accumulation; older small movements fade out. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.03", ClampMax = "0.5"))
	float SwingArcDecaySeconds = 0.14f;

	/** Sphere sweep radius (cm) used along mid/near shaft segments of long held tools (e.g., BP_Mop / BP_CobwebBroom). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "5.0", ClampMax = "40.0"))
	float ShaftSweepRadius = 15.0f;

	/** Cooldown interval (seconds) between continuous smooth slow-push nudges on the same target. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.02", ClampMax = "0.5"))
	float SlowPushIntervalSeconds = 0.06f;

	/** Distance (cm) in front of the local camera that an empty hand stretches when reaching toward the cursor. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab|Reach", meta = (ClampMin = "40.0", ClampMax = "300.0"))
	float EmptyReachDistance = 135.0f;

	/** Lateral offset (cm) from camera center for left (-) and right (+) visual reach start/end points. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab|Reach", meta = (ClampMin = "0.0", ClampMax = "80.0"))
	float EmptyReachSideOffset = 18.0f;

	/** Vertical offset (cm) from camera center so the reaching hand/beam stays below the crosshair dot. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab|Reach", meta = (ClampMin = "-80.0", ClampMax = "40.0"))
	float EmptyReachVerticalOffset = -12.0f;

	/** Smooth extension/retraction speed for GetLocalReachVisualState OutExtendAlpha. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab|Reach", meta = (ClampMin = "1.0", ClampMax = "40.0"))
	float EmptyReachInterpSpeed = 14.0f;

	/** Default pulse duration (seconds) when clicking empty air in Toggle Grab mode. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab|Reach", meta = (ClampMin = "0.08", ClampMax = "2.0"))
	float DefaultEmptyReachPulseDuration = 0.35f;

	/** When true, automatically submits camera-ray IK targets while reaching empty air so teammates see 3P arms stretch. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab|Reach")
	bool bAutoSubmitEmptyReachTargets = true;

	/** Gentle horizontal nudge speed (cm/s) applied to characters when slowly pushing them with a held tool or shaft. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "350.0"))
	float SlowPushCharacterSpeed = 165.0f;

	/** Gentle delta speed (cm/s) applied to loose physics props when slowly pushing them with a held tool or shaft. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "300.0"))
	float SlowPushPropDeltaSpeed = 75.0f;

	/** Maximum speed (cm/s) a loose physics prop can reach from continuous slow pushing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "20.0", ClampMax = "500.0"))
	float MaxSlowPushPropSpeed = 180.0f;

	/** Minimum velocity change (cm/s) imparted when batting a loose physics prop. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "1000.0"))
	float PropBonkMinDeltaSpeed = 180.0f;

	/** Maximum velocity change (cm/s) imparted when batting a loose physics prop. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "1500.0"))
	float PropBonkMaxDeltaSpeed = 480.0f;

	/** Hard post-hit linear speed clamp (cm/s) on batted physics props so they never launch into orbit. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "50.0", ClampMax = "2000.0"))
	float MaxPropPostHitSpeed = 650.0f;

	/** When true, swing impacts report a hearing noise event so loud bonks attract nearby ghosts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bEmitNoiseOnSwingImpact = true;

	/** Maximum hearing loudness emitted on full-speed swing impacts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "5.0"))
	float SwingImpactNoiseLoudness = 0.85f;

	/** Maximum range (cm) of the hearing noise emitted on swing impacts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "5000.0"))
	float SwingImpactNoiseMaxRange = 1400.0f;

	/** When true, pulls held item transforms back slightly if they poke straight into another player's capsule. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bPreventHeldClipIntoOtherPawns = false;

	/** Sphere probe radius (cm) used for slow-poke pawn capsule anti-clip pullback. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "4.0", ClampMax = "40.0"))
	float HeldPawnPullbackRadius = 16.0f;

	/** Extra pullback clearance (cm) kept between a held item and another player's capsule. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "40.0"))
	float HeldPawnPullbackMargin = 10.0f;

	/** Maximum per-frame DeltaTime (seconds) used for interpolation and held-actor updates during host/client hitches. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.016", ClampMax = "0.2"))
	float MaxTickDeltaTime = 0.05f;

	/** Maximum linear speed (cm/s; 0 disables) on server-side PhysicsDrag bodies, sized to allow swinging while stopping lag explosions. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "5000.0"))
	float MaxPhysicsDragLinearSpeed = 2200.0f;

	/** Maximum angular speed (deg/s; 0 disables) on server-side PhysicsDrag bodies. Disabled by default so bin spinning/swinging never glitches. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.0", ClampMax = "2000.0"))
	float MaxPhysicsDragAngularSpeedDeg = 0.0f;

	/** Server frames exceeding this duration (seconds) skip swing bonk detection and re-anchor held tool samples cleanly. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "0.033", ClampMax = "0.25"))
	float MaxSwingValidDeltaTime = 0.1f;

	/** Single-tick held-tool sample displacement (cm) above this threshold is treated as a teleport/lag snap rather than a swing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Grab", meta = (ClampMin = "40.0", ClampMax = "400.0"))
	float MaxSwingStepDistance = 120.0f;

	/** Replicated state for the player's left hand. */
	UPROPERTY(ReplicatedUsing = OnRep_LeftHandState, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	FScrubbyHandSyncState LeftHandState;

	/** Replicated state for the player's right hand. */
	UPROPERTY(ReplicatedUsing = OnRep_RightHandState, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	FScrubbyHandSyncState RightHandState;

	/** Replicated scrubbing/use input flag (e.g., holding F). */
	UPROPERTY(ReplicatedUsing = OnRep_IsScrubbing, BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bIsScrubbing = false;

	/** Replicated remote aim & IK targets sent to non-owning clients. */
	UPROPERTY(ReplicatedUsing = OnRep_RemoteAimState)
	FScrubbyRemoteAimState RemoteAimState;

	UFUNCTION()
	void OnRep_LeftHandState();

	UFUNCTION()
	void OnRep_RightHandState();

	UFUNCTION()
	void OnRep_IsScrubbing();

	UFUNCTION()
	void OnRep_RemoteAimState();

	UFUNCTION(Server, Reliable)
	void Server_RequestGrab(EScrubbyHandSide Hand, AActor* TargetActor, UPrimitiveComponent* TargetComponent, EScrubbyHoldMode RequestedHoldMode);

	UFUNCTION(Server, Reliable)
	void Server_RequestRelease(EScrubbyHandSide Hand);

	UFUNCTION(Server, Reliable)
	void Server_SetReaching(EScrubbyHandSide Hand, bool bReaching);

	UFUNCTION(Server, Reliable)
	void Server_SetScrubInput(bool bScrubHeld);

	UFUNCTION(Server, Unreliable)
	void Server_UpdateHoldTargets(const FScrubbyRemoteAimState& NewAimState);

	UFUNCTION(Server, Unreliable)
	void Server_UpdateHeldActorTransform(EScrubbyHandSide Hand, FVector_NetQuantize10 ActorLocation, FRotator ActorRotation);

	UFUNCTION(Server, Unreliable)
	void Server_UpdatePhysicsDragTarget(EScrubbyHandSide Hand, FVector_NetQuantize10 TargetLocation, FRotator TargetRotation, bool bControlRotation);

	UFUNCTION(Client, Unreliable)
	void Client_NotifyGrabRejected(EScrubbyHandSide Hand, AActor* TargetActor, const FString& Reason);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnHeldItemImpact(AActor* SwungActor, AActor* HitActor, FVector_NetQuantize10 ImpactLocation, FVector_NetQuantize10 SwingVelocity, float SwingSpeed, float SwingArcDistance, EScrubbyImpactTargetKind TargetKind);

private:
	void TryInitializeLocalPlayer();
	FScrubbyHandSyncState& GetMutableHandState(EScrubbyHandSide Hand);
	const FScrubbyHandSyncState& GetConstHandState(EScrubbyHandSide Hand) const;
	void NotifyHandRep(EScrubbyHandSide Hand);

	bool HasOwnerAuthority() const;
	bool IsOwnerLocallyControlled() const;
	APawn* GetOwnerPawn() const;
	static UObject* FindGrabbableInterfaceObject(AActor* TargetActor);
	static UObject* FindImpactableInterfaceObject(AActor* TargetActor);
	static UPrimitiveComponent* FindPhysicsPrimitive(AActor* TargetActor, UPrimitiveComponent* PreferredComponent);
	static bool ShouldDriveTransformForMode(EScrubbyHoldMode Mode);

	void ReleaseHandOnServer(EScrubbyHandSide Hand);
	void ClearServerActorTarget(EScrubbyHandSide Hand);
	void SyncHeldActorPhysicsForHand(EScrubbyHandSide Hand, const FScrubbyHandSyncState& NewState);
	void RestorePhysicsForReleasedActor(AActor* ReleasedActor, UPrimitiveComponent* ReleasedComponent);
	void ResolveDropWallPenetration(AActor* ReleasedActor, const APawn* OwnerPawn) const;
	void CleanupAllTrackedPhysics();
	void UpdateRemoteIKCacheForHand(EScrubbyHandSide Hand, double CurrentTime);

	UPhysicsHandleComponent* EnsureServerPhysicsHandle(EScrubbyHandSide Hand);
	UPhysicsHandleComponent* GetServerPhysicsHandle(EScrubbyHandSide Hand) const;
	void ReleaseServerPhysicsHandle(EScrubbyHandSide Hand);
	void UpdateServerPhysicsHandles();
	void ClampServerPhysicsDragVelocities();
	void UpdateServerDrivenHeldActors(float DeltaTime);
	void AutoSubmitClientHeldActorTransforms();
	void SyncHostHeldActorTransformsToRemoteAim();
	void UpdateRemoteObservedHeldActors(float DeltaTime);
	void ApplyServerDrivenTransform(AActor* HeldActor, const FVector& TargetLoc, const FRotator& TargetRot, float DeltaTime) const;
	void UpdateServerHeldSwingImpacts(float DeltaTime);
	void ResetSwingTrackingForHand(EScrubbyHandSide Hand);
	static FVector ComputeHeldSwingTipLocation(AActor* HeldActor, const APawn* OwnerPawn);
	void NotifyHeldToolsScrubInput(bool bScrubHeld) const;
	void HandleEmptyReachPulseExpired(EScrubbyHandSide Hand);
	void UpdateLocalEmptyReachAndVisuals(float DeltaTime);
	bool ComputeCameraReachEndpoints(EScrubbyHandSide Hand, FVector& OutStart, FVector& OutEnd, FRotator& OutAimRot, float& OutAimPitch) const;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicsHandleComponent> ServerLeftPhysicsHandle = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicsHandleComponent> ServerRightPhysicsHandle = nullptr;

	bool bLocalSetupReady = false;
	double LastHoldTargetSendTime = -1.0;
	double LastLeftActorTransformSendTime = -1.0;
	double LastRightActorTransformSendTime = -1.0;
	double LastLeftPhysicsDragSendTime = -1.0;
	double LastRightPhysicsDragSendTime = -1.0;
	double LastHostActorMirrorTime = -1.0;

	EScrubbyHandSide PrimaryTwoHandHoldSide = EScrubbyHandSide::Left;

	bool bHasServerLeftActorTarget = false;
	FVector ServerLeftActorTargetLoc = FVector::ZeroVector;
	FRotator ServerLeftActorTargetRot = FRotator::ZeroRotator;

	bool bHasServerRightActorTarget = false;
	FVector ServerRightActorTargetLoc = FVector::ZeroVector;
	FRotator ServerRightActorTargetRot = FRotator::ZeroRotator;

	TWeakObjectPtr<AActor> PrevLeftHeldActor;
	TWeakObjectPtr<UPrimitiveComponent> PrevLeftHeldComponent;
	EScrubbyHoldMode PrevLeftHoldMode = EScrubbyHoldMode::None;

	TWeakObjectPtr<AActor> PrevRightHeldActor;
	TWeakObjectPtr<UPrimitiveComponent> PrevRightHeldComponent;
	EScrubbyHoldMode PrevRightHoldMode = EScrubbyHoldMode::None;

	TMap<TWeakObjectPtr<UPrimitiveComponent>, bool> SavedPhysicsStates;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, ECollisionEnabled::Type> SavedCollisionEnabledStates;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, ECollisionResponse> SavedPawnCollisionResponses;
	TMap<TWeakObjectPtr<AActor>, bool> SavedReplicateMovementStates;

	FVector SmoothedLeftLocation = FVector::ZeroVector;
	FRotator SmoothedLeftRotation = FRotator::ZeroRotator;
	FVector SmoothedRightLocation = FVector::ZeroVector;
	FRotator SmoothedRightRotation = FRotator::ZeroRotator;
	float SmoothedAimPitch = 0.0f;
	bool bPrevSmoothedHasLeft = false;
	bool bPrevSmoothedHasRight = false;
	bool bHasInitializedAimPitch = false;

	FVector SmoothedLeftHeldActorLoc = FVector::ZeroVector;
	FRotator SmoothedLeftHeldActorRot = FRotator::ZeroRotator;
	bool bPrevSmoothedHasLeftActor = false;
	FVector SmoothedRightHeldActorLoc = FVector::ZeroVector;
	FRotator SmoothedRightHeldActorRot = FRotator::ZeroRotator;
	bool bPrevSmoothedHasRightActor = false;

	FVector LastValidLeftIKLoc = FVector::ZeroVector;
	FRotator LastValidLeftIKRot = FRotator::ZeroRotator;
	double LastValidLeftIKTime = -1.0;

	FVector LastValidRightIKLoc = FVector::ZeroVector;
	FRotator LastValidRightIKRot = FRotator::ZeroRotator;
	double LastValidRightIKTime = -1.0;

	TWeakObjectPtr<AActor> PrevLeftSwingActor;
	FVector PrevLeftSwingTipLocation = FVector::ZeroVector;
	double LeftSwingStartTime = -1.0;
	bool bHasPrevLeftSwingTip = false;

	TWeakObjectPtr<AActor> PrevRightSwingActor;
	FVector PrevRightSwingTipLocation = FVector::ZeroVector;
	double RightSwingStartTime = -1.0;
	bool bHasPrevRightSwingTip = false;

	TMap<TWeakObjectPtr<AActor>, double> RecentSwingHitTimes;

	FScrubbyHandSwingFilter LeftSwingFilter;
	FScrubbyHandSwingFilter RightSwingFilter;
	FScrubbyLocalAntiClipState LocalClipLeft;
	FScrubbyLocalAntiClipState LocalClipRight;
	TArray<FScrubbyDeferredPawnRestore> DeferredPawnRestores;

	FTimerHandle LeftReachPulseTimerHandle;
	FTimerHandle RightReachPulseTimerHandle;
	bool bLocalEmptyReachLeft = false;
	bool bLocalEmptyReachRight = false;
	float LeftLocalReachAlpha = 0.0f;
	float RightLocalReachAlpha = 0.0f;
	FVector CachedLeftReachStart = FVector::ZeroVector;
	FVector CachedLeftReachEnd = FVector::ZeroVector;
	FVector CachedRightReachStart = FVector::ZeroVector;
	FVector CachedRightReachEnd = FVector::ZeroVector;

	FScrubbyHeldGeometryCache LeftGeometryCache;
	FScrubbyHeldGeometryCache RightGeometryCache;

	FVector LastSentLeftActorLoc = FVector::ZeroVector;
	FRotator LastSentLeftActorRot = FRotator::ZeroRotator;
	bool bHasSentLeftActorTransform = false;

	FVector LastSentRightActorLoc = FVector::ZeroVector;
	FRotator LastSentRightActorRot = FRotator::ZeroRotator;
	bool bHasSentRightActorTransform = false;

	FVector LastSentLeftDragLoc = FVector::ZeroVector;
	FRotator LastSentLeftDragRot = FRotator::ZeroRotator;
	bool bHasSentLeftDragTarget = false;

	FVector LastSentRightDragLoc = FVector::ZeroVector;
	FRotator LastSentRightDragRot = FRotator::ZeroRotator;
	bool bHasSentRightDragTarget = false;

	double LastLeftSlowPushSweepTime = -1.0;
	double LastRightSlowPushSweepTime = -1.0;
};
