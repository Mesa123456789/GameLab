// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Systems/MapGen/ScrubbyMapGenTypes.h"
#include "ScrubbyMapMarkerComponent.generated.h"

class AActor;

/**
 * Lightweight designer marker placed inside BP_Room_* prefabs (or fixed rooms)
 * indicating valid locations for Cleaning Tasks, Breakables, Ghosts, Patrol Waypoints,
 * ExitZone, EquipmentSpawner, or Door Slots. Hidden in game with zero tick overhead.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyMapMarkerComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UScrubbyMapMarkerComponent();

	/** Semantic role of this marker inside the generated map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Marker")
	EScrubbyMapMarkerType MarkerType = EScrubbyMapMarkerType::CleaningTask_Stain;

	/** Outward wall direction when MarkerType == DoorSlot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Marker", meta = (EditCondition = "MarkerType == EScrubbyMapMarkerType::DoorSlot"))
	EScrubbyCardinalDir DoorSlotDirection = EScrubbyCardinalDir::North;

	/** Optional filter tag (e.g., matching room theme variant or custom BP lookup). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Marker")
	FName MarkerTag = NAME_None;

	/** Progress weight assigned if this marker spawns a cleanable task. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Marker", meta = (ClampMin = "0.1"))
	float TaskWeight = 1.0f;

	/** Whether a cleanable spawned at this marker is mandatory for 100% completion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Marker")
	bool bMandatoryTask = true;

	/** Optional class override spawning this exact Actor class instead of the Theme's pool. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Marker")
	TSubclassOf<AActor> ActorClassOverride;
};
