// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/AI/ScrubbyGhostBehaviorBase.h"
#include "TimerManager.h"
#include "ScrubbyKumanBehaviorComponent.generated.h"

class AActor;
class APawn;
class UPrimitiveComponent;
struct FHitResult;

/** Behavioral state machine for G2 Kuman (กุมาร 2 ร่าง). */
UENUM(BlueprintType)
enum class EScrubbyKumanForm : uint8
{
	/** Loop A: harmless child roaming, kicking trash/props, and laughing (cannot interrupt Revival). */
	Child        UMETA(DisplayName = "Child Form"),

	/** Bumped by player: staring at bumper for 1.5s before transforming. */
	Staring      UMETA(DisplayName = "Staring"),

	/** Transforming into Grown form over 1.2s. */
	Transforming UMETA(DisplayName = "Transforming"),

	/** Loop B: Grown form chasing the player who bumped it (10-12s). */
	GrownChasing UMETA(DisplayName = "Grown Chasing"),

	/** 0.8s Lunge windup telegraph (interruptible by Voice Push Spell). */
	GrownTelegraph UMETA(DisplayName = "Grown Telegraph"),

	/** Active lunge strike dealing -2/-3 durability (instant Soul-Detached on center hit). */
	GrownLunge   UMETA(DisplayName = "Grown Lunge"),

	/** 2.2s post-lunge recovery (Mop Lv.3 Counter-Swing window). */
	GrownRecovery UMETA(DisplayName = "Grown Recovery (Counter Window)"),

	/** Resting in Child form for 25s before next kick/transform cycle. */
	Resting      UMETA(DisplayName = "Resting")
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyKumanFormChanged, EScrubbyKumanForm, NewForm, EScrubbyKumanForm, OldForm);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnScrubbyKumanLaugh);

/**
 * G2 · Kuman (กุมาร) behavior component attachable to AScrubbyGhostCharacter.
 * - Loop A (Child): roams, re-dirties nearby trash/cleanables within budget, laughs, never interrupts Revival.
 * - Loop B (Grown): ONLY triggers when a player collides with Child Kuman -> 1.5s stare -> 1.2s transform ->
 *   10-12s chase -> 0.8s lunge telegraph -> lunge (-2/-3 durability) -> 2.2s recovery (Counter Window) -> 25s rest.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyKumanBehaviorComponent : public UScrubbyGhostBehaviorBase
{
	GENERATED_BODY()

public:
	UScrubbyKumanBehaviorComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual bool IsInCustomCounterWindow() const override { return KumanForm == EScrubbyKumanForm::GrownRecovery; }
	virtual bool CanInterruptRevivalRitual() const override;
	virtual void OnGhostCountered() override;
	virtual void OnGhostStunned(float Duration) override;
	virtual void OnGhostStunEnded() override;
	virtual bool OnGhostPushedByChant(FVector PushDirection, float PushDistanceCm, bool bInterruptTelegraph) override;
	virtual void OnChaosDirectorStimulus(FVector TargetLocation, AActor* TargetActor, bool bUrgent) override;

	/** Fires on Server and all Clients when Kuman transitions between Child/Grown/Telegraph/Recovery forms. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI|Kuman")
	FOnScrubbyKumanFormChanged OnKumanFormChanged;

	/** Fires on Server and all Clients when Child Kuman laughs after kicking trash/props. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI|Kuman")
	FOnScrubbyKumanLaugh OnKumanLaugh;

	/** Returns current replicated Kuman form/state. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Kuman")
	EScrubbyKumanForm GetKumanForm() const { return KumanForm; }

protected:
	/** Radius (cm) around Child Kuman to search for cleanables/trash to re-dirty. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Kuman", meta = (ClampMin = "100.0"))
	float ChildKickSearchRadius = 550.0f;

	/** Interval range (seconds) between Child Kuman laugh/kick attempts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Kuman", meta = (ClampMin = "1.0"))
	float ChildLaughWaitSeconds = 3.0f;

	/** Proximity distance (cm) at which a moving player bumps Child Kuman. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Kuman", meta = (ClampMin = "30.0"))
	float BumpTriggerRadius = 85.0f;

	/** Stare duration (seconds) after bump before transforming (GDD: 1.5s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Kuman", meta = (ClampMin = "0.1"))
	float StareDuration = 1.5f;

	/** Transform duration (seconds) into Grown form (GDD: 1.2s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Kuman", meta = (ClampMin = "0.1"))
	float TransformDuration = 1.2f;

	/** Grown form chase duration (seconds, GDD: 10-12s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Kuman", meta = (ClampMin = "1.0"))
	float GrownChaseDuration = 11.0f;

	/** Grown lunge telegraph duration (seconds, GDD: 0.8s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Kuman", meta = (ClampMin = "0.1"))
	float GrownTelegraphDuration = 0.8f;

	/** Distance (cm) at which Grown Kuman starts lunge telegraph. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Kuman", meta = (ClampMin = "80.0"))
	float LungeTriggerDistance = 240.0f;

	/** Post-lunge recovery duration (seconds, GDD: 2.2s Mop Lv.3 Counter Window). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Kuman", meta = (ClampMin = "0.2"))
	float GrownRecoveryDuration = 2.2f;

	/** Rest duration (seconds) back in Child form after Grown loop (GDD: 25s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Kuman", meta = (ClampMin = "1.0"))
	float PostGrownRestDuration = 25.0f;

	/** Replicated Kuman form/state. */
	UPROPERTY(ReplicatedUsing = OnRep_KumanForm, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Kuman")
	EScrubbyKumanForm KumanForm = EScrubbyKumanForm::Child;

	UFUNCTION()
	void OnRep_KumanForm(EScrubbyKumanForm OldForm);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayKumanLaugh();

private:
	void TickKumanServer();
	void SetKumanFormOnServer(EScrubbyKumanForm NewForm, bool bSyncGhostState = true);
	void SyncGhostStateToKumanForm(AScrubbyGhostCharacter* Ghost, EScrubbyKumanForm Form) const;
	void TryChildKickNearbyWork();
	APawn* DetectPlayerBump() const;

	FTimerHandle LogicTimerHandle;
	double FormStartTime = 0.0;
	double NextChildActionTime = 0.0;
	double StunPauseStartTime = -1.0;
	TWeakObjectPtr<APawn> BumpTargetPawn;
	TWeakObjectPtr<AActor> LastMoveTarget;
	FVector LastMoveTargetLocation = FVector::ZeroVector;
	bool bLocationMoveActive = false;
	FVector LastMoveDestination = FVector::ZeroVector;
};
