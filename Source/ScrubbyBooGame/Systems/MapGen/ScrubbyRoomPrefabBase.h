// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/MapGen/ScrubbyMapGenTypes.h"
#include "ScrubbyMapRoomInterface.h"
#include "ScrubbyRoomPrefabBase.generated.h"

class UBoxComponent;

/**
 * Recommended base class for BP_Room_* prefabs.
 * Non-replicated by default (deterministic static shell spawned on both Server & Clients),
 * with an Editor Viewport wireframe footprint + doorway clearance guide so designers
 * never place furniture blocking dynamic doorways or sticking outside room bounds.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyRoomPrefabBase : public AActor, public IScrubbyMapRoomInterface
{
	GENERATED_BODY()

public:
	AScrubbyRoomPrefabBase();

	virtual void OnConstruction(const FTransform& Transform) override;

	// ~ IScrubbyMapRoomInterface
	virtual void OnMapRoomInitialized_Implementation(
		const FScrubbyPlacedRoom& RoomData,
		const TArray<FScrubbyDoorwayPlacement>& RoomDoorways,
		int32 MapSeed) override;

protected:
	/** Root scene component centered on the room floor. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Room")
	TObjectPtr<USceneComponent> RoomRoot;

	/** Editor-only wireframe bounds guide showing exact room footprint (SizeCells * CellSizeCm). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|RoomGuide")
	TObjectPtr<UBoxComponent> RoomBoundsGuide;

	/** Room footprint in grid cells shown in the Blueprint Editor Viewport guide (does not affect Theme rules). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|RoomGuide", meta = (ClampMin = "1"))
	FIntPoint PreviewSizeCells = FIntPoint(3, 3);

	/** Grid cell size in cm used by the Editor Viewport guide (default 200 cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|RoomGuide", meta = (ClampMin = "100.0"))
	float PreviewCellSizeCm = 200.0f;

	/** Ceiling height in cm used by the Editor Viewport guide. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|RoomGuide", meta = (ClampMin = "200.0"))
	float PreviewCeilingHeightCm = 360.0f;

	/** Wall sides that may receive doors — draws green clearance zones inside the BP Editor so furniture stays clear. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|RoomGuide")
	TArray<EScrubbyCardinalDir> PreviewDoorSides;

	/** Blueprint hook invoked once C++ spawns this room with its connected doorways and seed. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|MapGen|Room")
	void BP_OnRoomInitialized(
		const FScrubbyPlacedRoom& RoomData,
		const TArray<FScrubbyDoorwayPlacement>& RoomDoorways,
		int32 MapSeed);

private:
	void RefreshEditorGuides();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> DoorClearanceGuides;
};
