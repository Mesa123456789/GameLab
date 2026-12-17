// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Systems/MapGen/ScrubbyMapGenTypes.h"
#include "ScrubbyMapThemeDataAsset.generated.h"

class AActor;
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

	/** Unique identifier for this map theme (e.g., "AbandonedTheatre", "NoblemanMansion", "OldMall"). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Theme")
	FName ThemeId = TEXT("AbandonedTheatre");

	/** Player-facing location name for this theme. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Theme")
	FText ThemeDisplayName;

	// --- Grid & Lumen-Tight Geometry ---

	/** Generation grid width in cells (X / East-West). GDD Theatre: 22 cells = 44 m. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Grid", meta = (ClampMin = "8", ClampMax = "64"))
	int32 GridWidthCells = 22;

	/** Generation grid height in cells (Y / North-South). GDD Theatre: 14 cells = 28 m. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Grid", meta = (ClampMin = "8", ClampMax = "64"))
	int32 GridHeightCells = 14;

	/** Size of a single grid cell in cm (GDD default: 200 cm = 2.0 m). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Grid", meta = (ClampMin = "100.0", ClampMax = "500.0"))
	float CellSizeCm = 200.0f;

	/** Floor-to-ceiling height of generated walls in cm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Geometry", meta = (ClampMin = "200.0"))
	float WallHeightCm = 360.0f;

	/** Wall thickness in cm (>= 25 cm recommended for UE5 Lumen light-tightness). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Geometry", meta = (ClampMin = "10.0"))
	float WallThicknessCm = 25.0f;

	/** Floor slab thickness in cm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Geometry", meta = (ClampMin = "5.0"))
	float FloorThicknessCm = 24.0f;

	/** Ceiling slab thickness in cm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Geometry", meta = (ClampMin = "5.0"))
	float CeilingThicknessCm = 24.0f;

	/** Clear doorway opening width in cm (GDD: 140 cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Geometry", meta = (ClampMin = "80.0"))
	float DoorOpeningWidthCm = 140.0f;

	/** Clear doorway opening height in cm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Geometry", meta = (ClampMin = "180.0"))
	float DoorOpeningHeightCm = 240.0f;

	// --- Room Placement & Vazgriz Graph Parameters ---

	/** Minimum gap in cells between random rooms (GDD: 1 cell = 2 m). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Algorithm", meta = (ClampMin = "0", ClampMax = "4"))
	int32 MinRoomSpacingCells = 1;

	/** Minimum gap in cells between random rooms and fixed landmark rooms (GDD: 2 cells = 4 m). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Algorithm", meta = (ClampMin = "0", ClampMax = "6"))
	int32 MinFixedRoomSpacingCells = 2;

	/** Outer corridor ring margin on West, East, and North grid edges so exterior-facing door slots never trap. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Algorithm", meta = (ClampMin = "0", ClampMax = "3"))
	int32 OuterRoomPlacementMarginCells = 1;

	/** When true, forces at least one extra Delaunay edge into the Hub room (Auditorium) to create an escape loop. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Algorithm")
	bool bForceHubLoopEdge = true;

	/** Probability [0..1] of adding each remaining non-MST Delaunay edge (GDD: 0.125 = 12.5%). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Algorithm", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ExtraLoopEdgeChance = 0.125f;

	/** A* step cost for carving a brand-new empty grid cell. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Algorithm", meta = (ClampMin = "0.1"))
	float EmptyCellCarveCost = 3.0f;

	/** A* step cost for reusing an already-carved corridor cell (cheaper so hallways merge cleanly). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Algorithm", meta = (ClampMin = "0.1"))
	float ExistingCorridorCost = 1.0f;

	/** A* penalty for changing cardinal direction to prevent staircase zig-zag hallways. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Algorithm", meta = (ClampMin = "0.0"))
	float CorridorTurnPenalty = 0.6f;

	/** A* penalty added when carving a cell creates a 2x2 open corridor clump (keeps crisp 2m hallways). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Algorithm", meta = (ClampMin = "0.0"))
	float CorridorClump2x2Penalty = 2.5f;

	/** Inner placement retries per seed before advancing to the next candidate seed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Algorithm", meta = (ClampMin = "1"))
	int32 MaxRoomPlacementAttempts = 200;

	/** Maximum consecutive seed increments tried if a layout fails placement or GDD validation. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Algorithm", meta = (ClampMin = "1"))
	int32 MaxSeedRetries = 64;

	// --- Room Lists & Difficulty Modifiers ---

	/** Landmark rooms placed at fixed grid coordinates every run (e.g., Foyer, Auditorium, Stage). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Rooms")
	TArray<FScrubbyMapRoomDefinition> FixedRooms;

	/** Mandatory procedural rooms always included in every generated map for this theme. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Rooms")
	TArray<FScrubbyMapRoomDefinition> RequiredRandomRooms;

	/** Optional room pool for themes that draw N extra rooms (e.g., Mansion/Mall). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Rooms")
	TArray<FScrubbyMapRoomDefinition> OptionalRoomPool;

	/** Base count of rooms drawn from OptionalRoomPool (0 for Abandoned Theatre). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Rooms", meta = (ClampMin = "0"))
	int32 BaseOptionalRoomCount = 0;

	/** Optional per-difficulty overrides (task density, breakables, extra loops, optional rooms). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Rooms")
	TMap<EScrubbyMissionDifficulty, FScrubbyMapDifficultyModifier> DifficultyModifiers;

	// --- Validation, Atmosphere & Corridor Props ---

	/** GDD layout validation constraints evaluated after corridor carving. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Validation")
	FScrubbyMapGenValidationRules ValidationRules;

	/** Atmosphere, lighting, fog, and ambience settings applied when this theme is active. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Atmosphere")
	FScrubbyMapThemeAtmospherePreset Atmosphere;

	/** Minimum clear walkway width in cm preserved after placing any corridor prop (GDD: 120 cm = 1.2 m). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Props", meta = (ClampMin = "60.0"))
	float MinClearWalkwayWidthCm = 120.0f;

	/** Corridor prop spawn rules matched by corridor cell topology. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Props")
	TArray<FScrubbyCorridorPropRule> CorridorPropRules;

	// --- Modular Mesh & Material Kit (Falls Back to /Engine/BasicShapes/Cube When Unset) ---

	/** Modular unit cube/mesh scaled per floor tile (expected 100x100x100 cm unit box like BasicShapes/Cube). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Kit")
	TSoftObjectPtr<UStaticMesh> FloorMesh;

	/** Modular unit mesh scaled per ceiling tile. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Kit")
	TSoftObjectPtr<UStaticMesh> CeilingMesh;

	/** Modular unit mesh scaled per wall segment & doorframe jamb/header. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Kit")
	TSoftObjectPtr<UStaticMesh> WallMesh;

	/** Modular unit mesh used for Lumen light-tight corner pillars. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Kit")
	TSoftObjectPtr<UStaticMesh> CornerPillarMesh;

	/** Modular unit mesh used for Stage steps & plinth skirts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Kit")
	TSoftObjectPtr<UStaticMesh> StepMesh;

	/** Default floor material applied to corridors & rooms without FloorMaterialOverride. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Kit")
	TSoftObjectPtr<UMaterialInterface> FloorMaterial;

	/** Default ceiling material applied to corridors & rooms without CeilingMaterialOverride. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Kit")
	TSoftObjectPtr<UMaterialInterface> CeilingMaterial;

	/** Default wall material applied to corridors, outer shells, and corner pillars. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Kit")
	TSoftObjectPtr<UMaterialInterface> WallMaterial;

	/** Optional floor material specifically for elevated Stage rooms (ElevationCm > 0) when FloorMaterialOverride is unset. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Kit")
	TSoftObjectPtr<UMaterialInterface> StageFloorMaterial;

	/** Optional replicated BP_Door spawned in interior doorways (empty = walkable open archways). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Kit")
	TSoftClassPtr<AActor> DoorActorClass;

	/** Optional replicated BP_Door spawned at the Start Room's Main Entrance (Bus -> Building airlock). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Kit")
	TSoftClassPtr<AActor> MainEntranceDoorActorClass;

	// --- Server-Authoritative Gameplay Spawning ---

	/** Blueprint class for G1 Puppet (always forced into PuppetStorage / Room.GhostSpawn.Puppet). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Gameplay")
	TSoftClassPtr<AActor> PuppetGhostClass;

	/** Blueprint class for G2 Kuman. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Gameplay")
	TSoftClassPtr<AActor> KumanGhostClass;

	/** Blueprint class for G3 Nobleman. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Gameplay")
	TSoftClassPtr<AActor> NoblemanGhostClass;

	/** Pool of BP_Stain classes spawned at CleaningTask_Stain markers (or greybox fallback spots). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Gameplay")
	TArray<TSoftClassPtr<AActor>> StainClasses;

	/** Pool of BP_Cobweb classes spawned at CleaningTask_Cobweb markers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Gameplay")
	TArray<TSoftClassPtr<AActor>> CobwebClasses;

	/** Pool of BP_Garbage classes spawned at CleaningTask_Garbage markers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Gameplay")
	TArray<TSoftClassPtr<AActor>> GarbageClasses;

	/** Pool of BP_BreakableVase classes spawned at BreakableCollectible markers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Gameplay")
	TArray<TSoftClassPtr<AActor>> BreakableCollectibleClasses;

	/** Number of fallback cleanable tasks spawned per non-start room if a room prefab has no task markers yet. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Gameplay", meta = (ClampMin = "0", ClampMax = "10"))
	int32 FallbackCleanablesPerRoom = 2;

	/** Maximum breakable collectibles spawned per map (scaled by difficulty). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Gameplay", meta = (ClampMin = "0", ClampMax = "32"))
	int32 MaxBreakablesPerMap = 6;

	/** Editor button populating exact GDD v1.4 Abandoned Theatre rooms, dimensions, and door slots. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "ScrubbyBoo|MapGen")
	void PopulateAbandonedTheatreDefaults();

	/** Populates any UScrubbyMapThemeDataAsset with GDD v1.4 Abandoned Theatre defaults. */
	static void FillAbandonedTheatreDefaults(UScrubbyMapThemeDataAsset* TargetTheme);

	/** Collects all non-null soft object paths referenced by this theme for async FStreamableManager loading. */
	void GatherSoftAssetPathsForAsyncLoad(TArray<FSoftObjectPath>& OutPaths) const;
};
