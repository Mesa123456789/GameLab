// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScrubbyInputTypes.generated.h"

/**
 * Active Enhanced Input context mode for a locally controlled player pawn.
 */
UENUM(BlueprintType)
enum class EScrubbyInputContextMode : uint8
{
	/** Standard alive gameplay and lobby controls. */
	Gameplay UMETA(DisplayName = "Gameplay"),

	/** Soul-Detached / Spirit Form controls (movement, look, voice chat, pause; no grab/scrub). */
	Spirit UMETA(DisplayName = "Spirit"),

	/** UI-only focus (only UI / Pause Mapping Context active). */
	UIOnly UMETA(DisplayName = "UI Only")
};

/** Fired continuously while Move input is active (X = right/left, Y = forward/backward). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyMoveInput, FVector2D, MoveVector);

/** Fired continuously while Look input is active, already scaled/inverted by UScrubbySettingsSubsystem. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyLookInput, FVector2D, ScaledLookVector);

/** Fired on Started/Completed (or Hold/Toggle state transitions) for boolean input actions. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyBoolInput, bool, bActive);

/** Fired once when a discrete trigger input action activates. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnScrubbyTriggerInput);

/** Fired when a scalar axis input action triggers (e.g., mouse wheel spell cycling). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyAxisInput, float, Value);

/** Fired locally when the active input context mode changes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyInputContextChanged, EScrubbyInputContextMode, NewMode);
