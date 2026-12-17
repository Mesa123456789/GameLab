// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/Director/ScrubbyChaosDirectorTypes.h"
#include "ScrubbyMapGenTypes.generated.h"

class AActor;
class AScrubbyRoomPrefabBase;
class UMaterialInterface;
class USoundBase;
class UStaticMesh;

/**
 * Grid cardinal directions for room door slots, corridor carving, and wall orientation.
 * Coordinate mapping (upright in UE Top Viewport with +X forward into the building):
 * - North = (0, +1) -> Local +X (Yaw 0 deg)
 * - East  = (+1, 0) -> Local +Y (Yaw 90 deg)
 * - South = (0, -1) -> Local -X (Yaw 180 deg)
 * - West  = (-1, 0) -> Local -Y (Yaw 270 deg)
 */
UENUM(BlueprintType)
enum class EScrubbyCardinalDir : uint8
{
	North UMETA(DisplayName = "North (+X)"),
	East  UMETA(DisplayName = "East (+Y)"),
	South UMETA(DisplayName = "South (-X)"),
	West  UMETA(DisplayName = "West (-Y)")
};

/** Occupancy type of a single grid cell in the procedural layout. */
UENUM(BlueprintType)
enum class EScrubbyMapCellType : uint8
{
	Empty      UMETA(DisplayName = "Empty / Exterior"),
	FixedRoom  UMETA(DisplayName = "Fixed Room"),
	RandomRoom UMETA(DisplayName = "Random Room"),
	Corridor   UMETA(DisplayName = "Corridor")
};

/** Designer marker types placed inside BP_Room_* prefabs via UScrubbyMapMarkerComponent. */
UENUM(BlueprintType)
enum class EScrubbyMapMarkerType : uint8
{
	DoorSlot              UMETA(DisplayName = "Door Slot"),
	CleaningTask_Stain    UMETA(DisplayName = "Cleaning Task: Stain"),
	CleaningTask_Cobweb   UMETA(DisplayName = "Cleaning Task: Cobweb"),
	CleaningTask_Garbage  UMETA(DisplayName = "Cleaning Task: Garbage"),
	BreakableCollectible  UMETA(DisplayName = "Breakable Collectible"),
	GhostPatrolWaypoint   UMETA(DisplayName = "Ghost Patrol Waypoint"),
	PlayerStart           UMETA(DisplayName = "Player Start"),
	ExitZone              UMETA(DisplayName = "Exit Zone"),
	EquipmentSpawner      UMETA(DisplayName = "Equipment Spawner")
};

/** Topological classification of a carved corridor cell used for prop placement. */
UENUM(BlueprintType)
enum class EScrubbyCorridorCellKind : uint8
{
	Normal   UMETA(DisplayName = "Normal"),
	Straight UMETA(DisplayName = "Straight Hallway"),
	Corner   UMETA(DisplayName = "Corner Turn"),
	Junction UMETA(DisplayName = "Junction (3+ way)"),
	DeadEnd  UMETA(DisplayName = "Dead End")
};

/** Allowed doorway slot along one wall of a room definition. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyDoorSlotSpec
{
	GENERATED_BODY()

	/** Which room wall faces outward toward the corridor or adjacent room. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	EScrubbyCardinalDir Side = EScrubbyCardinalDir::North;

	/** Cell offset along the wall (0..SideLength-1). -1 uses the wall center cell. Ignored if bAllowAnyCellOnSide is true. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	int32 OffsetAlongSide = -1;

	/** When true, A* may connect to any cell along this wall (e.g., Auditorium sides or Stage backstage). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	bool bAllowAnyCellOnSide = false;

	/** True when this slot is a wide internal passage directly joining an adjacent fixed room (e.g., Foyer <-> Auditorium). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	bool bIsInternalPassage = false;

	/** True when this slot is the building's primary entrance/exit connecting to the starting Bus/Van staging room. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	bool bIsMainEntrance = false;
};

/** Authored room blueprint definition (Fixed hero rooms or Random/Optional prefab rooms). */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyMapRoomDefinition
{
	GENERATED_BODY()

	/** Unique room identifier (e.g., "Foyer", "Auditorium", "PuppetStorage"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	FName RoomId = NAME_None;

	/** Short numeric/code label shown in floor plans & debug overlays (e.g., "01", "06"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	FString RoomCode;

	/** English HUD/location display name (e.g., "THEATER LOBBY", "PUPPET STORAGE"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	FText DisplayName;

	/** Optional gameplay role tags (e.g., "Room.Start", "Room.Hub", "Room.GhostSpawn.Puppet"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	TArray<FName> RoleTags;

	/** Room footprint in grid cells (unrotated; X = width East, Y = depth North). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen", meta = (ClampMin = "1"))
	FIntPoint SizeCells = FIntPoint(3, 3);

	/** True for fixed landmark rooms placed at FixedGridOrigin every run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	bool bIsFixedRoom = false;

	/** Fixed grid origin (bottom-left South-West cell) when bIsFixedRoom is true. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen", meta = (EditCondition = "bIsFixedRoom"))
	FIntPoint FixedGridOrigin = FIntPoint::ZeroValue;

	/** Floor height offset in cm relative to ground level (e.g., 60.0 cm for Stage +0.60m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	float ElevationCm = 0.0f;

	/** True for the entry room (01 Foyer) where reachability BFS begins and MainEntrance connects. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	bool bIsStartRoom = false;

	/** True for the central hub room (02 Auditorium) that receives a forced loop edge and loop validation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	bool bIsHubRoom = false;

	/** True for the room where G1 Puppet always starts (06 Puppet Storage). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	bool bIsPuppetSpawnRoom = false;

	/** Opt-in 90-degree room rotation for future themes (kept false for Abandoned Theatre per GDD). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	bool bAllow90DegreeRotation = false;

	/** Selection weight when this room is part of a theme's OptionalRoomPool. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen", meta = (ClampMin = "0.01"))
	float OptionalPoolWeight = 1.0f;

	/** Valid door connection slots along the room perimeter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	TArray<FScrubbyDoorSlotSpec> DoorSlots;

	/** Optional Blueprint room prefab (BP_Room_*). Outer walls & doorways are built automatically in C++. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	TSoftClassPtr<AActor> RoomPrefabClass;

	/** Optional per-room floor material override (uses theme default when unset). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Materials")
	TSoftObjectPtr<UMaterialInterface> FloorMaterialOverride;

	/** Optional per-room interior wall lining material override (keeps corridor side using theme default). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Materials")
	TSoftObjectPtr<UMaterialInterface> WallMaterialOverride;

	/** Optional per-room ceiling material override (uses theme default when unset). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Materials")
	TSoftObjectPtr<UMaterialInterface> CeilingMaterialOverride;

	/** When true, skips generating C++ greybox floor/ceiling/outer walls for this room (use when BP_Room_* or level owns its shell). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	bool bSkipGreyboxShell = false;
};

/** Drag-and-drop entry pairing a BP_Room_* prefab with its fixed grid origin (used for Foyer, Auditorium, Stage). */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyFixedRoomPrefabEntry
{
	GENERATED_BODY()

	/** Blueprint room prefab inheriting AScrubbyRoomPrefabBase (owns its own SizeCells, DoorSlots, and materials). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	TSoftClassPtr<AScrubbyRoomPrefabBase> RoomPrefabClass;

	/** Fixed grid origin (bottom-left South-West cell) where this landmark room is placed every run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen")
	FIntPoint FixedGridOrigin = FIntPoint::ZeroValue;
};

/** Atmosphere, lighting, fog, and ambience preset applied when a Theme loads into the single mission level. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyMapThemeAtmospherePreset
{
	GENERATED_BODY()

	/** When true, applies fog, skylight, post-process tint, and ambience overrides onto matching level actors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Atmosphere")
	bool bApplyAtmosphere = false;

	/** Exponential height fog inscattering color for this theme. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Atmosphere", meta = (EditCondition = "bApplyAtmosphere"))
	FLinearColor FogInscatteringColor = FLinearColor(0.05f, 0.06f, 0.09f, 1.0f);

	/** Exponential height fog density for this theme. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Atmosphere", meta = (EditCondition = "bApplyAtmosphere", ClampMin = "0.0", ClampMax = "0.2"))
	float FogDensity = 0.015f;

	/** Exponential height fog height falloff. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Atmosphere", meta = (EditCondition = "bApplyAtmosphere", ClampMin = "0.001"))
	float FogHeightFalloff = 0.2f;

	/** Ambient SkyLight color tint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Atmosphere", meta = (EditCondition = "bApplyAtmosphere"))
	FLinearColor SkyLightColor = FLinearColor(0.28f, 0.34f, 0.45f, 1.0f);

	/** Ambient SkyLight intensity. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Atmosphere", meta = (EditCondition = "bApplyAtmosphere", ClampMin = "0.0"))
	float SkyLightIntensity = 0.8f;

	/** Post-process color tint applied to an unbound PostProcessVolume in the level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Atmosphere", meta = (EditCondition = "bApplyAtmosphere"))
	FLinearColor PostProcessTint = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

	/** Post-process auto-exposure bias. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Atmosphere", meta = (EditCondition = "bApplyAtmosphere"))
	float ExposureBias = 0.0f;

	/** Optional background ambient sound loop played locally on all clients for this theme. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Atmosphere")
	TSoftObjectPtr<USoundBase> BackgroundAmbienceSound;

	/** Playback volume multiplier for BackgroundAmbienceSound. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Atmosphere", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float AmbienceVolume = 0.45f;
};

/** Per-difficulty tuning modifier applied on top of a Theme's base generation parameters. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyMapDifficultyModifier
{
	GENERATED_BODY()

	/** Additional optional rooms drawn from OptionalRoomPool at this difficulty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Difficulty", meta = (ClampMin = "0"))
	int32 ExtraOptionalRooms = 0;

	/** Optional override for extra loop edge chance (< 0 uses theme default). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Difficulty", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float ExtraLoopEdgeChanceOverride = -1.0f;

	/** Multiplier applied to spawned cleaning task counts when auto-spawning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Difficulty", meta = (ClampMin = "0.25", ClampMax = "3.0"))
	float CleaningTaskCountMultiplier = 1.0f;

	/** Multiplier applied to spawned breakable collectibles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Difficulty", meta = (ClampMin = "0.0", ClampMax = "3.0"))
	float BreakableCountMultiplier = 1.0f;

	/** Multiplier applied to corridor prop spawn probability. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Difficulty", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float CorridorPropChanceMultiplier = 1.0f;
};

/** Rule describing how a corridor prop spawns according to hallway topology (DeadEnd, Corner, Straight, etc.). */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyCorridorPropRule
{
	GENERATED_BODY()

	/** Identifier for this prop rule (e.g., "WoodenChest", "WovenBasket", "Bench"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Props")
	FName PropId = NAME_None;

	/** Topology type where this prop may appear (GDD: chests at DeadEnd, baskets at Corner, benches at Straight). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Props")
	EScrubbyCorridorCellKind TargetCellKind = EScrubbyCorridorCellKind::DeadEnd;

	/** Static mesh rendered locally via HISM (lightweight; preferred for static clutter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Props")
	TSoftObjectPtr<UStaticMesh> PropMesh;

	/** Optional Actor class alternative (replicated classes spawn Server-only; non-replicated locally). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Props")
	TSoftClassPtr<AActor> PropActorClass;

	/** Local offset from the attached corridor wall (X = inward from wall, Y = along wall, Z = height). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Props")
	FVector LocalOffsetFromWall = FVector(35.0f, 0.0f, 0.0f);

	/** Depth occupied from the wall in cm; validated so CellSizeCm - FootprintDepth >= MinClearWalkwayWidthCm (120 cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Props", meta = (ClampMin = "0.0"))
	float FootprintDepthFromWallCm = 65.0f;

	/** Probability [0..1] of placing this prop on an eligible cell. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Props", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SpawnChance = 0.65f;

	/** Maximum instances placed per map for this rule. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Props", meta = (ClampMin = "0"))
	int32 MaxInstances = 4;
};

/** Runtime placement result for a single room in a generated map. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyPlacedRoom
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 RoomIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FName RoomId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FString RoomCode;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<FName> RoleTags;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FIntPoint GridOrigin = FIntPoint::ZeroValue;

	/** Effective footprint in cells after applying RotationSteps90. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FIntPoint SizeCells = FIntPoint(1, 1);

	/** Clockwise 90-degree rotation steps applied (0..3). Always 0 when bAllow90DegreeRotation is false. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 RotationSteps90 = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	float ElevationCm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bIsFixedRoom = false;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bIsStartRoom = false;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bIsHubRoom = false;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bIsPuppetSpawnRoom = false;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FVector2D CenterGrid = FVector2D::ZeroVector;

	/** Resolved world transform at the room center floor (with rotation and Bus anchor applied). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FTransform WorldTransform = FTransform::Identity;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TSoftClassPtr<AActor> RoomPrefabClass;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TSoftObjectPtr<UMaterialInterface> FloorMaterialOverride;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TSoftObjectPtr<UMaterialInterface> WallMaterialOverride;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TSoftObjectPtr<UMaterialInterface> CeilingMaterialOverride;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bSkipGreyboxShell = false;
};

/** Exterior corridor window placement generated along outer empty-facing walls. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyCorridorWindowPlacement
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FIntPoint Cell = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	EScrubbyCardinalDir Side = EScrubbyCardinalDir::North;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FTransform WorldTransform = FTransform::Identity;
};

/** Optional exterior corridor windows, moonlight spotlights, and interior point lights for dark greybox/procedural maps. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyMapLightingAndWindowConfig
{
	GENERATED_BODY()

	/** When true, punches spaced window openings along exterior-facing corridor walls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting")
	bool bGenerateCorridorWindows = true;

	/** Minimum grid distance between adjacent exterior windows (cells). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting", meta = (ClampMin = "1"))
	int32 MinWindowSpacingCells = 3;

	/** Window opening width in cm (must fit inside CellSizeCm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting", meta = (ClampMin = "40.0"))
	float WindowWidthCm = 120.0f;

	/** Window sill height above floor in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting", meta = (ClampMin = "20.0"))
	float WindowSillHeightCm = 110.0f;

	/** Window pane height in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting", meta = (ClampMin = "40.0"))
	float WindowHeightCm = 150.0f;

	/** Translucent glass material applied to generated window panes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting")
	TSoftObjectPtr<UMaterialInterface> WindowGlassMaterial;

	/** When true, places a cool exterior moonlight SpotLight outside each corridor window. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting")
	bool bSpawnMoonlightSpotLights = true;

	/** Moonlight spotlight color. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting", meta = (EditCondition = "bSpawnMoonlightSpotLights"))
	FLinearColor MoonlightColor = FLinearColor(0.36f, 0.64f, 1.0f, 1.0f);

	/** Moonlight spotlight intensity in Candelas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting", meta = (EditCondition = "bSpawnMoonlightSpotLights", ClampMin = "0.0"))
	float MoonlightIntensityCandelas = 820.0f;

	/** When true, places lightweight shadowless PointLights inside random rooms and spaced corridors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting")
	bool bSpawnInteriorPointLights = true;

	/** Interior point light color. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting", meta = (EditCondition = "bSpawnInteriorPointLights"))
	FLinearColor InteriorLightColor = FLinearColor(0.52f, 0.72f, 1.0f, 1.0f);

	/** Intensity in Candelas for auto-placed room center lamps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting", meta = (EditCondition = "bSpawnInteriorPointLights", ClampMin = "0.0"))
	float RoomLightIntensityCandelas = 210.0f;

	/** Intensity in Candelas for auto-placed corridor lamps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting", meta = (EditCondition = "bSpawnInteriorPointLights", ClampMin = "0.0"))
	float CorridorLightIntensityCandelas = 95.0f;

	/** Minimum grid distance between adjacent auto-placed corridor lamps (cells). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Lighting", meta = (EditCondition = "bSpawnInteriorPointLights", ClampMin = "1"))
	int32 MinCorridorLightSpacingCells = 3;
};

/** Runtime placement result for a doorway or internal passage along a room wall. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyDoorwayPlacement
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 RoomIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FName RoomId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FIntPoint RoomCell = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FIntPoint OutsideCell = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	EScrubbyCardinalDir DirectionFromRoom = EScrubbyCardinalDir::North;

	/** True when connecting two adjacent fixed rooms directly without a door leaf. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bIsInternalPassage = false;

	/** True for the Start Room's primary Bus/Van connection doorway. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bIsMainEntrance = false;

	/** Height difference (OutsideElevationCm - RoomElevationCm), e.g., -60 cm for Stage backstage exits. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	float ElevationDeltaCm = 0.0f;

	/** World transform centered on the doorway threshold, facing outward along DirectionFromRoom. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FTransform WorldTransform = FTransform::Identity;
};

/** Named corridor hallway segment (auto-named 09-A, 09-B, ... longest first). */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyCorridorSegment
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FString CorridorName;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<FIntPoint> Cells;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 LengthCells = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	float LengthMeters = 0.0f;
};

/** Graph edge from Delaunay triangulation, Prim's MST, or loop selection. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyGraphEdge
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 NodeA = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 NodeB = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	float Distance = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bIsMSTEdge = false;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bIsForcedHubLoopEdge = false;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bIsExtraLoopEdge = false;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bIsInternalStructuralEdge = false;
};

/** Resolved placement of a single corridor prop instance. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyCorridorPropInstance
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FName PropId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FIntPoint Cell = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	EScrubbyCardinalDir AttachedWallDir = EScrubbyCardinalDir::North;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	EScrubbyCorridorCellKind CellKind = EScrubbyCorridorCellKind::Normal;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FTransform LocalTransform = FTransform::Identity;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 RuleIndex = INDEX_NONE;
};

/** GDD validation thresholds checked after A* corridor carving completes. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyMapGenValidationRules
{
	GENERATED_BODY()

	/** Every placed room must be reachable from the Start Room (Foyer). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Validation")
	bool bRequireAllRoomsReachable = true;

	/** Minimum independent cycles/loops passing through or around the Hub room (GDD: >= 1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Validation", meta = (ClampMin = "0"))
	int32 MinHubLoops = 1;

	/** Minimum total carved corridor cells (GDD: >= 26 cells = 52 m at 2 m/cell). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Validation", meta = (ClampMin = "0"))
	int32 MinCorridorCells = 26;

	/** Maximum allowed dead-end corridor cells (GDD: <= 3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Validation", meta = (ClampMin = "0"))
	int32 MaxDeadEnds = 3;

	/** Optional lower bound on max walk distance from Start Room in meters (0 = disabled). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Validation", meta = (ClampMin = "0.0"))
	float MinMaxWalkDistanceMeters = 0.0f;

	/** Optional upper bound on max walk distance from Start Room in meters (0 = disabled). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|MapGen|Validation", meta = (ClampMin = "0.0"))
	float MaxWalkDistanceMeters = 0.0f;
};

/** Validation metrics and pass/fail summary for a generated layout. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyMapGenValidationReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bPassed = false;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 RequestedSeed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 ResolvedSeed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 AttemptsUsed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bAllRoomsReachable = false;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 ReachableRoomCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 TotalRoomCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 HubLoopCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 TotalCorridorCells = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	float TotalCorridorMeters = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 DeadEndCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	float MaxWalkDistanceMeters = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FString FailureReason;
};

/** Complete deterministic grid, graph, doorway, corridor, and prop layout output. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyMapGenLayout
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 GridWidthCells = 22;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 GridHeightCells = 14;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	float CellSizeCm = 200.0f;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<EScrubbyMapCellType> Cells;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<int32> CellRoomIndex;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<int32> CellCorridorSegmentIndex;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<EScrubbyCorridorCellKind> CellCorridorKind;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<FScrubbyPlacedRoom> PlacedRooms;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<FScrubbyGraphEdge> DelaunayEdges;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<FScrubbyGraphEdge> SelectedGraphEdges;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<FScrubbyDoorwayPlacement> Doorways;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<FScrubbyCorridorSegment> CorridorSegments;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<FScrubbyCorridorPropInstance> CorridorProps;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TArray<FScrubbyCorridorWindowPlacement> CorridorWindows;

	/** Local offset (cm) of the Start Room's MainEntrance threshold; subtracted so the entrance aligns to Generator (0,0,0). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FVector MainEntranceLocalAnchor = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FScrubbyMapGenValidationReport ValidationReport;

	bool IsValidCoord(const FIntPoint& Coord) const
	{
		return Coord.X >= 0 && Coord.X < GridWidthCells && Coord.Y >= 0 && Coord.Y < GridHeightCells;
	}

	int32 ToIndex(const FIntPoint& Coord) const
	{
		return Coord.Y * GridWidthCells + Coord.X;
	}
};

/** Compact server-replicated state synchronizing Theme, Seed, Difficulty, and Client Readiness across all machines. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyReplicatedMapSeedState
{
	GENERATED_BODY()

	/** Soft object path of the UScrubbyMapThemeDataAsset used for this match (empty = Abandoned Theatre fallback). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FSoftObjectPath ThemeAssetPath;

	/** Original seed requested by Lobby/GameMode before any validation retries. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 RequestedSeed = 0;

	/** Final validated seed actually built by both Server and all Clients. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 ResolvedSeed = 0;

	/** Mission difficulty passed into theme modifiers. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	EScrubbyMissionDifficulty Difficulty = EScrubbyMissionDifficulty::Normal;

	/** Increments every time ServerGenerateMap runs so even identical-seed rebuilds trigger OnRep_MapSeedState. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 GenerationNonce = 0;

	/** True once the server has validated and published a map layout. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bIsGenerated = false;

	/** True once all connected clients have finished building (or safety timeout elapsed), unlocking the Bus door. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bAllClientsReady = false;
};

/** Tier pool used by the R.E.P.O.-style Ghost Spawn Director for difficulty-scaled roster rolls. */
UENUM(BlueprintType)
enum class EScrubbyGhostTier : uint8
{
	Tier1 UMETA(DisplayName = "Tier 1 (Common / Early Pressure)"),
	Tier2 UMETA(DisplayName = "Tier 2 (Mid Threat)"),
	Tier3 UMETA(DisplayName = "Tier 3 (Apex / High Threat)")
};

/** Runtime state of a single active/cooling ghost slot managed by UScrubbyGhostSpawnDirectorComponent. */
UENUM(BlueprintType)
enum class EScrubbyGhostSlotState : uint8
{
	PendingInitialSpawn UMETA(DisplayName = "Pending Initial Spawn"),
	IdleGrace           UMETA(DisplayName = "Idle Grace"),
	ActiveGrace         UMETA(DisplayName = "Active Grace"),
	DespawnCountdown    UMETA(DisplayName = "Despawn Countdown"),
	RespawnCooldown     UMETA(DisplayName = "Respawn Cooldown")
};

/** Ghost candidate entry placed in a Theme's equal-weight Tier pool. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyGhostPoolEntry
{
	GENERATED_BODY()

	/** Blueprint ghost actor class (subclass of AScrubbyGhostCharacter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector")
	TSoftClassPtr<AActor> GhostClass;

	/** Difficulty tier bucket used when rolling the match roster. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector")
	EScrubbyGhostTier Tier = EScrubbyGhostTier::Tier1;

	/** If true, initial spawn AND safe relocation respawns pin this ghost to Puppet Storage (bIsPuppetSpawnRoom / RoomId "PuppetStorage"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector")
	bool bPreferPuppetSpawnRoom = false;

	/** Optional room role tag (e.g., "Room.GhostSpawn.Puppet") for initial spawn override when set. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector")
	FName PreferredRoomRoleTag = NAME_None;

	/** Maximum copies of this ghost class allowed in the same match (1 = unique ghost, 0 = unlimited). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "03 - Ghosts", meta = (ClampMin = "0", ClampMax = "12"))
	int32 MaxInstancesPerMatch = 1;
};

/** Swarm pack substitution definition replacing a single Tier 3 slot with multiple lighter enemies (e.g., 10 Gnomes, 6 Bangers). */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyGhostSwarmPack
{
	GENERATED_BODY()

	/** Identifier for debugging / logs (e.g., "PuppetSwarm", "BangerPack"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector")
	FName PackId = TEXT("SwarmPack");

	/** Ghost actor class spawned for every member of this pack. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector")
	TSoftClassPtr<AActor> SwarmMemberClass;

	/** Number of ghosts spawned when this pack substitutes a Tier 3 slot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector", meta = (ClampMin = "2", ClampMax = "20"))
	int32 Count = 3;
};

/** Per-difficulty roster slot counts & initial idle grace window (adapted from R.E.P.O. level scaling). */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyGhostDifficultyRoster
{
	GENERATED_BODY()

	/** Number of Tier 1 slots rolled at level start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector", meta = (ClampMin = "0", ClampMax = "12"))
	int32 Tier1Count = 1;

	/** Number of Tier 2 slots rolled at level start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector", meta = (ClampMin = "0", ClampMax = "12"))
	int32 Tier2Count = 1;

	/** Number of Tier 3 slots rolled at level start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector", meta = (ClampMin = "0", ClampMax = "12"))
	int32 Tier3Count = 1;

	/** Minimum initial dormant idle grace duration (seconds, 0 = wake immediately). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector", meta = (ClampMin = "0.0", ClampMax = "300.0"))
	float IdleGraceMinSeconds = 30.0f;

	/** Maximum initial dormant idle grace duration (seconds, 0 = wake immediately). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|GhostDirector", meta = (ClampMin = "0.0", ClampMax = "300.0"))
	float IdleGraceMaxSeconds = 45.0f;
};

/** Complete R.E.P.O.-style Ghost Spawn & Relocation Director tuning per Map Theme DataAsset. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyGhostDirectorConfig
{
	GENERATED_BODY()

	/** Equal-weight ghost pools across Tier 1 / Tier 2 / Tier 3. Drag BP_Ghost_* assets here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "03 - Ghosts", meta = (TitleProperty = "{Tier} - {GhostClass}"))
	TArray<FScrubbyGhostPoolEntry> TierGhostPool;

	/** Roster slot counts & initial idle grace windows keyed by Easy / Normal / Hard difficulty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "03 - Ghosts")
	TMap<EScrubbyMissionDifficulty, FScrubbyGhostDifficultyRoster> DifficultyRosters;

	/** Chance [0..1] for each rolled Tier 3 slot to swap for a random Tier3SwarmPacks entry (~4.66% in R.E.P.O.). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "03 - Ghosts", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Tier3SwarmSubstitutionChance = 0.0466f;

	/** Optional swarm packs eligible to substitute a Tier 3 slot (e.g., 10 Mini-Ghosts or 3 Animals). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "03 - Ghosts", meta = (TitleProperty = "{PackId} (x{Count})"))
	TArray<FScrubbyGhostSwarmPack> Tier3SwarmPacks;

	/** Minimum seconds after round start / Bus unlock before rolled ghosts spawn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "0.0", ClampMax = "30.0"))
	float InitialSpawnDelayMinSeconds = 2.0f;

	/** Maximum seconds after round start / Bus unlock before rolled ghosts spawn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "0.0", ClampMax = "30.0"))
	float InitialSpawnDelayMaxSeconds = 5.0f;

	/** Proximity radius (cm): breaks Idle Grace early AND pauses off-screen despawn while any alive player is within this range (2000 cm = 20 m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "300.0", ClampMax = "10000.0"))
	float ProximityRangeCm = 2000.0f;

	/** Minimum seconds each ghost stays active before entering its off-screen despawn countdown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "10.0", ClampMax = "600.0"))
	float ActiveGraceMinSeconds = 120.0f;

	/** Maximum seconds each ghost stays active before entering its off-screen despawn countdown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "10.0", ClampMax = "600.0"))
	float ActiveGraceMaxSeconds = 180.0f;

	/** Minimum off-screen countdown seconds after Active Grace expires (pauses whenever any player is within ProximityRangeCm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "5.0", ClampMax = "120.0"))
	float DespawnCountdownMinSeconds = 20.0f;

	/** Maximum off-screen countdown seconds after Active Grace expires (pauses whenever any player is within ProximityRangeCm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "5.0", ClampMax = "120.0"))
	float DespawnCountdownMaxSeconds = 40.0f;

	/** Early-game minimum respawn cooldown (seconds) after an off-screen despawn, before match-time decay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "1.0", ClampMax = "600.0"))
	float BaseRespawnCooldownMinSeconds = 90.0f;

	/** Early-game maximum respawn cooldown (seconds) after an off-screen despawn, before match-time decay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "1.0", ClampMax = "600.0"))
	float BaseRespawnCooldownMaxSeconds = 150.0f;

	/** Floor respawn cooldown (seconds) once RespawnDecayFullDurationSeconds has elapsed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "0.5", ClampMax = "60.0"))
	float MinDecayedRespawnCooldownSeconds = 2.0f;

	/** Match duration (seconds) over which base respawn cooldown decays linearly down to MinDecayedRespawnCooldownSeconds (1200s = 20 min). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "60.0", ClampMax = "3600.0"))
	float RespawnDecayFullDurationSeconds = 1200.0f;

	/** Respawn cooldown multiplier applied when a ghost is defeated/killed instead of off-screen relocated (3.0x in R.E.P.O.). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "1.0", ClampMax = "10.0"))
	float KillRespawnCooldownMultiplier = 3.0f;

	/** Seconds subtracted from active RespawnCooldown timers each time a noisy object/tool triggers a sound event. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float NoiseRespawnReductionSeconds = 8.0f;

	/** Minimum seconds between consecutive noise cooldown reductions (prevents rapid footsteps from draining timers instantly). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "0.1", ClampMax = "15.0"))
	float NoiseReductionCooldownSeconds = 1.5f;

	/** Respawn cooldown cap (seconds) once ReadyToExtract begins (1s escalation). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "0.2", ClampMax = "15.0"))
	float ExtractionRespawnSeconds = 1.0f;

	/** Interval (seconds) between silent player-location pings sent to active ghosts during ReadyToExtract. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "03 - Ghosts", meta = (ClampMin = "1.0", ClampMax = "30.0"))
	float ExtractionPingIntervalSeconds = 6.0f;
};
