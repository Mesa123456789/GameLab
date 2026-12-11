// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ScrubbyInputConfigDataAsset.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * DataAsset defining all Enhanced Input Mapping Contexts and Input Actions for ScrubbyBooGame.
 * Assign one shared DA_InputConfig asset on UScrubbyInputComponent in BP_PlayerFoundation.
 * Any optional or unimplemented InputAction slot may be left null safely.
 */
UCLASS(BlueprintType)
class SCRUBBYBOOGAME_API UScrubbyInputConfigDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Mapping context applied during standard alive gameplay and lobby exploration. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Contexts")
	TObjectPtr<UInputMappingContext> GameplayMappingContext;

	/** Priority used when adding GameplayMappingContext to the local player subsystem. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Contexts")
	int32 GameplayMappingPriority = 0;

	/** Mapping context applied while the player is in Soul-Detached / Spirit Form. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Contexts")
	TObjectPtr<UInputMappingContext> SpiritMappingContext;

	/** Priority used when adding SpiritMappingContext to the local player subsystem. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Contexts")
	int32 SpiritMappingPriority = 0;

	/** Mapping context applied while Pause, Settings, or Shop menus are open (also active in UIOnly mode). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Contexts")
	TObjectPtr<UInputMappingContext> UIMappingContext;

	/** Priority used when adding UIMappingContext on top of gameplay or spirit contexts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Contexts")
	int32 UIMappingPriority = 10;

	/** Optional extra Mapping Contexts kept active in Gameplay and Spirit modes (e.g. IMC_MouseLook). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Contexts")
	TArray<TObjectPtr<UInputMappingContext>> AdditionalDefaultContexts;

	/** Priority used for AdditionalDefaultContexts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Contexts")
	int32 AdditionalDefaultPriority = 0;

	// --- Movement & Camera ---

	/** 2D movement axis action (WASD / Left Stick). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Movement")
	TObjectPtr<UInputAction> MoveAction;

	/** 2D camera look axis action (Mouse XY / Right Stick). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Movement")
	TObjectPtr<UInputAction> LookAction;

	/** Jump / ascend action (Space / Bottom Face Button). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Movement")
	TObjectPtr<UInputAction> JumpAction;

	/** Sprint action (Left Shift; respects Settings Sprint Hold vs Toggle mode). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Movement")
	TObjectPtr<UInputAction> SprintAction;

	/** Crouch / descend action (Left Ctrl or C; respects Settings Crouch Hold vs Toggle mode). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Movement")
	TObjectPtr<UInputAction> CrouchAction;

	// --- Hands, Grab & Interaction ---

	/** Left-hand physics grab hold/release action (Left Mouse Button by default). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Interaction")
	TObjectPtr<UInputAction> GrabLeftAction;

	/** Right-hand physics grab hold/release action (Right Mouse Button by default). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Interaction")
	TObjectPtr<UInputAction> GrabRightAction;

	/** Scrub / activate held cleaning tool action (e.g., E or Middle Mouse / F). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Interaction")
	TObjectPtr<UInputAction> UseToolAction;

	/** Drop all currently held items at once (e.g., G). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Interaction")
	TObjectPtr<UInputAction> DropAllAction;

	/** Contextual interact action (lobby stations, doors, revival ritual, equipment rack). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Interaction")
	TObjectPtr<UInputAction> InteractAction;

	// --- Voice Chat & Voice Casting ---

	/** Push-to-Talk hold/release action for proximity Voice Chat (e.g., V). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Voice")
	TObjectPtr<UInputAction> PushToTalkAction;

	/** Toggle local microphone self-mute action (e.g., M). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Voice")
	TObjectPtr<UInputAction> ToggleMuteAction;

	/** Hold-to-Chant / No-Mic Hold / Typed-Cast trigger action (e.g., Q or R). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Voice")
	TObjectPtr<UInputAction> VoiceCastAction;

	/** Scroll-wheel / button axis action to cycle equipped voice spells. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|Voice")
	TObjectPtr<UInputAction> CycleSpellAction;

	// --- Survival & UI ---

	/** Puppet Tug-of-War QTE mash input (e.g., Space or F, routed to AScrubbyPlayerBase::SubmitPuppetSkillCheckInput). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|UI")
	TObjectPtr<UInputAction> PuppetQTEAction;

	/** Pause / Settings menu toggle action (e.g., Escape or P). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|UI")
	TObjectPtr<UInputAction> PauseMenuAction;

	/** Cleaning Task Checklist overlay toggle action (e.g., Tab). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input|UI")
	TObjectPtr<UInputAction> ToggleTaskListAction;

	/** Returns all unique non-null Mapping Contexts configured on this asset for Enhanced Input User Settings registration. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Input")
	TArray<UInputMappingContext*> GetAllConfiguredMappingContexts() const;
};
