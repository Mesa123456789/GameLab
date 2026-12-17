// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/MapGen/ScrubbyMapGenTypes.h"
#include "ScrubbyMapRoomInterface.h"
#include "ScrubbyRoomPrefabBase.generated.h"

class UBoxComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UScrubbyMapThemeDataAsset;
class UStaticMesh;

/**
 * Single Source of Truth base class for BP_Room_* prefabs.
 * Designers author SizeCells, DoorSlots, DisplayName, ElevationCm, flags, and materials directly on this Blueprint;
 * UScrubbyMapThemeDataAsset reads them straight from the BP CDO so Viewport preview and generated rooms always match 1:1.
 * Includes a realtime Lumen-accurate 3D Editor Shell Preview (walls with doorway cutouts, corner pillars, floor, ceiling).
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyRoomPrefabBase : public AActor, public IScrubbyMapRoomInterface
{
	GENERATED_BODY()

public:
	AScrubbyRoomPrefabBase();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** Builds a complete FScrubbyMapRoomDefinition from this room prefab's authored properties. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Room")
	FScrubbyMapRoomDefinition BuildRoomDefinition() const;

	// ~ IScrubbyMapRoomInterface
	virtual void OnMapRoomInitialized_Implementation(
		const FScrubbyPlacedRoom& RoomData,
		const TArray<FScrubbyDoorwayPlacement>& RoomDoorways,
		int32 MapSeed) override;

protected:
	/** Root scene component centered on the room floor. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	TObjectPtr<USceneComponent> RoomRoot;

	/** Editor-only wireframe bounds guide showing exact room footprint (SizeCells * CellSizeCm). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|RoomPreview")
	TObjectPtr<UBoxComponent> RoomBoundsGuide;

	// --- Authoritative Room Definition (Used Directly by Map Generator) ---

	/** Unique room identifier (e.g., "PuppetStorage", "PropStorage"). Defaults to Blueprint class name if None. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	FName RoomId = NAME_None;

	/** Short numeric/code label shown in floor plans & debug overlays (e.g., "01", "06"). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	FString RoomCode;

	/** English HUD/location display name (e.g., "PUPPET STORAGE"). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	FText DisplayName;

	/** Optional gameplay role tags (e.g., "Room.Start", "Room.Hub", "Room.GhostSpawn.Puppet"). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	TArray<FName> RoleTags;

	/** Authoritative room footprint in grid cells (X = width East/Right, Y = depth North/Forward). Drives BOTH preview and MapGen. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room", meta = (ClampMin = "1"))
	FIntPoint SizeCells = FIntPoint(3, 3);

	/** Authoritative allowed doorway slots along this room's walls. Drives BOTH preview cutouts and A* corridor carving. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	TArray<FScrubbyDoorSlotSpec> DoorSlots;

	/** Floor height offset in cm relative to ground level (e.g., 60.0 cm for Stage +0.60 m). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	float ElevationCm = 0.0f;

	/** True for the Start Room (Foyer) where reachability begins and MainEntrance connects. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	bool bIsStartRoom = false;

	/** True for the central Hub Room (Auditorium) that receives a forced loop edge and loop validation. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	bool bIsHubRoom = false;

	/** True for the room where G1 Puppet always spawns (06 Puppet Storage). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	bool bIsPuppetSpawnRoom = false;

	/** Opt-in 90-degree room rotation for future themes (kept false for Abandoned Theatre per GDD). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	bool bAllow90DegreeRotation = false;

	/** Selection weight when this room is placed in a Theme's OptionalRoomPrefabPool. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room", meta = (ClampMin = "0.01"))
	float OptionalPoolWeight = 1.0f;

	/** When true, skips generating C++ greybox floor/ceiling/outer walls in the real match (use only if BP owns outer walls). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	bool bSkipGreyboxShell = false;

	/** Optional per-room floor material override (shown in realtime preview and real match). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	TSoftObjectPtr<UMaterialInterface> FloorMaterialOverride;

	/** Optional per-room interior wall lining material override (shown in realtime preview and real match). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	TSoftObjectPtr<UMaterialInterface> WallMaterialOverride;

	/** Optional per-room ceiling material override (shown in realtime preview and real match). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Room")
	TSoftObjectPtr<UMaterialInterface> CeilingMaterialOverride;

	// --- Realtime 3D Editor Shell Preview (Hidden In Game, Zero Runtime Cost) ---

	/** Renders a solid 3D room shell (walls with doorway cutouts, corner pillars, floor) inside the Blueprint Editor Viewport. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|RoomPreview")
	bool bShowPreviewRoomShell = true;

	/** Renders the ceiling slab in the Blueprint Editor Viewport (uncheck temporarily while placing furniture top-down). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|RoomPreview", meta = (EditCondition = "bShowPreviewRoomShell"))
	bool bShowPreviewCeiling = true;

	/** Shows the blue room bounds wireframe and green doorway clearance zones inside the Blueprint Editor Viewport. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|RoomPreview")
	bool bShowGuideWireframes = true;

	/** Optional Theme DataAsset providing default preview wall/floor/ceiling materials & dimensions (defaults to Theater kit). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|RoomPreview")
	TSoftObjectPtr<UScrubbyMapThemeDataAsset> PreviewTheme;

	/** Grid cell size in cm used by the Editor Viewport preview (default 200 cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|RoomPreview", meta = (ClampMin = "100.0"))
	float PreviewCellSizeCm = 200.0f;

	/** Ceiling height in cm used by the Editor Viewport preview. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|RoomPreview", meta = (ClampMin = "200.0"))
	float PreviewCeilingHeightCm = 360.0f;

	/** Wall thickness in cm used by the Editor Viewport preview. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|RoomPreview", meta = (ClampMin = "10.0"))
	float PreviewWallThicknessCm = 25.0f;

	/** Blueprint hook invoked once C++ spawns this room with its connected doorways and seed. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Room")
	void BP_OnRoomInitialized(
		const FScrubbyPlacedRoom& RoomData,
		const TArray<FScrubbyDoorwayPlacement>& RoomDoorways,
		int32 MapSeed);

private:
	void RefreshEditorGuides();

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> PreviewFloorISM;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> PreviewWallISM;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> PreviewCeilingISM;

	UPROPERTY()
	TObjectPtr<UStaticMesh> FallbackUnitCubeMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> DoorClearanceGuides;
};
