// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ScrubbyPlayerPhysicsComponent.generated.h"

class ACharacter;
class UPhysicalAnimationComponent;
class USkeletalMeshComponent;
class UScrubbyGrabSyncComponent;

/**
 * Stabilizes multiplayer PhysicalAnimation on AScrubbyPlayerBase (e.g., BP_PlayerFoundation)
 * across Server, Owning Client, and Simulated Proxies:
 * - Enforces head mass override & mesh physics collision isolation on all machines (including remote proxies).
 * - Provides camera-driven Pitch + subtle Yaw turn-lag rotation for ABP_PlayerGrabIK's head bone.
 * - Dynamically tightens upper-body drives & blend weights when standing still (tiny breathing wobble)
 *   and relaxes them into comical R.E.P.O.-style flop when moving, falling, or spinning the camera fast.
 * - Damps crouch transitions and remote network snap impulses so the head/arms never explode or lean permanently.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyPlayerPhysicsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyPlayerPhysicsComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/**
	 * Returns the smoothed additive head rotation in Mesh Component Space
	 * (ready for AnimGraph Transform (Modify) Bone -> Rotation Mode = Add to Existing, Rotation Space = Component Space).
	 */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|PlayerPhysics")
	FRotator GetSmoothedHeadLookRotation() const { return SmoothedHeadLookRotation; }

	/** Returns the smoothed camera aim pitch (degrees, clamped to MaxHeadPitchDegrees). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|PlayerPhysics")
	float GetSmoothedHeadAimPitch() const { return SmoothedHeadAimPitch; }

	/** Returns the smoothed head yaw turn-lag angle (degrees, clamped to MaxHeadYawLagDegrees). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|PlayerPhysics")
	float GetSmoothedHeadTurnYaw() const { return SmoothedHeadTurnYaw; }

	/** Returns current activity flop alpha (0 = standing still / upright breathing wobble, 1 = moving / floppy). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|PlayerPhysics")
	float GetCurrentFlopAlpha() const { return CurrentFlopAlpha; }

	/** Returns current dynamic physics blend weight applied to the upper-body spine/head chain. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|PlayerPhysics")
	float GetCurrentUpperBodyPhysicsWeight() const { return CurrentUpperBodyPhysicsWeight; }

	/** Re-applies head mass override, mesh collision isolation, and upper-body drive initialization. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|PlayerPhysics")
	void ReinitializeUpperBodyPhysics();

	/** Applies a clamped comical physics whiplash impulse to the head & upper spine (e.g., when bonked by a teammate's mop). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|PlayerPhysics")
	void ApplyUpperBodyBonkImpulse(FVector WorldImpulseVelocity, float FlopBoostDuration = 0.45f);

	/** Suspends upper-body idle/moving drive overrides during full-body ragdoll and cleanly restores them on get-up. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|PlayerPhysics")
	void SetFullRagdollActive(bool bActive);

	/** Returns true while upper-body drive overrides are paused for full-body ragdoll. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|PlayerPhysics")
	bool IsFullRagdollActive() const { return bFullRagdollActive; }

protected:
	/** When true, manages upper-body spine/head physical animation drives, blend weights, and crouch damping. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics")
	bool bManageUpperBodyPhysics = true;

	/** When true, prevents simulated mesh physics bodies from colliding with WorldStatic/WorldDynamic/PhysicsBody/Pawn (only Capsule collides). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics")
	bool bIsolateMeshPhysicsCollision = true;

	/** Head bone name in the skeleton and PhysicsAsset. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics")
	FName HeadBoneName = FName(TEXT("head"));

	/** Root spine bone below which all simulating non-arm upper-body bones are automatically driven (covers extra spine/neck/hat bones). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics")
	FName SpineRootBoneName = FName(TEXT("spine_01"));

	/** Runtime head mass override (kg) applied on all machines so PhysicsAsset's default heavy head never crushes the spine. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.5", ClampMax = "50.0"))
	float HeadMassKg = 6.0f;

	/** Upper-body spine/head bones dynamically tuned between idle-upright and moving-floppy states. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics")
	TArray<FName> UpperBodyDynamicBones;

	/** When true, dynamically blends free (non-grabbing) arms back to Idle pose when standing still. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics")
	bool bManageFreeArmPhysics = true;

	/** Left arm bones driven smoothly between moving flop and default Idle pose when left hand is not grabbing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics")
	TArray<FName> LeftArmDynamicBones;

	/** Right arm bones driven smoothly between moving flop and default Idle pose when right hand is not grabbing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics")
	TArray<FName> RightArmDynamicBones;

	/** Upper-body & arm bones whose physics linear/angular velocities are briefly damped across crouch transitions or proxy network snaps. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics")
	TArray<FName> DampableUpperBodyBones;

	/** Maximum head up/down pitch angle (degrees) tracking the player's camera aim. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.0", ClampMax = "85.0"))
	float MaxHeadPitchDegrees = 45.0f;

	/** Maximum horizontal yaw lag angle (degrees) when whipping the camera left/right. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float MaxHeadYawLagDegrees = 25.0f;

	/** Multiplier converting actor yaw turn rate (deg/s) into trailing head yaw lag. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float HeadYawLagScale = 0.08f;

	/** Interpolation speed (1/s) smoothing head pitch and turn-lag angles. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "1.0", ClampMax = "40.0"))
	float HeadLookInterpSpeed = 14.0f;

	/** Horizontal speed (cm/s) above which the character enters moving-floppy mode. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "1.0", ClampMax = "200.0"))
	float IdleSpeedThreshold = 15.0f;

	/** Camera/character turn rate (deg/s) above which fast spins trigger comical floppy wobble even while standing still. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "10.0", ClampMax = "720.0"))
	float FastTurnRateThreshold = 90.0f;

	/** Interpolation speed recovering back upright when the player stops moving (~0.4s feel at 5.5). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.5", ClampMax = "30.0"))
	float RecoverToUprightSpeed = 5.5f;

	/** Interpolation speed relaxing into comical wobble when moving, jumping, or spinning fast. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.5", ClampMax = "40.0"))
	float ReleaseToFlopSpeed = 10.0f;

	/** Physics blend weight when standing still (0.10 keeps a subtle breathing wobble while staying upright). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float IdleUpperBodyPhysicsWeight = 0.10f;

	/** Physics blend weight when moving, falling, or spinning fast (0.90 gives medium R.E.P.O.-style flop). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MovingUpperBodyPhysicsWeight = 0.90f;

	/** Spine orientation motor strength while standing still. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "10.0"))
	float IdleSpineOrientationStrength = 950.0f;

	/** Spine orientation motor strength while moving/floppy. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "10.0"))
	float MovingSpineOrientationStrength = 260.0f;

	/** Spine angular velocity damping strength while standing still. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "1.0"))
	float IdleSpineAngularVelocityStrength = 120.0f;

	/** Spine angular velocity damping strength while moving/floppy. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "1.0"))
	float MovingSpineAngularVelocityStrength = 35.0f;

	/** Head orientation motor strength while standing still. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "10.0"))
	float IdleHeadOrientationStrength = 850.0f;

	/** Head orientation motor strength while moving/floppy. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "10.0"))
	float MovingHeadOrientationStrength = 190.0f;

	/** Head angular velocity damping strength while standing still. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "1.0"))
	float IdleHeadAngularVelocityStrength = 110.0f;

	/** Head angular velocity damping strength while moving/floppy. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "1.0"))
	float MovingHeadAngularVelocityStrength = 28.0f;

	/** Physics blend weight for free arms when standing still (0.0 returns arms cleanly to Idle animation pose). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float IdleArmPhysicsWeight = 0.0f;

	/** Physics blend weight for free arms while moving, falling, or spinning fast. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MovingArmPhysicsWeight = 0.85f;

	/** Free-arm orientation motor strength while standing still. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "10.0"))
	float IdleArmOrientationStrength = 900.0f;

	/** Free-arm orientation motor strength while moving/floppy. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "10.0"))
	float MovingArmOrientationStrength = 180.0f;

	/** Free-arm angular velocity damping strength while standing still. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "1.0"))
	float IdleArmAngularVelocityStrength = 120.0f;

	/** Free-arm angular velocity damping strength while moving/floppy. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "1.0"))
	float MovingArmAngularVelocityStrength = 25.0f;

	/** Duration (seconds) to damp sudden crouch/uncrouch pelvis impulses so the head/arms do not spike. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CrouchDampDuration = 0.22f;

	/** Single-frame displacement (cm) above expected velocity on a simulated proxy that triggers spike damping. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "5.0", ClampMax = "150.0"))
	float ProxySnapDistanceThreshold = 18.0f;

	/** Maximum linear speed (cm/s) allowed on upper-body physics bones during crouch/snap damping windows. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "10.0", ClampMax = "500.0"))
	float DampedMaxLinearSpeed = 80.0f;

	/** Maximum angular speed (deg/s) allowed on upper-body physics bones during crouch/snap damping windows. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "10.0", ClampMax = "720.0"))
	float DampedMaxAngularSpeedDeg = 90.0f;

	/** Maximum linear head whiplash velocity (cm/s) applied when bonked by a teammate's tool. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "50.0", ClampMax = "800.0"))
	float MaxBonkHeadLinearSpeed = 340.0f;

	/** Maximum angular head whiplash speed (deg/s) applied when bonked by a teammate's tool. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "30.0", ClampMax = "1080.0"))
	float MaxBonkHeadAngularSpeedDeg = 420.0f;

	/** Tick interval (seconds) used for off-screen or distant simulated-proxy remote players (0.1 = 10 Hz). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float RemoteOffscreenTickInterval = 0.1f;

	/** Distance (cm) within which visible remote simulated proxies update upper-body physics at full frame rate. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|PlayerPhysics", meta = (ClampMin = "300.0", ClampMax = "10000.0"))
	float RemoteFullRateDistanceCm = 1800.0f;

private:
	void InitializeUpperBodyPhysics();
	void UpdateHeadLook(ACharacter* OwnerChar, USkeletalMeshComponent* Mesh, float DeltaTime, float YawRateDegPerSec);
	void UpdateDynamicUpperBodyPhysics(ACharacter* OwnerChar, USkeletalMeshComponent* Mesh, float DeltaTime, float YawRateDegPerSec);
	void ApplySpikeDamping(USkeletalMeshComponent* Mesh) const;
	bool IsBoneInArmChain(const USkeletalMeshComponent* Mesh, const FName& BoneName, bool& OutIsLeftArm) const;
	int32 CountSimulatingBones(const USkeletalMeshComponent* Mesh) const;

	TWeakObjectPtr<UPhysicalAnimationComponent> CachedPhysicalAnimComp;
	TWeakObjectPtr<UScrubbyGrabSyncComponent> CachedGrabSyncComp;

	bool bHasInitializedPhysics = false;
	bool bPrevIsCrouched = false;
	FVector PrevActorLocation = FVector::ZeroVector;
	float PrevActorYaw = 0.0f;

	float SmoothedHeadAimPitch = 0.0f;
	float SmoothedHeadTurnYaw = 0.0f;
	FRotator SmoothedHeadLookRotation = FRotator::ZeroRotator;

	float CurrentFlopAlpha = 0.0f;
	float CurrentUpperBodyPhysicsWeight = 0.10f;
	float SpikeDampRemaining = 0.0f;
	float BonkFlopRemaining = 0.0f;
	bool bFullRagdollActive = false;

	int32 LastSimulatingBodyCount = -1;
	float LastAppliedFlopAlpha = -1.0f;
	float LastAppliedUpperBodyWeight = -1.0f;
	float LastAppliedArmWeight = -1.0f;
	bool bLastAppliedLeftHandActive = false;
	bool bLastAppliedRightHandActive = false;
	float RemoteThrottleAccumulator = 0.0f;
};
