// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScrubbyMissionTypes.generated.h"

/** High-level match phase for a ScrubbyBoo cleaning mission. */
UENUM(BlueprintType)
enum class EScrubbyMissionPhase : uint8
{
	/** Waiting for players or initial setup before cleaning starts. */
	WaitingForPlayers UMETA(DisplayName = "Waiting For Players"),

	/** Active cleaning phase; ghosts are active and tasks are incomplete. */
	InProgress        UMETA(DisplayName = "In Progress"),

	/** All mandatory tasks are 100% complete; exit zone is unlocked for extraction. */
	ReadyToExtract    UMETA(DisplayName = "Ready To Extract"),

	/** Mission succeeded: all mandatory tasks completed and surviving players extracted. */
	Completed         UMETA(DisplayName = "Completed"),

	/** Mission failed: all players soul-detached, solo soul-detached, or team aborted. */
	Failed            UMETA(DisplayName = "Failed")
};

/** Reason a ScrubbyBoo cleaning mission ended. */
UENUM(BlueprintType)
enum class EScrubbyMissionEndReason : uint8
{
	/** Mission has not ended yet. */
	None                  UMETA(DisplayName = "None"),

	/** 100% mandatory cleaning complete and surviving players reached exit. */
	ExtractedClean        UMETA(DisplayName = "Extracted Clean"),

	/** Every active player in the match became soul-detached (or solo player fell). */
	AllPlayersSoulDetached UMETA(DisplayName = "All Players Soul-Detached"),

	/** Team confirmed early exit / abort before reaching 100% cleaning. */
	TeamAborted           UMETA(DisplayName = "Team Aborted"),

	/** Listen-server host disconnected before mission completion. */
	HostDisconnected      UMETA(DisplayName = "Host Disconnected")
};

/** Replicated post-match summary payload for Results UI and Lobby payout. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyMissionSummary
{
	GENERATED_BODY()

	/** True when the team completed all mandatory tasks and extracted. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	bool bSuccess = false;

	/** Reason the mission terminated. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	EScrubbyMissionEndReason EndReason = EScrubbyMissionEndReason::None;

	/** Total round duration in seconds from match start to end. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	float ElapsedSeconds = 0.0f;

	/** Final weighted cleaning percentage at match end [0.0, 100.0]. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	float FinalCleanPercent = 0.0f;

	/** Total ragdoll knockdowns recorded across all players in this round. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 TotalFalls = 0;

	/** Total player revivals completed across all players in this round. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 TotalRevives = 0;

	/** Base coin payout per player (0 on failure). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 BaseCoinReward = 0;

	/** Bonus coin payout per player (0-3 on clean/low-fall success). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 BonusCoinReward = 0;
};
