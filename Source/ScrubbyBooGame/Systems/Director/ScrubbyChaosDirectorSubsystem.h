// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Systems/Director/ScrubbyChaosDirectorTypes.h"
#include "TimerManager.h"
#include "ScrubbyChaosDirectorSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyChaosEventStateChanged, const FScrubbyChaosEventRecord&, EventRecord);

/**
 * Server-authoritative WorldSubsystem implementing the GDD §09 Dynamic Events & Chaos Director.
 * Orchestrates major ghost pressure events (Pending -> Active -> Resolved) with 45-60s pacing
 * rest windows and deterministic FRandomStream seed support, without ever locking cleaning at 99%.
 */
UCLASS()
class SCRUBBYBOOGAME_API UScrubbyChaosDirectorSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	/** Fires on the Server whenever a Chaos Director event changes state. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Director")
	FOnScrubbyChaosEventStateChanged OnChaosEventStateChanged;

	/** Configures deterministic seed and difficulty before starting the director. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Director")
	void ConfigureDirector(int32 InSeed, EScrubbyMissionDifficulty InDifficulty);

	/** Starts periodic Chaos Director evaluation on the server. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Director")
	void StartDirector();

	/** Stops Chaos Director evaluation (e.g., on mission end). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Director")
	void StopDirector();

	/** Returns total number of major events actually started this round. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Director")
	int32 GetTriggeredEventCount() const { return TriggeredEventCount; }

	/** Returns the active/most recent Chaos Director event record. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Director")
	const FScrubbyChaosEventRecord& GetLatestEventRecord() const { return LatestEventRecord; }

protected:
	/** Minimum rest window between major events (seconds, GDD: 45s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Director")
	float MinEventCooldownSeconds = 45.0f;

	/** Maximum rest window between major events (seconds, GDD: 60s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Director")
	float MaxEventCooldownSeconds = 60.0f;

	/** Duration an Active event stays live before resolving. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Director")
	float ActiveEventWindowSeconds = 14.0f;

private:
	void EvaluateDirectorTick();
	void TriggerNextEvent(double Now);
	EScrubbyChaosEventType SelectEventTypeForProgress(float CleanPercent) const;
	AActor* SelectReadyTargetPawn() const;
	float GetDifficultyCooldownMultiplier() const;

	bool bDirectorRunning = false;
	int32 MatchSeed = 1337;
	EScrubbyMissionDifficulty Difficulty = EScrubbyMissionDifficulty::Normal;
	FRandomStream RandomStream;
	int32 TriggeredEventCount = 0;
	double NextAllowedEventTime = 0.0;
	FScrubbyChaosEventRecord LatestEventRecord;
	FTimerHandle DirectorTickTimerHandle;
};
