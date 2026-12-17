// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/MapGen/ScrubbyMapGenTypes.h"

class UScrubbyMapThemeDataAsset;

/**
 * Pure algorithmic parameter bundle decoupled from UObject/UDataAsset so the solver
 * can run deterministically in headless tests, Editor previews, Server, and Clients.
 */
struct SCRUBBYBOOGAME_API FScrubbyMapGenSolverParams
{
	int32 GridWidthCells = 38;
	int32 GridHeightCells = 26;
	float CellSizeCm = 200.0f;

	int32 MinRoomSpacingCells = 3;
	int32 MinFixedRoomSpacingCells = 4;
	int32 OuterRoomPlacementMarginCells = 1;

	bool bForceHubLoopEdge = true;
	bool bCarveHubBackstageCircuit = true;
	float ExtraLoopEdgeChance = 0.125f;
	float EmptyCellCarveCost = 3.0f;
	float ExistingCorridorCost = 1.0f;
	float CorridorTurnPenalty = 0.6f;
	float CorridorClump2x2Penalty = 2.5f;
	int32 MaxRoomPlacementAttempts = 200;
	int32 MaxSeedRetries = 64;

	bool bGenerateCorridorWindows = true;
	int32 MinWindowSpacingCells = 3;

	float MinClearWalkwayWidthCm = 120.0f;
	float CorridorPropChanceMultiplier = 1.0f;
	int32 OptionalRoomCount = 0;

	FScrubbyMapGenValidationRules ValidationRules;
	TArray<FScrubbyMapRoomDefinition> FixedRooms;
	TArray<FScrubbyMapRoomDefinition> RequiredRandomRooms;
	TArray<FScrubbyMapRoomDefinition> OptionalRoomPool;
	TArray<FScrubbyCorridorPropRule> CorridorPropRules;

	/** Builds solver parameters from a Theme DataAsset + Difficulty, falling back to Theatre defaults if null. */
	static FScrubbyMapGenSolverParams FromTheme(
		const UScrubbyMapThemeDataAsset* Theme,
		EScrubbyMissionDifficulty Difficulty = EScrubbyMissionDifficulty::Normal);

	/** Returns the built-in GDD v1.4 Abandoned Theatre parameters (used when no Theme DataAsset is assigned). */
	static FScrubbyMapGenSolverParams MakeAbandonedTheatreDefaultParams();
};

/**
 * Stateless, deterministic procedural dungeon generator implementing the GDD v1.4 vazgriz pipeline:
 * 1. Fixed landmark placement
 * 2. Non-overlapping random/optional room placement (with opt-in 90-degree rotation & spacing)
 * 3. Double-precision Bowyer-Watson Delaunay triangulation
 * 4. Prim's MST + forced Hub escape loop + extra loop edges
 * 5. Door-slot-constrained Grid A* corridor carving (with corridor reuse, turn & 2x2 clump penalties)
 * 6. Topology classification, corridor naming (09-A...), realized-grid validation & prop placement.
 */
class SCRUBBYBOOGAME_API FScrubbyMapGenAlgorithm
{
public:
	/** Runs up to Params.MaxSeedRetries starting from RequestedSeed until a layout passes all validation rules. */
	static bool GenerateValidatedLayout(
		const FScrubbyMapGenSolverParams& Params,
		int32 RequestedSeed,
		FScrubbyMapGenLayout& OutLayout);

	/** Executes a single deterministic generation attempt for an exact seed (used identically by Server & Clients). */
	static bool GenerateSingleAttempt(
		const FScrubbyMapGenSolverParams& Params,
		int32 Seed,
		FScrubbyMapGenLayout& OutLayout);

	/** Computes Bowyer-Watson 2D Delaunay triangulation edges over a list of 2D room centers. */
	static void ComputeDelaunayTriangulation(
		const TArray<FVector2D>& Points,
		TArray<FScrubbyGraphEdge>& OutEdges);

	/** Computes Prim's MST + forced Hub loop + extra loop edges over Delaunay edges. */
	static void ComputeMSTAndLoops(
		int32 NumRooms,
		const TArray<FScrubbyPlacedRoom>& PlacedRooms,
		const TArray<FScrubbyGraphEdge>& DelaunayEdges,
		const TArray<FScrubbyGraphEdge>& InternalStructuralEdges,
		const FScrubbyMapGenSolverParams& Params,
		FRandomStream& Stream,
		TArray<FScrubbyGraphEdge>& OutSelectedEdges);

	/** Evaluates all GDD validation rules on the realized grid and populates OutReport. */
	static void ValidateLayout(
		const FScrubbyMapGenSolverParams& Params,
		FScrubbyMapGenLayout& InOutLayout);

	/** Helper converting cardinal direction to grid step delta (North=(0,+1), East=(+1,0), South=(0,-1), West=(-1,0)). */
	static FIntPoint DirToDelta(EScrubbyCardinalDir Dir);

	/** Returns the opposite cardinal direction. */
	static EScrubbyCardinalDir OppositeDir(EScrubbyCardinalDir Dir);

	/** Rotates a cardinal direction clockwise by Steps90 * 90 degrees. */
	static EScrubbyCardinalDir RotateDirCW(EScrubbyCardinalDir Dir, int32 Steps90);

	/** Converts a cardinal direction to local yaw in degrees (North=0, East=90, South=180, West=270). */
	static float DirToYawDegrees(EScrubbyCardinalDir Dir);

	/** Converts a grid cell coordinate to local center position (cm), before Bus anchor subtraction. */
	static FVector GridCellToLocalCenter(const FIntPoint& Cell, float CellSizeCm, float ElevationCm = 0.0f);

	/** Converts a local position (cm, unshifted by Bus anchor) back to grid cell coordinates. */
	static FIntPoint LocalPositionToGridCell(const FVector& LocalPos, float CellSizeCm);

	/** Returns true when Cell is inside a valid placed room and outputs its RoomIndex. */
	static bool GetRoomIndexAtCell(const FScrubbyMapGenLayout& Layout, const FIntPoint& Cell, int32& OutRoomIndex);

	/** Generates human-readable corridor name (09-A .. 09-Z, 09-AA ...). */
	static FString MakeCorridorSegmentName(int32 SortedIndex);
};
