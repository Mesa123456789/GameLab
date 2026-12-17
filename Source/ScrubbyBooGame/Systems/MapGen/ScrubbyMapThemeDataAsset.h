// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Systems/MapGen/ScrubbyMapGenTypes.h"
#include "ScrubbyMapThemeDataAsset.generated.h"

class AActor;
class AScrubbyRoomPrefabBase;
class UMaterialInterface;
class UStaticMesh;

/**
 * Designer-configured Theme DataAsset defining a location's procedural layout rules,
 * room prefabs, modular Lumen-safe kit, corridor props, atmosphere preset, and server-spawned gameplay classes.
 * Multiple Jobs in DA_JobCatalog can share the same 1 Unreal level and swap themes via this asset.
 */
UCLASS(BlueprintType)
class SCRUBBYBOOGAME_API UScrubbyMapThemeDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UScrubbyMapThemeDataAsset();

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	// =========================================================================
	// 01 - Theme Info
	// =========================================================================

	/** Unique identifier for this map theme (e.g., "AbandonedTheatre", "NoblemanMansion", "OldMall"). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "01 - Theme Info")
	FName ThemeId = TEXT("AbandonedTheatre");

	/** Player-facing location name for this theme. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "01 - Theme Info")
	FText ThemeDisplayName;

	/** Editor button populating exact GDD v1.4 Abandoned Theatre rooms, dimensions, and door slots. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "01 - Theme Info")
	void PopulateAbandonedTheatreDefaults();

	// =========================================================================
	// 02 - Rooms
	// =========================================================================

	/** Drag-and-drop BP_Room_* prefabs placed at fixed grid positions (overrides matching greybox room by RoomId). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "02 - Rooms", meta = (TitleProperty = "RoomPrefabClass"))
	TArray<FScrubbyFixedRoomPrefabEntry> FixedRoomPrefabs;

	/** Drag-and-drop BP_Room_* prefabs always included in every generated map (each BP owns its SizeCells, DoorSlots & materials). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "02 - Rooms")
	TArray<TSoftClassPtr<AScrubbyRoomPrefabBase>> RequiredRoomPrefabs;

	/** Drag-and-drop optional BP_Room_* prefab pool drawn randomly when BaseOptionalRoomCount > 0 (e.g., Mansion/Mall). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "02 - Rooms")
	TArray<TSoftClassPtr<AScrubbyRoomPrefabBase>> OptionalRoomPrefabPool;

	/** Base count of rooms drawn from OptionalRoomPrefabPool / OptionalRoomPool (0 for Abandoned Theatre). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "02 - Rooms", meta = (ClampMin = "0"))
	int32 BaseOptionalRoomCount = 0;

	/** Per-difficulty gameplay modifiers (task density, breakables, extra loops, optional rooms). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "02 - Rooms")
	TMap<EScrubbyMissionDifficulty, FScrubbyMapDifficultyModifier> DifficultyModifiers;

	/** Greybox fallback definitions for landmark rooms without a matching BP_Room_* in FixedRoomPrefabs. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "02 - Rooms", meta = (DisplayName = "Fallback Greybox Fixed Rooms"))
	TArray<FScrubbyMapRoomDefinition> FixedRooms;

	/** Greybox fallback definitions for mandatory procedural rooms without a matching BP_Room_* in RequiredRoomPrefabs. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "02 - Rooms", meta = (DisplayName = "Fallback Greybox Required Rooms"))
	TArray<FScrubbyMapRoomDefinition> RequiredRandomRooms;

	/** Greybox fallback definitions for optional room pool. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "02 - Rooms", meta = (DisplayName = "Fallback Greybox Optional Pool"))
	TArray<FScrubbyMapRoomDefinition> OptionalRoomPool;

	// =========================================================================
	// 03 - Ghosts (R.E.P.O. Director)
	// =========================================================================

	/** R.E.P.O.-style Ghost Spawn & Relocation Director config (Tier pools, Difficulty rosters, Swarm packs, Relocation timing). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "03 - Ghosts", meta = (ShowOnlyInnerProperties))
	FScrubbyGhostDirectorConfig GhostDirectorConfig;

	// =========================================================================
	// 04 - Cleaning & Props
	// =========================================================================

	/** Pool of BP_Stain classes spawned at CleaningTask_Stain markers (or greybox fallback spots). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "04 - Cleaning & Props")
	TArray<TSoftClassPtr<AActor>> StainClasses;

	/** Pool of BP_Cobweb classes spawned at CleaningTask_Cobweb markers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "04 - Cleaning & Props")
	TArray<TSoftClassPtr<AActor>> CobwebClasses;

	/** Pool of BP_Garbage classes spawned at CleaningTask_Garbage markers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "04 - Cleaning & Props")
	TArray<TSoftClassPtr<AActor>> GarbageClasses;

	/** Pool of BP_BreakableVase classes spawned at BreakableCollectible markers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "04 - Cleaning & Props")
	TArray<TSoftClassPtr<AActor>> BreakableCollectibleClasses;

	/** Number of fallback cleanable tasks spawned per non-start room if a room prefab has no task markers yet. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "04 - Cleaning & Props", meta = (ClampMin = "0", ClampMax = "10"))
	int32 FallbackCleanablesPerRoom = 2;

	/** Maximum breakable collectibles spawned per map (scaled by difficulty). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "04 - Cleaning & Props", meta = (ClampMin = "0", ClampMax = "32"))
	int32 MaxBreakablesPerMap = 6;

	/** Corridor prop spawn rules matched by corridor cell topology. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "04 - Cleaning & Props", meta = (TitleProperty = "PropId"))
	TArray<FScrubbyCorridorPropRule> CorridorPropRules;

	/** Minimum clear walkway width in cm preserved after placing any corridor prop (GDD: 120 cm = 1.2 m). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "04 - Cleaning & Props", meta = (ClampMin = "60.0"))
	float MinClearWalkwayWidthCm = 120.0f;

	// =========================================================================
	// 05 - Visuals & Lighting
	// =========================================================================

	/** Default floor material applied to corridors & rooms without FloorMaterialOverride. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "05 - Visuals & Lighting")
	TSoftObjectPtr<UMaterialInterface> FloorMaterial;

	/** Default wall material applied to corridors, outer shells, and corner pillars. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "05 - Visuals & Lighting")
	TSoftObjectPtr<UMaterialInterface> WallMaterial;

	/** Default ceiling material applied to corridors & rooms without CeilingMaterialOverride. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "05 - Visuals & Lighting")
	TSoftObjectPtr<UMaterialInterface> CeilingMaterial;

	/** Optional floor material specifically for elevated Stage rooms (ElevationCm > 0) when FloorMaterialOverride is unset. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "05 - Visuals & Lighting")
	TSoftObjectPtr<UMaterialInterface> StageFloorMaterial;

	/** Optional replicated BP_Door spawned in interior doorways (empty = walkable open archways). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "05 - Visuals & Lighting")
	TSoftClassPtr<AActor> DoorActorClass;

	/** Optional replicated BP_Door spawned at the Start Room's Main Entrance (Bus -> Building airlock). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "05 - Visuals & Lighting")
	TSoftClassPtr<AActor> MainEntranceDoorActorClass;

	/** Atmosphere, sky light, fog, and ambience settings applied when this theme is active. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "05 - Visuals & Lighting")
	FScrubbyMapThemeAtmospherePreset Atmosphere;

	/** Corridor exterior windows, moonlight spotlights, and interior lamp configuration. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "05 - Visuals & Lighting")
	FScrubbyMapLightingAndWindowConfig LightingAndWindows;

	/** Modular unit cube/mesh scaled per floor tile (expected 100x100x100 cm unit box like BasicShapes/Cube). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "05 - Visuals & Lighting")
	TSoftObjectPtr<UStaticMesh> FloorMesh;

	/** Modular unit mesh scaled per ceiling tile. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "05 - Visuals & Lighting")
	TSoftObjectPtr<UStaticMesh> CeilingMesh;

	/** Modular unit mesh scaled per wall segment & doorframe jamb/header. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "05 - Visuals & Lighting")
	TSoftObjectPtr<UStaticMesh> WallMesh;

	/** Modular unit mesh used for Lumen light-tight corner pillars. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "05 - Visuals & Lighting")
	TSoftObjectPtr<UStaticMesh> CornerPillarMesh;

	/** Modular unit mesh used for Stage steps & plinth skirts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "05 - Visuals & Lighting")
	TSoftObjectPtr<UStaticMesh> StepMesh;

	// =========================================================================
	// 06 - Layout & Advanced
	// =========================================================================

	/** Generation grid width in cells (X / East-West). Theatre 38x26 scale = 76 m. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "06 - Layout & Advanced", meta = (ClampMin = "8", ClampMax = "64"))
	int32 GridWidthCells = 38;

	/** Generation grid height in cells (Y / North-South). Theatre 38x26 scale = 52 m. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "06 - Layout & Advanced", meta = (ClampMin = "8", ClampMax = "64"))
	int32 GridHeightCells = 26;

	/** Size of a single grid cell in cm (GDD default: 200 cm = 2.0 m). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "06 - Layout & Advanced", meta = (ClampMin = "100.0", ClampMax = "500.0"))
	float CellSizeCm = 200.0f;

	/** Floor-to-ceiling height of generated walls in cm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "06 - Layout & Advanced", meta = (ClampMin = "200.0"))
	float WallHeightCm = 360.0f;

	/** Wall thickness in cm (>= 25 cm recommended for UE5 Lumen light-tightness). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "06 - Layout & Advanced", meta = (ClampMin = "10.0"))
	float WallThicknessCm = 25.0f;

	/** Clear doorway opening width in cm (GDD: 140 cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "06 - Layout & Advanced", meta = (ClampMin = "80.0"))
	float DoorOpeningWidthCm = 140.0f;

	/** Clear doorway opening height in cm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "06 - Layout & Advanced", meta = (ClampMin = "180.0"))
	float DoorOpeningHeightCm = 240.0f;

	/** Floor slab thickness in cm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "5.0"))
	float FloorThicknessCm = 24.0f;

	/** Ceiling slab thickness in cm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "5.0"))
	float CeilingThicknessCm = 24.0f;

	/** Minimum gap in cells between random rooms (3 cells = 6 m). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "0", ClampMax = "6"))
	int32 MinRoomSpacingCells = 3;

	/** Minimum gap in cells between random rooms and fixed landmark rooms (4 cells = 8 m). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "0", ClampMax = "8"))
	int32 MinFixedRoomSpacingCells = 4;

	/** Outer corridor ring margin on West, East, and North grid edges so exterior-facing door slots never trap. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "0", ClampMax = "3"))
	int32 OuterRoomPlacementMarginCells = 1;

	/** When true, forces at least one extra Delaunay edge into the Hub room (Auditorium) to create an escape loop. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced")
	bool bForceHubLoopEdge = true;

	/** When true, pre-carves a clean Left/Right/Backstage corridor circuit wrapping the fixed Hub & Stage core before A*. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced")
	bool bCarveHubBackstageCircuit = true;

	/** Probability [0..1] of adding each remaining non-MST Delaunay edge (GDD: 0.125 = 12.5%). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ExtraLoopEdgeChance = 0.125f;

	/** A* step cost for carving a brand-new empty grid cell. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "0.1"))
	float EmptyCellCarveCost = 3.0f;

	/** A* step cost for reusing an already-carved corridor cell (cheaper so hallways merge cleanly). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "0.1"))
	float ExistingCorridorCost = 1.0f;

	/** A* penalty for changing cardinal direction to prevent staircase zig-zag hallways. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "0.0"))
	float CorridorTurnPenalty = 0.6f;

	/** A* penalty added when carving a cell creates a 2x2 open corridor clump (keeps crisp 2m hallways). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "0.0"))
	float CorridorClump2x2Penalty = 2.5f;

	/** Inner placement retries per seed before advancing to the next candidate seed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "1"))
	int32 MaxRoomPlacementAttempts = 200;

	/** Maximum consecutive seed increments tried if a layout fails placement or GDD validation. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced", meta = (ClampMin = "1"))
	int32 MaxSeedRetries = 64;

	/** GDD layout validation constraints evaluated after corridor carving. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, AdvancedDisplay, Category = "06 - Layout & Advanced")
	FScrubbyMapGenValidationRules ValidationRules;

	/** Populates any UScrubbyMapThemeDataAsset with GDD v1.4 Abandoned Theatre defaults. */
	static void FillAbandonedTheatreDefaults(UScrubbyMapThemeDataAsset* TargetTheme);

	/** Collects all non-null soft object paths referenced by this theme for async FStreamableManager loading. */
	void GatherSoftAssetPathsForAsyncLoad(TArray<FSoftObjectPath>& OutPaths) const;

	/** Synchronously loads all referenced BP_Room_* prefab classes so CDO SizeCells and DoorSlots are available to the solver. */
	void LoadRoomPrefabClassesSynchronous() const;
};
