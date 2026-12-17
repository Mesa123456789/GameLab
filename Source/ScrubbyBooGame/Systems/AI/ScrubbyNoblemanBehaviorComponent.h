// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/AI/ScrubbyGhostBehaviorBase.h"
#include "TimerManager.h"
#include "ScrubbyNoblemanBehaviorComponent.generated.h"

class AActor;
class APawn;

/** Behavioral state machine for G3 Nobleman (ขุนนาง). */
UENUM(BlueprintType)
enum class EScrubbyNoblemanPhase : uint8
{
	/** Patrolling collectibles; decays Anger -1 per 15s of silence. */
	Patrolling     UMETA(DisplayName = "Patrolling"),

	/** Moving to inspect a heard sound or broken collectible. */
	Investigating  UMETA(DisplayName = "Investigating"),

	/** Scolding nearby players (+1 or +2 Anger). */
	Scolding       UMETA(DisplayName = "Scolding"),

	/** Anger == 3: 1.1s sweep windup (telegraph, Push-interruptible). */
	EnragedWindup  UMETA(DisplayName = "Enraged Windup"),

	/** Active sweep strike (-2/-3 durability; instant Soul-Detached on center hit). */
	EnragedSweep   UMETA(DisplayName = "Enraged Sweep"),

	/** 2.5s recovery after sweep (Mop Lv.3 Counter-Swing window). */
	EnragedRecovery UMETA(DisplayName = "Enraged Recovery (Counter Window)"),

	/** Actively hunting chased player until escape (resets Anger to 0 on sight loss). */
	EnragedChase   UMETA(DisplayName = "Enraged Chase")
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyNoblemanAngerChanged, int32, NewAngerLevel, int32, OldAngerLevel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyNoblemanPhaseChanged, EScrubbyNoblemanPhase, NewPhase, EScrubbyNoblemanPhase, OldPhase);

/**
 * G3 · Nobleman (ขุนนาง) behavior component attachable to AScrubbyGhostCharacter.
 * - Patrols collectibles; investigates loud sounds/chants (+1 Anger) and broken collectibles (+2 Anger).
 * - Decays Anger -1 every 15s of silence; anti-stack cooldown prevents duplicate +1 from a single sound.
 * - At Anger 3: 1.1s windup -> sweep (-2/-3) -> 2.5s recovery (Counter Window) -> chase until target escapes (Anger -> 0).
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyNoblemanBehaviorComponent : public UScrubbyGhostBehaviorBase
{
	GENERATED_BODY()

public:
	UScrubbyNoblemanBehaviorComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual bool IsInCustomCounterWindow() const override { return NoblemanPhase == EScrubbyNoblemanPhase::EnragedRecovery; }
	virtual void OnGhostCountered() override;
	virtual void OnGhostStunned(float Duration) override;
	virtual void OnGhostStunEnded() override;
	virtual bool OnGhostPushedByChant(FVector PushDirection, float PushDistanceCm, bool bInterruptTelegraph) override;
	virtual void OnChaosDirectorStimulus(FVector TargetLocation, AActor* TargetActor, bool bUrgent) override;

	/** Fires on Server and all Clients when Nobleman Anger level (0..3) changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI|Nobleman")
	FOnScrubbyNoblemanAngerChanged OnNoblemanAngerChanged;

	/** Fires on Server and all Clients when Nobleman behavioral phase changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI|Nobleman")
	FOnScrubbyNoblemanPhaseChanged OnNoblemanPhaseChanged;

	/** Server-only Anger increment with anti-stack cooldown for noise events. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI|Nobleman")
	bool ServerAddAnger(int32 Delta, FVector StimulusLocation, AActor* Instigator = nullptr, bool bBypassCooldown = false);

	/** Static server helper notifying all Nobleman ghosts of a loud sound/chant/scream (+1 Anger). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI|Nobleman", meta = (WorldContext = "WorldContextObject"))
	static void ReportNoblemanNoise(UObject* WorldContextObject, FVector StimulusLocation, AActor* Instigator = nullptr);

	/** Static server helper notifying all Nobleman ghosts of a broken collectible (+2 Anger). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI|Nobleman", meta = (WorldContext = "WorldContextObject"))
	static void ReportBreakableCollectible(UObject* WorldContextObject, FVector StimulusLocation, AActor* Instigator = nullptr);

	/** Returns current replicated Anger level (0..3). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Nobleman")
	int32 GetAngerLevel() const { return AngerLevel; }

	/** Returns current replicated Nobleman behavioral phase. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Nobleman")
	EScrubbyNoblemanPhase GetNoblemanPhase() const { return NoblemanPhase; }

protected:
	/** Maximum Anger threshold triggering enraged sweep & chase (GDD: 3). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Nobleman", meta = (ClampMin = "1"))
	int32 MaxAngerLevel = 3;

	/** Minimum cooldown (seconds) between noise-triggered Anger increments to prevent multi-stacking. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Nobleman", meta = (ClampMin = "0.1"))
	float NoiseAngerCooldownSeconds = 2.5f;

	/** Seconds of silence required to decay Anger by 1 while patrolling (GDD: 15s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Nobleman", meta = (ClampMin = "1.0"))
	float SilenceDecayIntervalSeconds = 15.0f;

	/** Duration (seconds) spent scolding at a stimulus site before returning to patrol. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Nobleman", meta = (ClampMin = "0.5"))
	float ScoldDurationSeconds = 2.0f;

	/** Enraged sweep windup telegraph duration (seconds, GDD: 1.1s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Nobleman", meta = (ClampMin = "0.1"))
	float EnragedWindupDuration = 1.1f;

	/** Post-sweep recovery duration (seconds, GDD: 2.5s Mop Lv.3 Counter Window). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Nobleman", meta = (ClampMin = "0.2"))
	float EnragedRecoveryDuration = 2.5f;

	/** Sweep hit arc radius (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Nobleman", meta = (ClampMin = "80.0"))
	float SweepReachRadius = 240.0f;

	/** Seconds after losing sight during EnragedChase before giving up and resetting Anger to 0. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Nobleman", meta = (ClampMin = "1.0"))
	float EnragedEscapeDuration = 6.0f;

	/** Replicated Anger level (0..3). */
	UPROPERTY(ReplicatedUsing = OnRep_AngerLevel, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Nobleman")
	int32 AngerLevel = 0;

	/** Replicated Nobleman behavioral phase. */
	UPROPERTY(ReplicatedUsing = OnRep_NoblemanPhase, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Nobleman")
	EScrubbyNoblemanPhase NoblemanPhase = EScrubbyNoblemanPhase::Patrolling;

	UFUNCTION()
	void OnRep_AngerLevel(int32 OldAngerLevel);

	UFUNCTION()
	void OnRep_NoblemanPhase(EScrubbyNoblemanPhase OldPhase);

private:
	void TickNoblemanServer();
	void SetNoblemanPhaseOnServer(EScrubbyNoblemanPhase NewPhase, bool bSyncGhostState = true);
	void SyncGhostStateToNoblemanPhase(AScrubbyGhostCharacter* Ghost, EScrubbyNoblemanPhase Phase) const;
	void SetAngerOnServer(int32 NewAnger);
	APawn* FindClosestAlivePlayer(float MaxDistance) const;

	FTimerHandle LogicTimerHandle;
	double PhaseStartTime = 0.0;
	double LastNoiseAngerTime = -100.0;
	double LastStimulusTime = 0.0;
	double LastSawTargetTime = 0.0;
	double StunPauseStartTime = -1.0;
	FVector PendingInvestigateLoc = FVector::ZeroVector;
	bool bHasInvestigateGoal = false;
	TWeakObjectPtr<APawn> ChaseTarget;
	TWeakObjectPtr<AActor> LastMoveTarget;
	FVector LastMoveTargetLocation = FVector::ZeroVector;
	bool bLocationMoveActive = false;
	FVector LastMoveDestination = FVector::ZeroVector;
	double LastLogicTickTime = 0.0;
	float StuckElapsedSeconds = 0.0f;
	FVector LastStuckCheckLocation = FVector::ZeroVector;
};
