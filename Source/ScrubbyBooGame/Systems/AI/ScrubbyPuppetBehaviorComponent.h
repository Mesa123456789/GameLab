// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/AI/ScrubbyGhostBehaviorBase.h"
#include "TimerManager.h"
#include "ScrubbyPuppetBehaviorComponent.generated.h"

class APawn;
class APlayerController;
class UGazeDetectionComponent;

/** Behavioral state machine for G1 Puppet (ผีหุ่น). */
UENUM(BlueprintType)
enum class EScrubbyPuppetPhase : uint8
{
	/** Frozen in place while at least one player watches (or waiting out the 1.5s unwatched delay). */
	IdleFrozen      UMETA(DisplayName = "Idle / Frozen"),

	/** Creeping toward a player holding a cleaning tool while unwatched. */
	Stalking        UMETA(DisplayName = "Stalking"),

	/** 0.7s reaching telegraph (Mop Lv.3 Counter-Swing window). */
	Reaching        UMETA(DisplayName = "Reaching (Counter Window)"),

	/** Active Tug-of-War skill check contesting the player's held tool. */
	TugOfWar        UMETA(DisplayName = "Tug Of War"),

	/** 8.0s retreat cooldown after being countered, pushed, or finishing a tug. */
	RetreatCooldown UMETA(DisplayName = "Retreat Cooldown")
};

/** Replicated Tug-of-War QTE state shown on the targeted player's HUD. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyTugSkillCheckState
{
	GENERATED_BODY()

	/** True while a Tug-of-War skill check is actively running. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet")
	bool bActive = false;

	/** Player pawn whose tool is being tugged. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet")
	TObjectPtr<APawn> TargetPawn = nullptr;

	/** Moving needle position [0.0..1.0]. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet")
	float CursorPosition = 0.0f;

	/** Success zone start [0.0..1.0]. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet")
	float ZoneStart = 0.4f;

	/** Success zone end [0.0..1.0]. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet")
	float ZoneEnd = 0.6f;

	/** Remaining seconds before automatic tug loss. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet")
	float TimeRemaining = 0.0f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyPuppetPhaseChanged, EScrubbyPuppetPhase, NewPhase, EScrubbyPuppetPhase, OldPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyPuppetSkillCheckUpdated, const FScrubbyTugSkillCheckState&, SkillCheckState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyPuppetTugResolved, APawn*, TargetPawn, bool, bPlayerWon);

/**
 * G1 · Puppet (ผีหุ่น) behavior component attachable to AScrubbyGhostCharacter.
 * - Freezes when watched; waits 1.5s continuously unwatched before stalking tool-holders.
 * - Reaches for 0.7s (Mop Lv.3 Counter Window) before entering Tug-of-War Skill Check.
 * - Teammate gaze does NOT win Tug-of-War; losing knocks tool away and costs 1 durability.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyPuppetBehaviorComponent : public UScrubbyGhostBehaviorBase
{
	GENERATED_BODY()

public:
	UScrubbyPuppetBehaviorComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual bool IsInCustomCounterWindow() const override { return PuppetPhase == EScrubbyPuppetPhase::Reaching; }
	virtual bool ShouldBlockGazeFreeze() const override { return PuppetPhase == EScrubbyPuppetPhase::TugOfWar; }
	virtual void OnGhostCountered() override;
	virtual void OnGhostStunned(float Duration) override;
	virtual void OnGhostStunEnded() override;
	virtual bool OnGhostPushedByChant(FVector PushDirection, float PushDistanceCm, bool bInterruptTelegraph) override;
	virtual void OnChaosDirectorStimulus(FVector TargetLocation, AActor* TargetActor, bool bUrgent) override;

	/** Fires on Server and all Clients when Puppet phase changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI|Puppet")
	FOnScrubbyPuppetPhaseChanged OnPuppetPhaseChanged;

	/** Fires on Server and all Clients as the Tug-of-War skill check state updates. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI|Puppet")
	FOnScrubbyPuppetSkillCheckUpdated OnSkillCheckUpdated;

	/** Fires on Server and all Clients when a Tug-of-War resolves (bPlayerWon = true on skill check pass). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|AI|Puppet")
	FOnScrubbyPuppetTugResolved OnTugResolved;

	/** Server-only submission of a player's QTE input during Tug-of-War (called via AScrubbyPlayerBase::Server_SubmitPuppetSkillCheckInput). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI|Puppet")
	bool ServerSubmitSkillCheckInput(APawn* SubmittingPawn);

	/** Server-only forced cancellation of an active Tug-of-War (e.g., teammate Push Spell interrupts). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|AI|Puppet")
	void ServerCancelTugOfWar();

	/** Returns current replicated Puppet behavioral phase. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Puppet")
	EScrubbyPuppetPhase GetPuppetPhase() const { return PuppetPhase; }

	/** Returns current replicated Tug-of-War Skill Check state for HUD rendering. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Puppet")
	const FScrubbyTugSkillCheckState& GetSkillCheckState() const { return SkillCheckState; }

	/** Returns true while the Puppet is playing its post-QTE-fail or direct-attack strike animation. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Puppet")
	bool IsPlayingAttackStrike() const { return bPlayingAttackStrike; }

protected:
	/** If true, completing Reaching starts the Tug-of-War QTE skill check; if false, Puppet performs a direct melee strike instead. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet")
	bool bEnableTugSkillCheck = true;

	/** Seconds spent in the direct attack strike animation before retreating when bEnableTugSkillCheck is false. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet", meta = (ClampMin = "0.1"))
	float DirectAttackDuration = 1.0f;

	/** If true, smoothly rotates the grabbed player's camera to face the Puppet and locks movement/look input during QTE. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet|Camera")
	bool bForceTargetFacePuppetDuringQTE = true;

	/** Interpolation speed for smoothly turning the grabbed player's camera toward the Puppet during QTE. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet|Camera", meta = (ClampMin = "1.0", ClampMax = "60.0"))
	float ForceFaceTurnSpeed = 12.0f;

	/** Vertical offset (cm) above the Puppet's actor origin to aim the grabbed player's camera at (e.g., face/chest height). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet|Camera")
	float ForceFacePuppetFocusHeightOffset = 55.0f;

	/** Draws a live debug QTE bar on screen in non-shipping builds for the grabbed local player. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet|Debug")
	bool bShowDebugQTEOnScreen = true;

	/** Continuous unwatched seconds required before Puppet starts moving toward tool-holders (GDD: 1.5s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet", meta = (ClampMin = "0.0"))
	float UnwatchedDelaySeconds = 1.5f;

	/** Duration of the Reaching telegraph window where Mop Lv.3 can counter (GDD: 0.7s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet", meta = (ClampMin = "0.1"))
	float ReachTelegraphDuration = 0.7f;

	/** Distance (cm) at which Puppet triggers its Reaching telegraph against a tool-holder. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet", meta = (ClampMin = "50.0"))
	float ReachTriggerDistance = 175.0f;

	/** Cooldown (seconds) spent retreating/resetting after a tug, counter, or push (GDD: 8.0s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet", meta = (ClampMin = "0.5"))
	float RetreatCooldownDuration = 8.0f;

	/** Maximum duration (seconds) of the Tug-of-War skill check before automatic loss. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet", meta = (ClampMin = "0.5"))
	float SkillCheckDuration = 2.6f;

	/** Speed (units/sec) at which the skill check cursor sweeps back and forth across [0..1]. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet", meta = (ClampMin = "0.2"))
	float SkillCheckCursorSpeed = 1.35f;

	/** Success zone width [0..1] in Solo play (wider per GDD §10). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet", meta = (ClampMin = "0.05", ClampMax = "0.8"))
	float SoloZoneWidth = 0.30f;

	/** Success zone width [0..1] in Co-op play. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet", meta = (ClampMin = "0.05", ClampMax = "0.8"))
	float CoopZoneWidth = 0.18f;

	/** Impulse speed (cm/s) applied to knock the player away when losing Tug-of-War. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet", meta = (ClampMin = "0.0"))
	float TugLossKnockbackSpeed = 380.0f;

	/** Replicated Puppet phase. */
	UPROPERTY(ReplicatedUsing = OnRep_PuppetPhase, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet")
	EScrubbyPuppetPhase PuppetPhase = EScrubbyPuppetPhase::IdleFrozen;

	/** Replicated Tug-of-War skill check state. */
	UPROPERTY(ReplicatedUsing = OnRep_SkillCheckState, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet")
	FScrubbyTugSkillCheckState SkillCheckState;

	/** True while the Puppet is executing its strike animation (after a failed QTE or in non-QTE direct attack mode). */
	UPROPERTY(ReplicatedUsing = OnRep_PlayingAttackStrike, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Puppet")
	bool bPlayingAttackStrike = false;

	UFUNCTION()
	void OnRep_PuppetPhase(EScrubbyPuppetPhase OldPhase);

	UFUNCTION()
	void OnRep_SkillCheckState();

	UFUNCTION()
	void OnRep_PlayingAttackStrike();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnTugResolved(APawn* TargetPawn, bool bPlayerWon);

private:
	void TickPuppetServer();
	void SetPuppetPhaseOnServer(EScrubbyPuppetPhase NewPhase, bool bSyncGhostState = true);
	void SyncGhostStateToPuppetPhase(AScrubbyGhostCharacter* Ghost, EScrubbyPuppetPhase Phase) const;
	APawn* FindBestToolHolderTarget() const;
	void StartTugOfWar(APawn* TargetPawn);
	void StartDirectAttack(APawn* TargetPawn);
	void ResolveTugOfWar(bool bPlayerWon, bool bApplyLossPenalty);
	bool IsSoloSession() const;
	void UpdateLocalPlayerQTELock();
	void ReleaseLocalPlayerQTELock();
	void DrawDebugQTEOnScreen() const;
	void SetPlayingAttackStrikeOnServer(bool bNewPlaying);

	FTimerHandle LogicTimerHandle;
	double UnwatchedStartTime = -1.0;
	double PhaseStartTime = 0.0;
	double StunPauseStartTime = -1.0;
	float SkillCheckCursorDir = 1.0f;
	TWeakObjectPtr<APawn> ActiveTugTarget;
	TWeakObjectPtr<AActor> LastMoveTarget;
	FVector LastMoveTargetLocation = FVector::ZeroVector;
	TWeakObjectPtr<APlayerController> LockedLocalPC;
	bool bLocalInputLocked = false;
	bool bWatchedDuringReach = false;
};
