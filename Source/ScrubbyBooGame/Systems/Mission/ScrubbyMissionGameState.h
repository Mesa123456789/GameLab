// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Systems/Mission/ScrubbyMissionTypes.h"
#include "ScrubbyMissionGameState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyMissionPhaseChanged, EScrubbyMissionPhase, NewPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyMissionExitCountChanged, int32, PlayersInExit, int32, AlivePlayers);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyMissionEnded, const FScrubbyMissionSummary&, Summary);

/**
 * Replicated match-wide Mission GameState synchronizing mission phase, alive player count,
 * exit zone occupancy, and post-match results to all connected clients.
 */
UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyMissionGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AScrubbyMissionGameState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Fires on Server and all Clients whenever the mission phase transitions. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Mission")
	FOnScrubbyMissionPhaseChanged OnMissionPhaseChanged;

	/** Fires on Server and all Clients when exit-zone occupancy or alive player count changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Mission")
	FOnScrubbyMissionExitCountChanged OnExitCountChanged;

	/** Fires on Server and all Clients when the mission finishes (win or fail). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Mission")
	FOnScrubbyMissionEnded OnMissionEnded;

	/** Server-only setter for current mission phase. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerSetMissionPhase(EScrubbyMissionPhase NewPhase);

	/** Server-only setter updating alive/total player counts and exit-zone occupancy. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerUpdatePlayerAndExitCounts(int32 NewAliveCount, int32 NewTotalCount, int32 NewPlayersInExit, bool bNewAllCleaningCompleted);

	/** Server-only setter publishing final mission summary and terminal phase. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerPublishMissionResult(EScrubbyMissionPhase TerminalPhase, EScrubbyMissionEndReason EndReason, const FScrubbyMissionSummary& Summary);

	/** Returns current replicated mission phase. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	EScrubbyMissionPhase GetMissionPhase() const { return MissionPhase; }

	/** Returns reason the mission ended (None while active). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	EScrubbyMissionEndReason GetMissionEndReason() const { return MissionEndReason; }

	/** Returns number of players not currently Soul-Detached. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetAlivePlayerCount() const { return AlivePlayerCount; }

	/** Returns total active players in the mission. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetTotalPlayerCount() const { return TotalPlayerCount; }

	/** Returns number of alive players currently standing in the exit zone. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetPlayersInExitCount() const { return PlayersInExitCount; }

	/** Returns true when mandatory cleaning tasks have reached 100%. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	bool IsAllCleaningCompleted() const { return bAllCleaningCompleted; }

	/** Returns the replicated post-match summary (valid once Completed or Failed). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	const FScrubbyMissionSummary& GetMissionSummary() const { return MissionSummary; }

protected:
	/** Current replicated mission phase. */
	UPROPERTY(ReplicatedUsing = OnRep_MissionPhase, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	EScrubbyMissionPhase MissionPhase = EScrubbyMissionPhase::InProgress;

	/** Terminal end reason once the mission finishes. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	EScrubbyMissionEndReason MissionEndReason = EScrubbyMissionEndReason::None;

	/** Count of players who are not Soul-Detached. */
	UPROPERTY(ReplicatedUsing = OnRep_ExitAndPlayerCounts, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 AlivePlayerCount = 0;

	/** Total players in the round. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 TotalPlayerCount = 0;

	/** Count of alive players inside the exit zone. */
	UPROPERTY(ReplicatedUsing = OnRep_ExitAndPlayerCounts, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 PlayersInExitCount = 0;

	/** True when mandatory cleaning tasks are 100% finished. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	bool bAllCleaningCompleted = false;

	/** Final post-match summary replicated on mission completion or failure. */
	UPROPERTY(ReplicatedUsing = OnRep_MissionSummary, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	FScrubbyMissionSummary MissionSummary;

	UFUNCTION()
	void OnRep_MissionPhase();

	UFUNCTION()
	void OnRep_ExitAndPlayerCounts();

	UFUNCTION()
	void OnRep_MissionSummary();

private:
	bool bEndedBroadcasted = false;
};
