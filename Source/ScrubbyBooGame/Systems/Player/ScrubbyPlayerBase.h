// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Shared/ScrubbyImpactableInterface.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "ScrubbyPlayerBase.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyPlayerRagdollChanged, bool, bNewRagdolled);

class AActor;
class AController;
class APlayerController;
class UScrubbyDurabilityComponent;
class UScrubbyGrabSyncComponent;
class UScrubbyPlayerPhysicsComponent;
class UScrubbyRevivalComponent;
struct FMinimalViewInfo;

/**
 * Thin server-authoritative C++ multiplayer Character base for BP_PlayerFoundation.
 * Configures actor/movement replication and owns UScrubbyGrabSyncComponent without adding
 * any camera, mesh, or input subobjects so Blueprint visuals and components stay untouched on reparent.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyPlayerBase : public ACharacter, public IScrubbyImpactableInterface
{
	GENERATED_BODY()

public:
	AScrubbyPlayerBase();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaTime) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void PawnClientRestart() override;
	virtual void OnRep_Controller() override;

	/** Fires on Server and all Clients whenever full-body ragdoll starts or ends. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Player")
	FOnScrubbyPlayerRagdollChanged OnRagdollStateChanged;

	/** Server-only entry point to knock this player into full-body ragdoll (also drops held items when bDropItemsOnRagdoll is true). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Player")
	bool ServerEnterRagdoll(FVector LaunchImpulse, float Duration = -1.0f);

	/** Server-only entry point for wet-floor slips: kicks feet forward first so torso and head tumble backward. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Player")
	bool ServerEnterSlipRagdoll(FVector SlipDirection, float SlideSpeed = 520.0f, float Duration = -1.0f);

	/** Server-only recovery from full-body ragdoll back to standing movement. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Player")
	void ServerExitRagdoll();

	/** Server-only subtle upper-body physics jiggle when a teammate gently brushes this player with a held tool (zero capsule push). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Player")
	void ServerApplySoftBrushJiggle(FVector BrushDirection, float StrengthScale = 1.0f);

	/** Returns true while this player is knocked down in full-body ragdoll. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Player")
	bool IsRagdolled() const { return bIsRagdolled; }

	/** Returns true while this player is smoothly rising back up after a ragdoll knockout. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Player")
	bool IsRecoveringFromRagdoll() const { return bIsRecoveringFromRagdoll; }

	/** Returns true during the post-recovery anti-fall grace period (GDD: ~2s). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Player")
	bool IsRagdollImmune() const;

	/** Owning client / server call to submit a QTE input when trapped in a Puppet Tug-of-War. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Player")
	void SubmitPuppetSkillCheckInput();

	/** Returns the replicated grab/IK synchronization component owned by this player base. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Player")
	UScrubbyGrabSyncComponent* GetGrabSyncComponent() const { return GrabSyncComponent; }

	/** Returns the upper-body physics and camera head-look component owned by this player base. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Player")
	UScrubbyPlayerPhysicsComponent* GetPlayerPhysicsComponent() const { return PlayerPhysicsComponent; }

	/** Returns the replicated 3-step durability and Soul-Detached component owned by this player base. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Player")
	UScrubbyDurabilityComponent* GetDurabilityComponent() const { return DurabilityComponent; }

	/** Returns the replicated Spirit Form and Revival Ritual component owned by this player base. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Player")
	UScrubbyRevivalComponent* GetRevivalComponent() const { return RevivalComponent; }

	/** Convenience Blueprint check returning true only on the machine locally controlling this pawn. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Player")
	bool IsLocalPlayerPawn() const { return IsLocallyControlled(); }

	// ~ IScrubbyImpactableInterface
	virtual bool OnServerToolSwingImpact_Implementation(const FScrubbySwingImpactInfo& ImpactInfo) override;

protected:
	/** Replicated grab, scrub input, held-actor sync, and remote IK target component. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	TObjectPtr<UScrubbyGrabSyncComponent> GrabSyncComponent;

	/** Manages proxy-safe upper-body physics, head mass override, camera head-look, and crouch damping. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	TObjectPtr<UScrubbyPlayerPhysicsComponent> PlayerPhysicsComponent;

	/** Replicated 3-step player durability and Soul-Detached state component. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	TObjectPtr<UScrubbyDurabilityComponent> DurabilityComponent;

	/** Replicated Spirit Form and Revival Ritual component. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	TObjectPtr<UScrubbyRevivalComponent> RevivalComponent;

	/** When true, the server automatically drops all held actors if this pawn is unpossessed (e.g., disconnect/death). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	bool bDropAllOnUnpossess = true;

	/** Minimum horizontal knockback speed (cm/s) applied when an ally bonks this player with a swung tool. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.0", ClampMax = "1000.0"))
	float AllyBonkMinKnockbackSpeed = 180.0f;

	/** Maximum horizontal knockback speed (cm/s) applied when an ally bonks this player with a fast swing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.0", ClampMax = "1200.0"))
	float AllyBonkMaxKnockbackSpeed = 420.0f;

	/** Gentle upward hop speed (cm/s) added to ally tool bonks. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.0", ClampMax = "500.0"))
	float AllyBonkUpwardHopSpeed = 95.0f;

	/** Tool swing speed (cm/s) that maps to maximum ally knockback. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "100.0", ClampMax = "2500.0"))
	float AllyBonkReferenceMaxSwingSpeed = 950.0f;

	/** Scale converting incoming swing speed into head/spine physics whiplash velocity. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float AllyBonkWhiplashVelocityScale = 0.45f;

	/** Gentle head/spine whiplash speed (cm/s) applied when a teammate slowly brushes this player with a held tool. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.0", ClampMax = "150.0"))
	float SoftBrushJiggleSpeed = 65.0f;

	/** Minimum interval (seconds) between repeated soft brush jiggles from slow tool contact. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float SoftBrushJiggleCooldown = 0.22f;

	/** When true, hard full tool whips (meeting speed & arc thresholds) knock the struck ally into full-body ragdoll. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	bool bAllowRagdollOnBigBonk = true;

	/** Minimum tool swing speed (cm/s) required to trigger a full ragdoll knockout instead of a normal knockback bonk. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "150.0", ClampMax = "2500.0"))
	float BigBonkRagdollMinSwingSpeed = 680.0f;

	/** Minimum directional swing arc distance (cm) required to trigger full ragdoll (filters mouse micro-jitter). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.0", ClampMax = "300.0"))
	float BigBonkRagdollMinArcDistance = 55.0f;

	/** Minimum duration (seconds) a ragdolled player stays down before standing up once settled. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.3", ClampMax = "10.0"))
	float DefaultRagdollDuration = 1.8f;

	/** Maximum ragdoll duration (seconds) before forcing safe stand-up even if still sliding. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.5", ClampMax = "15.0"))
	float MaxRagdollDuration = 3.2f;

	/** Pelvis speed (cm/s) below which the ragdoll counts as settled after DefaultRagdollDuration elapses. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "5.0", ClampMax = "300.0"))
	float RagdollSettleSpeedThreshold = 65.0f;

	/** Maximum initial ragdoll impulse speed (cm/s) applied to the body on knockout. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "100.0", ClampMax = "1500.0"))
	float RagdollMaxImpulseSpeed = 750.0f;

	/** Upward impulse speed (cm/s) added when knocking a player into full ragdoll. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.0", ClampMax = "600.0"))
	float RagdollUpwardImpulseSpeed = 240.0f;

	/** When true, entering full ragdoll automatically drops all held/dragged items on the server. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	bool bDropItemsOnRagdoll = true;

	/** Third-person camera orbit distance (cm) while the local player watches themselves ragdoll. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "60.0", ClampMax = "400.0"))
	float RagdollCameraDistance = 185.0f;

	/** Vertical camera target offset (cm) above the pelvis while ragdolled. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "-50.0", ClampMax = "120.0"))
	float RagdollCameraHeightOffset = 22.0f;

	/** Camera follow smoothing speed while ragdolled. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "1.0", ClampMax = "40.0"))
	float RagdollCameraInterpSpeed = 12.0f;

	/** Duration (seconds) of the smooth rise from ragdoll floor pose back to standing and first-person camera. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float RagdollGetUpDuration = 0.55f;

	/** Grace period (seconds) after standing up from ragdoll during which repeat ragdoll knockdowns are blocked (GDD: ~2s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player", meta = (ClampMin = "0.0", ClampMax = "10.0"))
	float PostRecoveryRagdollImmunityDuration = 2.0f;

	/** Bone name tracked for pelvis velocity, capsule sync, and camera focus during ragdoll. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	FName RagdollPelvisBoneName = FName(TEXT("pelvis"));

	/** Replicated full-body ragdoll state synchronized across Server and all Clients. */
	UPROPERTY(ReplicatedUsing = OnRep_IsRagdolled, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	bool bIsRagdolled = false;

	/** Replicated impulse applied to the ragdoll body upon entering ragdoll. */
	UPROPERTY(Replicated)
	FVector_NetQuantize10 ReplicatedRagdollImpulse = FVector::ZeroVector;

	/** When true, ApplyRagdollState applies a feet-first slip velocity gradient instead of a forward/head tumble. */
	UPROPERTY(Replicated)
	bool bReplicatedRagdollSlipFeetFirst = false;

	UFUNCTION()
	void OnRep_IsRagdolled();

	/** Blueprint hook fired once on the locally controlled client when the PlayerController is ready (safe across Seamless Travel). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnLocalPlayerReady(APlayerController* LocalController);

	/** Blueprint hook fired on Server and all Clients whenever Left or Right hand grab state changes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnHandStateChanged(EScrubbyHandSide Hand, const FScrubbyHandSyncState& NewState);

	/** Blueprint hook fired on Server and all Clients whenever primary scrub input state changes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnScrubbingChanged(bool bNewScrubbing);

	/** Blueprint hook fired on the owning client if the server rejects a grab request. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnGrabRejected(EScrubbyHandSide Hand, AActor* TargetActor, const FString& Reason);

	/** Cosmetic Blueprint hook fired on Server and Clients when this player is bonked by another player's swung tool. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnBonkedByTool(FVector ImpactLocation, FVector BonkDirection, float SwingSpeed);

	/** Cosmetic Blueprint hook fired on Server and Clients when an item held by this player strikes a target. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnHeldItemImpact(const FScrubbySwingImpactInfo& ImpactInfo);

	/** Cosmetic Blueprint hook fired on Server and Clients when full-body ragdoll starts or ends (SFX/VFX). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnRagdollStateChanged(bool bNewRagdolled);

	/** Cosmetic Blueprint hook fired on Server and Clients when player durability steps change. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnDurabilityChanged(int32 NewDurability, int32 MaxDurability, int32 Delta);

	/** Cosmetic Blueprint hook fired on Server and Clients when player enters or exits Soul-Detached state. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnSoulDetachedChanged(bool bNewSoulDetached);

	/** Cosmetic Blueprint hook fired on Server and Clients when player enters or exits Spirit Form. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnSpiritFormChanged(bool bInSpiritForm);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayToolBonkFeedback(FVector_NetQuantize10 ImpactLocation, FVector_NetQuantize10 BonkDirection, float SwingSpeed);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlaySoftBrushJiggle(FVector_NetQuantize10 BrushDirection, float JiggleSpeed);

	UFUNCTION(Server, Reliable)
	void Server_SubmitPuppetSkillCheckInput();

private:
	void TryDispatchLocalPlayerReady(APlayerController* LocalController);
	void CacheDefaultMeshAndCapsuleSettings();
	void ApplyRagdollState(bool bEnableRagdoll);
	void UpdateRagdollServer(float DeltaTime);
	void UpdateRagdollClientSync(float DeltaTime);
	void UpdateRagdollRecovery(float DeltaTime);
	void FinishRagdollRecovery();
	void UpdateRagdollTickEnabled();

	UFUNCTION()
	void HandleLocalPlayerReady(APlayerController* LocalController);

	UFUNCTION()
	void HandleHandStateChanged(EScrubbyHandSide Hand, const FScrubbyHandSyncState& NewState);

	UFUNCTION()
	void HandleScrubbingChanged(bool bNewScrubbing);

	UFUNCTION()
	void HandleGrabRejected(EScrubbyHandSide Hand, AActor* TargetActor, const FString& Reason);

	UFUNCTION()
	void HandleHeldItemImpact(const FScrubbySwingImpactInfo& ImpactInfo);

	UFUNCTION()
	void HandleDurabilityChanged(int32 NewDurability, int32 MaxDurability, int32 Delta);

	UFUNCTION()
	void HandleSoulDetachedChanged(bool bNewSoulDetached);

	UFUNCTION()
	void HandleSpiritFormChanged(bool bInSpiritForm);

	bool bHasFiredLocalPlayerReady = false;
	FTransform CachedMeshRelativeTransform = FTransform::Identity;
	ECollisionEnabled::Type CachedMeshCollisionEnabled = ECollisionEnabled::QueryOnly;
	ECollisionChannel CachedMeshCollisionObjectType = ECC_Pawn;
	ECollisionEnabled::Type CachedCapsuleCollisionEnabled = ECollisionEnabled::QueryAndPhysics;
	bool bCachedDefaultTransforms = false;
	bool bSavedOwnerNoSeeBeforeRagdoll = true;
	bool bSavedPauseAnimsBeforeRagdoll = false;
	bool bAppliedRagdollVisualState = false;
	double RagdollStartTime = -1.0;
	float ActiveRagdollDuration = 1.8f;
	FVector SmoothedRagdollCameraLoc = FVector::ZeroVector;
	FRotator LastRagdollCameraRot = FRotator::ZeroRotator;
	bool bHasInitializedRagdollCam = false;
	bool bIsRecoveringFromRagdoll = false;
	float RagdollRecoveryElapsed = 0.0f;
	FTransform RecoveryStartMeshWorldTM = FTransform::Identity;
	FVector RecoveryStartCameraLoc = FVector::ZeroVector;
	FRotator RecoveryStartCameraRot = FRotator::ZeroRotator;
	double LastSoftBrushJiggleTime = -1.0;
	double RagdollImmunityEndTime = -1.0;
};
