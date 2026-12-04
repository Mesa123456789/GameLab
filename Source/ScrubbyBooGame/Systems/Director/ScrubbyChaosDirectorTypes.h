// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScrubbyChaosDirectorTypes.generated.h"

/** Mission difficulty preset affecting Chaos Director pacing and event pressure. */
UENUM(BlueprintType)
enum class EScrubbyMissionDifficulty : uint8
{
	Easy   UMETA(DisplayName = "Easy"),
	Normal UMETA(DisplayName = "Normal"),
	Hard   UMETA(DisplayName = "Hard")
};

/** 5 major dynamic event categories orchestrated by Chaos Director (GDD §09). */
UENUM(BlueprintType)
enum class EScrubbyChaosEventType : uint8
{
	/** Target a tool-holding worker with Puppet stalking. */
	FollowWorker       UMETA(DisplayName = "Follow Worker"),

	/** Direct a nearby ghost toward players to prompt Push Spell or dodge. */
	ApproachHarass     UMETA(DisplayName = "Approach To Harass"),

	/** Escalate close-range confrontation (counter/dodge/push). */
	CloseConfrontation UMETA(DisplayName = "Close Confrontation"),

	/** Send a ghost to pressure a player working alone or reviving. */
	InterruptTeammate  UMETA(DisplayName = "Interrupt Teammate"),

	/** Late-game combined pressure event when cleaning nears completion. */
	LateGameCombined   UMETA(DisplayName = "Late-Game Combined")
};

/** Lifecycle state of a Chaos Director event (GDD §09). */
UENUM(BlueprintType)
enum class EScrubbyChaosEventState : uint8
{
	Pending  UMETA(DisplayName = "Pending"),
	Active   UMETA(DisplayName = "Active"),
	Resolved UMETA(DisplayName = "Resolved")
};

/** Record of a single Chaos Director event. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyChaosEventRecord
{
	GENERATED_BODY()

	/** Event type selected by the director. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Director")
	EScrubbyChaosEventType EventType = EScrubbyChaosEventType::ApproachHarass;

	/** Current lifecycle state (Pending -> Active -> Resolved). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Director")
	EScrubbyChaosEventState State = EScrubbyChaosEventState::Pending;

	/** Server timestamp when this event entered Active. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Director")
	double ActivatedServerTime = 0.0;

	/** Chosen target pawn (if any). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Director")
	TObjectPtr<AActor> TargetActor = nullptr;
};
