// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/MapGen/ScrubbyMapGenAlgorithm.h"

#include "Algo/Sort.h"
#include "Containers/Queue.h"
#include "Systems/MapGen/ScrubbyMapThemeDataAsset.h"
#include "Systems/MapGen/ScrubbyRoomPrefabBase.h"

namespace ScrubbyMapGenInternal
{
	struct FDoorApproachCandidate
	{
		FIntPoint RoomCell = FIntPoint::ZeroValue;
		FIntPoint OutsideCell = FIntPoint::ZeroValue;
		EScrubbyCardinalDir Direction = EScrubbyCardinalDir::North;
		bool bIsMainEntrance = false;
	};

	struct FRoomInstanceSpec
	{
		FScrubbyMapRoomDefinition Def;
		int32 RotationSteps90 = 0;
	};

	struct FAStarState
	{
		FIntPoint Cell = FIntPoint::ZeroValue;
		int32 LastDirIndex = 4; // 0..3 = cardinal, 4 = start
		float GCost = 0.0f;
		float FCost = 0.0f;
	};

	static bool IsCellInBounds(const FIntPoint& Cell, int32 Width, int32 Height)
	{
		return Cell.X >= 0 && Cell.X < Width && Cell.Y >= 0 && Cell.Y < Height;
	}

	static FScrubbyMapRoomDefinition RotateDefinitionCW(const FScrubbyMapRoomDefinition& SourceDef, int32 Steps90)
	{
		const int32 CleanSteps = ((Steps90 % 4) + 4) % 4;
		if (CleanSteps == 0)
		{
			return SourceDef;
		}

		FScrubbyMapRoomDefinition Result = SourceDef;
		FIntPoint CurSize = SourceDef.SizeCells;

		for (int32 Step = 0; Step < CleanSteps; ++Step)
		{
			const int32 W = CurSize.X;
			const int32 H = CurSize.Y;

			for (FScrubbyDoorSlotSpec& Slot : Result.DoorSlots)
			{
				const EScrubbyCardinalDir OldSide = Slot.Side;
				Slot.Side = FScrubbyMapGenAlgorithm::RotateDirCW(OldSide, 1);

				if (!Slot.bAllowAnyCellOnSide && Slot.OffsetAlongSide >= 0)
				{
					// Under 90-deg CW rotation (x', y') = (y, W - 1 - x):
					// North/South offsets (along X) invert onto East/West (along Y': W - 1 - offset).
					// East/West offsets (along Y) map straight onto South/North (along X': offset).
					if (OldSide == EScrubbyCardinalDir::North || OldSide == EScrubbyCardinalDir::South)
					{
						Slot.OffsetAlongSide = FMath::Clamp(W - 1 - Slot.OffsetAlongSide, 0, FMath::Max(0, W - 1));
					}
					else
					{
						Slot.OffsetAlongSide = FMath::Clamp(Slot.OffsetAlongSide, 0, FMath::Max(0, H - 1));
					}
				}
			}

			CurSize = FIntPoint(H, W);
		}

		Result.SizeCells = CurSize;
		return Result;
	}

	static TArray<FDoorApproachCandidate> BuildDoorApproachesForRoom(
		const FScrubbyMapRoomDefinition& RoomDef,
		const FIntPoint& Origin,
		int32 Width,
		int32 Height,
		bool bIncludeInternalSlots,
		bool bIncludeMainEntrance)
	{
		TArray<FDoorApproachCandidate> OutCandidates;

		auto AddSlotCell = [&](const FIntPoint& RoomCell, EScrubbyCardinalDir Side, bool bIsMainEntrance)
		{
			const FIntPoint OutsideCell = RoomCell + FScrubbyMapGenAlgorithm::DirToDelta(Side);
			if (!IsCellInBounds(OutsideCell, Width, Height))
			{
				return;
			}

			for (const FDoorApproachCandidate& Existing : OutCandidates)
			{
				if (Existing.RoomCell == RoomCell && Existing.Direction == Side)
				{
					return;
				}
			}

			FDoorApproachCandidate Candidate;
			Candidate.RoomCell = RoomCell;
			Candidate.OutsideCell = OutsideCell;
			Candidate.Direction = Side;
			Candidate.bIsMainEntrance = bIsMainEntrance;
			OutCandidates.Add(Candidate);
		};

		const int32 W = RoomDef.SizeCells.X;
		const int32 H = RoomDef.SizeCells.Y;

		for (const FScrubbyDoorSlotSpec& Slot : RoomDef.DoorSlots)
		{
			if (Slot.bIsInternalPassage && !bIncludeInternalSlots)
			{
				continue;
			}
			if (Slot.bIsMainEntrance && !bIncludeMainEntrance)
			{
				continue;
			}

			const int32 SideLength = (Slot.Side == EScrubbyCardinalDir::North || Slot.Side == EScrubbyCardinalDir::South) ? W : H;
			if (SideLength <= 0)
			{
				continue;
			}

			auto MakeRoomCellForOffset = [&](int32 Offset) -> FIntPoint
			{
				switch (Slot.Side)
				{
				case EScrubbyCardinalDir::North:
					return FIntPoint(Origin.X + Offset, Origin.Y + H - 1);
				case EScrubbyCardinalDir::South:
					return FIntPoint(Origin.X + Offset, Origin.Y);
				case EScrubbyCardinalDir::East:
					return FIntPoint(Origin.X + W - 1, Origin.Y + Offset);
				case EScrubbyCardinalDir::West:
				default:
					return FIntPoint(Origin.X, Origin.Y + Offset);
				}
			};

			if (Slot.bAllowAnyCellOnSide)
			{
				for (int32 Offset = 0; Offset < SideLength; ++Offset)
				{
					AddSlotCell(MakeRoomCellForOffset(Offset), Slot.Side, Slot.bIsMainEntrance);
				}
			}
			else
			{
				const int32 Offset = (Slot.OffsetAlongSide >= 0)
					? FMath::Clamp(Slot.OffsetAlongSide, 0, SideLength - 1)
					: (SideLength / 2);
				AddSlotCell(MakeRoomCellForOffset(Offset), Slot.Side, Slot.bIsMainEntrance);
			}
		}

		return OutCandidates;
	}

	static int32 ComputeRectGapCells(
		const FIntPoint& OriginA,
		const FIntPoint& SizeA,
		const FIntPoint& OriginB,
		const FIntPoint& SizeB)
	{
		const int32 GapX = FMath::Max(OriginA.X - (OriginB.X + SizeB.X), OriginB.X - (OriginA.X + SizeA.X));
		const int32 GapY = FMath::Max(OriginA.Y - (OriginB.Y + SizeB.Y), OriginB.Y - (OriginA.Y + SizeA.Y));
		return FMath::Max(GapX, GapY);
	}

	static bool DoesRoomFitAt(
		const FScrubbyMapGenLayout& Layout,
		const FScrubbyMapRoomDefinition& RoomDef,
		const FIntPoint& Origin,
		const FScrubbyMapGenSolverParams& Params,
		const TArray<FScrubbyPlacedRoom>& PlacedRooms,
		bool bRequireAllDoorSlotsClear)
	{
		if (Origin.X < Params.OuterRoomPlacementMarginCells
			|| Origin.Y < 0
			|| (Origin.X + RoomDef.SizeCells.X) > (Layout.GridWidthCells - Params.OuterRoomPlacementMarginCells)
			|| (Origin.Y + RoomDef.SizeCells.Y) > (Layout.GridHeightCells - Params.OuterRoomPlacementMarginCells))
		{
			return false;
		}

		for (const FScrubbyPlacedRoom& Existing : PlacedRooms)
		{
			const int32 RequiredGap = (Existing.bIsFixedRoom || RoomDef.bIsFixedRoom)
				? Params.MinFixedRoomSpacingCells
				: Params.MinRoomSpacingCells;

			const int32 Gap = ComputeRectGapCells(Origin, RoomDef.SizeCells, Existing.GridOrigin, Existing.SizeCells);
			if (Gap < RequiredGap)
			{
				return false;
			}
		}

		// Verify door slots open onto non-room cells inside the grid.
		const TArray<FDoorApproachCandidate> Approaches = BuildDoorApproachesForRoom(
			RoomDef,
			Origin,
			Layout.GridWidthCells,
			Layout.GridHeightCells,
			false,
			false);

		if (Approaches.IsEmpty())
		{
			return false;
		}

		int32 ClearSlots = 0;
		for (const FDoorApproachCandidate& Candidate : Approaches)
		{
			if (!Layout.IsValidCoord(Candidate.OutsideCell))
			{
				continue;
			}
			const EScrubbyMapCellType OutsideType = Layout.Cells[Layout.ToIndex(Candidate.OutsideCell)];
			if (OutsideType != EScrubbyMapCellType::FixedRoom && OutsideType != EScrubbyMapCellType::RandomRoom)
			{
				++ClearSlots;
			}
		}

		if (bRequireAllDoorSlotsClear)
		{
			return ClearSlots == Approaches.Num();
		}

		return ClearSlots > 0;
	}

	static void StampRoomIntoLayout(
		FScrubbyMapGenLayout& Layout,
		const FScrubbyMapRoomDefinition& RoomDef,
		const FIntPoint& Origin,
		int32 RotationSteps90)
	{
		const int32 RoomIndex = Layout.PlacedRooms.Num();

		FScrubbyPlacedRoom Placed;
		Placed.RoomIndex = RoomIndex;
		Placed.RoomId = RoomDef.RoomId;
		Placed.RoomCode = RoomDef.RoomCode;
		Placed.DisplayName = RoomDef.DisplayName;
		Placed.RoleTags = RoomDef.RoleTags;
		Placed.GridOrigin = Origin;
		Placed.SizeCells = RoomDef.SizeCells;
		Placed.RotationSteps90 = RotationSteps90;
		Placed.ElevationCm = RoomDef.ElevationCm;
		Placed.bIsFixedRoom = RoomDef.bIsFixedRoom;
		Placed.bIsStartRoom = RoomDef.bIsStartRoom;
		Placed.bIsHubRoom = RoomDef.bIsHubRoom;
		Placed.bIsPuppetSpawnRoom = RoomDef.bIsPuppetSpawnRoom;
		Placed.CenterGrid = FVector2D(
			static_cast<double>(Origin.X) + static_cast<double>(RoomDef.SizeCells.X) * 0.5,
			static_cast<double>(Origin.Y) + static_cast<double>(RoomDef.SizeCells.Y) * 0.5);
		Placed.RoomPrefabClass = RoomDef.RoomPrefabClass;
		Placed.FloorMaterialOverride = RoomDef.FloorMaterialOverride;
		Placed.WallMaterialOverride = RoomDef.WallMaterialOverride;
		Placed.CeilingMaterialOverride = RoomDef.CeilingMaterialOverride;
		Placed.bSkipGreyboxShell = RoomDef.bSkipGreyboxShell;

		Layout.PlacedRooms.Add(Placed);

		const EScrubbyMapCellType CellType = RoomDef.bIsFixedRoom
			? EScrubbyMapCellType::FixedRoom
			: EScrubbyMapCellType::RandomRoom;

		for (int32 DY = 0; DY < RoomDef.SizeCells.Y; ++DY)
		{
			for (int32 DX = 0; DX < RoomDef.SizeCells.X; ++DX)
			{
				const FIntPoint Cell(Origin.X + DX, Origin.Y + DY);
				if (Layout.IsValidCoord(Cell))
				{
					const int32 Idx = Layout.ToIndex(Cell);
					Layout.Cells[Idx] = CellType;
					Layout.CellRoomIndex[Idx] = RoomIndex;
				}
			}
		}
	}

	static void AddDoorwayUnique(FScrubbyMapGenLayout& Layout, const FScrubbyDoorwayPlacement& NewDoorway)
	{
		for (const FScrubbyDoorwayPlacement& Existing : Layout.Doorways)
		{
			if (Existing.RoomIndex == NewDoorway.RoomIndex
				&& Existing.RoomCell == NewDoorway.RoomCell
				&& Existing.DirectionFromRoom == NewDoorway.DirectionFromRoom)
			{
				return;
			}
		}
		Layout.Doorways.Add(NewDoorway);
	}

	static bool WouldComplete2x2CorridorClump(const FScrubbyMapGenLayout& Layout, const FIntPoint& Cell)
	{
		auto IsCorridorOrTarget = [&](const FIntPoint& P) -> bool
		{
			if (P == Cell)
			{
				return true;
			}
			return Layout.IsValidCoord(P) && Layout.Cells[Layout.ToIndex(P)] == EScrubbyMapCellType::Corridor;
		};

		static const FIntPoint QuadOffsets[4] = {
			FIntPoint(0, 0),
			FIntPoint(-1, 0),
			FIntPoint(0, -1),
			FIntPoint(-1, -1)
		};

		for (const FIntPoint& QOff : QuadOffsets)
		{
			const FIntPoint Base = Cell + QOff;
			if (IsCorridorOrTarget(Base)
				&& IsCorridorOrTarget(Base + FIntPoint(1, 0))
				&& IsCorridorOrTarget(Base + FIntPoint(0, 1))
				&& IsCorridorOrTarget(Base + FIntPoint(1, 1)))
			{
				return true;
			}
		}
		return false;
	}

	static bool FindCorridorPathAStar(
		const FScrubbyMapGenLayout& Layout,
		const FIntPoint& Start,
		const FIntPoint& Goal,
		const FScrubbyMapGenSolverParams& Params,
		TArray<FIntPoint>& OutPath)
	{
		OutPath.Reset();
		if (!Layout.IsValidCoord(Start) || !Layout.IsValidCoord(Goal))
		{
			return false;
		}

		auto IsWalkableCell = [&Layout](const FIntPoint& P) -> bool
		{
			if (!Layout.IsValidCoord(P))
			{
				return false;
			}
			const EScrubbyMapCellType Type = Layout.Cells[Layout.ToIndex(P)];
			return Type == EScrubbyMapCellType::Empty || Type == EScrubbyMapCellType::Corridor;
		};

		if (!IsWalkableCell(Start) || !IsWalkableCell(Goal))
		{
			return false;
		}

		if (Start == Goal)
		{
			OutPath.Add(Start);
			return true;
		}

		const int32 NumGridCells = Layout.GridWidthCells * Layout.GridHeightCells;
		const int32 NumStates = NumGridCells * 5; // 4 incoming directions + 1 start state

		TArray<float> BestGCost;
		BestGCost.Init(FLT_MAX, NumStates);
		TArray<int32> ParentState;
		ParentState.Init(INDEX_NONE, NumStates);
		TArray<uint8> Closed;
		Closed.Init(0, NumStates);

		auto MakeStateIndex = [W = Layout.GridWidthCells](const FIntPoint& P, int32 DirIdx) -> int32
		{
			return ((P.Y * W) + P.X) * 5 + DirIdx;
		};

		auto Heuristic = [&](const FIntPoint& P) -> float
		{
			const int32 Manhattan = FMath::Abs(P.X - Goal.X) + FMath::Abs(P.Y - Goal.Y);
			return static_cast<float>(Manhattan) * Params.ExistingCorridorCost;
		};

		TArray<FAStarState> OpenHeap;
		auto HeapPred = [](const FAStarState& A, const FAStarState& B)
		{
			return A.FCost < B.FCost;
		};

		const int32 StartStateIdx = MakeStateIndex(Start, 4);
		BestGCost[StartStateIdx] = 0.0f;

		FAStarState Initial;
		Initial.Cell = Start;
		Initial.LastDirIndex = 4;
		Initial.GCost = 0.0f;
		Initial.FCost = Heuristic(Start);
		OpenHeap.HeapPush(Initial, HeapPred);

		static const EScrubbyCardinalDir Dirs[4] = {
			EScrubbyCardinalDir::North,
			EScrubbyCardinalDir::East,
			EScrubbyCardinalDir::South,
			EScrubbyCardinalDir::West
		};

		int32 GoalStateIdx = INDEX_NONE;

		while (OpenHeap.Num() > 0)
		{
			FAStarState Current;
			OpenHeap.HeapPop(Current, HeapPred, EAllowShrinking::No);

			const int32 CurStateIdx = MakeStateIndex(Current.Cell, Current.LastDirIndex);
			if (Closed[CurStateIdx])
			{
				continue;
			}
			Closed[CurStateIdx] = 1;

			if (Current.Cell == Goal)
			{
				GoalStateIdx = CurStateIdx;
				break;
			}

			for (int32 DirIdx = 0; DirIdx < 4; ++DirIdx)
			{
				const FIntPoint NextCell = Current.Cell + FScrubbyMapGenAlgorithm::DirToDelta(Dirs[DirIdx]);
				if (!IsWalkableCell(NextCell))
				{
					continue;
				}

				const int32 NextStateIdx = MakeStateIndex(NextCell, DirIdx);
				if (Closed[NextStateIdx])
				{
					continue;
				}

				const bool bIsExistingCorridor = (Layout.Cells[Layout.ToIndex(NextCell)] == EScrubbyMapCellType::Corridor);
				float StepCost = bIsExistingCorridor ? Params.ExistingCorridorCost : Params.EmptyCellCarveCost;

				if (Current.LastDirIndex < 4 && Current.LastDirIndex != DirIdx)
				{
					StepCost += Params.CorridorTurnPenalty;
				}

				if (!bIsExistingCorridor && Params.CorridorClump2x2Penalty > 0.0f && WouldComplete2x2CorridorClump(Layout, NextCell))
				{
					StepCost += Params.CorridorClump2x2Penalty;
				}

				const float TentativeG = Current.GCost + StepCost;
				if (TentativeG < BestGCost[NextStateIdx])
				{
					BestGCost[NextStateIdx] = TentativeG;
					ParentState[NextStateIdx] = CurStateIdx;

					FAStarState NextState;
					NextState.Cell = NextCell;
					NextState.LastDirIndex = DirIdx;
					NextState.GCost = TentativeG;
					NextState.FCost = TentativeG + Heuristic(NextCell);
					OpenHeap.HeapPush(NextState, HeapPred);
				}
			}
		}

		if (GoalStateIdx == INDEX_NONE)
		{
			return false;
		}

		int32 TraceIdx = GoalStateIdx;
		while (TraceIdx != INDEX_NONE)
		{
			const int32 CellLinear = TraceIdx / 5;
			const int32 X = CellLinear % Layout.GridWidthCells;
			const int32 Y = CellLinear / Layout.GridWidthCells;
			OutPath.Add(FIntPoint(X, Y));
			TraceIdx = ParentState[TraceIdx];
		}

		Algo::Reverse(OutPath);
		return OutPath.Num() > 0;
	}

	static void ClassifyAndSegmentCorridors(FScrubbyMapGenLayout& Layout, float CellSizeCm)
	{
		Layout.CorridorSegments.Reset();
		const int32 NumCells = Layout.GridWidthCells * Layout.GridHeightCells;
		Layout.CellCorridorSegmentIndex.Init(INDEX_NONE, NumCells);
		Layout.CellCorridorKind.Init(EScrubbyCorridorCellKind::Normal, NumCells);

		TSet<FIntPoint> DoorwayOutsideCells;
		for (const FScrubbyDoorwayPlacement& Door : Layout.Doorways)
		{
			if (!Door.bIsInternalPassage && !Door.bIsMainEntrance && Layout.IsValidCoord(Door.OutsideCell))
			{
				DoorwayOutsideCells.Add(Door.OutsideCell);
			}
		}

		static const EScrubbyCardinalDir Dirs[4] = {
			EScrubbyCardinalDir::North,
			EScrubbyCardinalDir::East,
			EScrubbyCardinalDir::South,
			EScrubbyCardinalDir::West
		};

		// 1. Topology classification
		for (int32 Y = 0; Y < Layout.GridHeightCells; ++Y)
		{
			for (int32 X = 0; X < Layout.GridWidthCells; ++X)
			{
				const FIntPoint Cell(X, Y);
				const int32 Idx = Layout.ToIndex(Cell);
				if (Layout.Cells[Idx] != EScrubbyMapCellType::Corridor)
				{
					continue;
				}

				bool HasNeighbor[4] = { false, false, false, false };
				int32 CorridorNeighborCount = 0;
				for (int32 d = 0; d < 4; ++d)
				{
					const FIntPoint N = Cell + FScrubbyMapGenAlgorithm::DirToDelta(Dirs[d]);
					if (Layout.IsValidCoord(N) && Layout.Cells[Layout.ToIndex(N)] == EScrubbyMapCellType::Corridor)
					{
						HasNeighbor[d] = true;
						++CorridorNeighborCount;
					}
				}

				const bool bServesDoor = DoorwayOutsideCells.Contains(Cell);
				if (CorridorNeighborCount <= 1 && !bServesDoor)
				{
					Layout.CellCorridorKind[Idx] = EScrubbyCorridorCellKind::DeadEnd;
				}
				else if (CorridorNeighborCount >= 3)
				{
					Layout.CellCorridorKind[Idx] = EScrubbyCorridorCellKind::Junction;
				}
				else if (CorridorNeighborCount == 2)
				{
					const bool bIsStraight = (HasNeighbor[0] && HasNeighbor[2]) || (HasNeighbor[1] && HasNeighbor[3]);
					Layout.CellCorridorKind[Idx] = bIsStraight
						? EScrubbyCorridorCellKind::Straight
						: EScrubbyCorridorCellKind::Corner;
				}
				else
				{
					Layout.CellCorridorKind[Idx] = EScrubbyCorridorCellKind::Normal;
				}
			}
		}

		// 2. Segment corridors into named hallways (splitting cleanly at Junctions so 09-A, 09-B are distinct hallways)
		TArray<uint8> Visited;
		Visited.Init(0, NumCells);

		struct FTempSegment
		{
			TArray<FIntPoint> Cells;
			FIntPoint SortAnchor = FIntPoint(INT32_MAX, INT32_MAX);
		};
		TArray<FTempSegment> TempSegments;

		auto CollectSegmentFrom = [&](const FIntPoint& SeedCell, bool bIncludeJunctions)
		{
			FTempSegment Seg;
			TQueue<FIntPoint> Queue;
			Queue.Enqueue(SeedCell);
			Visited[Layout.ToIndex(SeedCell)] = 1;

			while (!Queue.IsEmpty())
			{
				FIntPoint Cur;
				Queue.Dequeue(Cur);
				Seg.Cells.Add(Cur);

				if (Cur.Y < Seg.SortAnchor.Y || (Cur.Y == Seg.SortAnchor.Y && Cur.X < Seg.SortAnchor.X))
				{
					Seg.SortAnchor = Cur;
				}

				for (int32 d = 0; d < 4; ++d)
				{
					const FIntPoint Next = Cur + FScrubbyMapGenAlgorithm::DirToDelta(Dirs[d]);
					if (!Layout.IsValidCoord(Next))
					{
						continue;
					}
					const int32 NIdx = Layout.ToIndex(Next);
					if (Visited[NIdx] || Layout.Cells[NIdx] != EScrubbyMapCellType::Corridor)
					{
						continue;
					}
					if (!bIncludeJunctions && Layout.CellCorridorKind[NIdx] == EScrubbyCorridorCellKind::Junction)
					{
						continue;
					}

					Visited[NIdx] = 1;
					Queue.Enqueue(Next);
				}
			}

			if (Seg.Cells.Num() > 0)
			{
				TempSegments.Add(MoveTemp(Seg));
			}
		};

		// First pass: non-junction chains
		for (int32 Y = 0; Y < Layout.GridHeightCells; ++Y)
		{
			for (int32 X = 0; X < Layout.GridWidthCells; ++X)
			{
				const FIntPoint Cell(X, Y);
				const int32 Idx = Layout.ToIndex(Cell);
				if (!Visited[Idx]
					&& Layout.Cells[Idx] == EScrubbyMapCellType::Corridor
					&& Layout.CellCorridorKind[Idx] != EScrubbyCorridorCellKind::Junction)
				{
					CollectSegmentFrom(Cell, false);
				}
			}
		}

		// Attach each remaining Junction cell to its longest neighboring segment (or start a segment if surrounded by junctions)
		for (int32 Y = 0; Y < Layout.GridHeightCells; ++Y)
		{
			for (int32 X = 0; X < Layout.GridWidthCells; ++X)
			{
				const FIntPoint Cell(X, Y);
				const int32 Idx = Layout.ToIndex(Cell);
				if (Visited[Idx] || Layout.Cells[Idx] != EScrubbyMapCellType::Corridor)
				{
					continue;
				}

				int32 BestSegIdx = INDEX_NONE;
				int32 BestSegSize = -1;
				for (int32 d = 0; d < 4; ++d)
				{
					const FIntPoint N = Cell + FScrubbyMapGenAlgorithm::DirToDelta(Dirs[d]);
					if (!Layout.IsValidCoord(N))
					{
						continue;
					}

					for (int32 s = 0; s < TempSegments.Num(); ++s)
					{
						if (TempSegments[s].Cells.Contains(N) && TempSegments[s].Cells.Num() > BestSegSize)
						{
							BestSegSize = TempSegments[s].Cells.Num();
							BestSegIdx = s;
						}
					}
				}

				if (BestSegIdx != INDEX_NONE)
				{
					Visited[Idx] = 1;
					TempSegments[BestSegIdx].Cells.Add(Cell);
				}
				else
				{
					CollectSegmentFrom(Cell, true);
				}
			}
		}

		// Sort longest first (deterministic tie-break by bottom-left anchor)
		TempSegments.Sort([](const FTempSegment& A, const FTempSegment& B)
		{
			if (A.Cells.Num() != B.Cells.Num())
			{
				return A.Cells.Num() > B.Cells.Num();
			}
			if (A.SortAnchor.Y != B.SortAnchor.Y)
			{
				return A.SortAnchor.Y < B.SortAnchor.Y;
			}
			return A.SortAnchor.X < B.SortAnchor.X;
		});

		const float CellMeters = CellSizeCm / 100.0f;
		for (int32 SegIdx = 0; SegIdx < TempSegments.Num(); ++SegIdx)
		{
			FScrubbyCorridorSegment Seg;
			Seg.CorridorName = FScrubbyMapGenAlgorithm::MakeCorridorSegmentName(SegIdx);
			Seg.Cells = MoveTemp(TempSegments[SegIdx].Cells);
			Seg.LengthCells = Seg.Cells.Num();
			Seg.LengthMeters = static_cast<float>(Seg.LengthCells) * CellMeters;

			for (const FIntPoint& C : Seg.Cells)
			{
				Layout.CellCorridorSegmentIndex[Layout.ToIndex(C)] = SegIdx;
			}
			Layout.CorridorSegments.Add(MoveTemp(Seg));
		}
	}

	static void GenerateCorridorPropPlacements(
		const FScrubbyMapGenSolverParams& Params,
		FRandomStream& Stream,
		FScrubbyMapGenLayout& Layout)
	{
		Layout.CorridorProps.Reset();
		if (Params.CorridorPropRules.IsEmpty())
		{
			return;
		}

		TSet<FIntPoint> DoorwayCells;
		for (const FScrubbyDoorwayPlacement& Door : Layout.Doorways)
		{
			if (!Door.bIsInternalPassage && !Door.bIsMainEntrance && Layout.IsValidCoord(Door.OutsideCell))
			{
				DoorwayCells.Add(Door.OutsideCell);
			}
		}

		static const EScrubbyCardinalDir Dirs[4] = {
			EScrubbyCardinalDir::North,
			EScrubbyCardinalDir::East,
			EScrubbyCardinalDir::South,
			EScrubbyCardinalDir::West
		};

		TSet<FIntPoint> OccupiedPropCells;

		for (int32 RuleIdx = 0; RuleIdx < Params.CorridorPropRules.Num(); ++RuleIdx)
		{
			const FScrubbyCorridorPropRule& Rule = Params.CorridorPropRules[RuleIdx];
			if (Rule.MaxInstances <= 0 || Rule.SpawnChance <= 0.0f)
			{
				continue;
			}

			// Enforce GDD clear walkway rule (>= 120 cm)
			if ((Params.CellSizeCm - Rule.FootprintDepthFromWallCm) < Params.MinClearWalkwayWidthCm - KINDA_SMALL_NUMBER)
			{
				continue;
			}

			struct FPropCandidate
			{
				FIntPoint Cell;
				EScrubbyCardinalDir WallDir;
			};
			TArray<FPropCandidate> Candidates;

			for (int32 Y = 0; Y < Layout.GridHeightCells; ++Y)
			{
				for (int32 X = 0; X < Layout.GridWidthCells; ++X)
				{
					const FIntPoint Cell(X, Y);
					const int32 Idx = Layout.ToIndex(Cell);
					if (Layout.Cells[Idx] != EScrubbyMapCellType::Corridor)
					{
						continue;
					}
					if (OccupiedPropCells.Contains(Cell) || DoorwayCells.Contains(Cell))
					{
						continue;
					}
					if (Layout.CellCorridorKind[Idx] != Rule.TargetCellKind)
					{
						continue;
					}

					// Find wall sides bordering Empty or Room (not Corridor) so the prop sits flush against a wall
					TArray<EScrubbyCardinalDir> WallDirs;
					for (int32 d = 0; d < 4; ++d)
					{
						const FIntPoint N = Cell + FScrubbyMapGenAlgorithm::DirToDelta(Dirs[d]);
						const bool bIsWall = !Layout.IsValidCoord(N)
							|| Layout.Cells[Layout.ToIndex(N)] != EScrubbyMapCellType::Corridor;
						if (bIsWall)
						{
							WallDirs.Add(Dirs[d]);
						}
					}

					if (WallDirs.Num() > 0)
					{
						const EScrubbyCardinalDir ChosenWall = WallDirs[Stream.RandRange(0, WallDirs.Num() - 1)];
						Candidates.Add({ Cell, ChosenWall });
					}
				}
			}

			// Deterministic Fisher-Yates shuffle
			for (int32 i = Candidates.Num() - 1; i > 0; --i)
			{
				const int32 j = Stream.RandRange(0, i);
				Candidates.Swap(i, j);
			}

			const float EffectiveChance = FMath::Clamp(Rule.SpawnChance * Params.CorridorPropChanceMultiplier, 0.0f, 1.0f);
			int32 PlacedCount = 0;

			for (const FPropCandidate& Cand : Candidates)
			{
				if (PlacedCount >= Rule.MaxInstances)
				{
					break;
				}
				if (Stream.FRand() > EffectiveChance)
				{
					continue;
				}

				const EScrubbyCardinalDir InwardDir = FScrubbyMapGenAlgorithm::OppositeDir(Cand.WallDir);
				const FRotator PropRot(0.0f, FScrubbyMapGenAlgorithm::DirToYawDegrees(InwardDir), 0.0f);
				const FVector CellCenter = FScrubbyMapGenAlgorithm::GridCellToLocalCenter(Cand.Cell, Params.CellSizeCm, 0.0f);
				const FIntPoint WallDelta = FScrubbyMapGenAlgorithm::DirToDelta(Cand.WallDir);
				const FVector WallPoint = CellCenter + FVector(WallDelta.Y, WallDelta.X, 0.0f) * (0.5f * Params.CellSizeCm);
				const FVector WorldOffset = PropRot.RotateVector(Rule.LocalOffsetFromWall);

				FScrubbyCorridorPropInstance Instance;
				Instance.PropId = Rule.PropId;
				Instance.Cell = Cand.Cell;
				Instance.AttachedWallDir = Cand.WallDir;
				Instance.CellKind = Rule.TargetCellKind;
				Instance.LocalTransform = FTransform(PropRot, WallPoint + WorldOffset);
				Instance.RuleIndex = RuleIdx;

				Layout.CorridorProps.Add(Instance);
				OccupiedPropCells.Add(Cand.Cell);
				++PlacedCount;
			}
		}
	}

	static void PreCarveHubBackstageCircuit(
		const FScrubbyMapGenSolverParams& Params,
		const TArray<FScrubbyMapRoomDefinition>& PlacedDefinitions,
		FRandomStream& Stream,
		FScrubbyMapGenLayout& Layout)
	{
		if (!Params.bCarveHubBackstageCircuit)
		{
			return;
		}

		int32 HubIndex = INDEX_NONE;
		int32 StartIndex = INDEX_NONE;
		for (int32 i = 0; i < Layout.PlacedRooms.Num(); ++i)
		{
			if (Layout.PlacedRooms[i].bIsHubRoom && HubIndex == INDEX_NONE)
			{
				HubIndex = i;
			}
			if (Layout.PlacedRooms[i].bIsStartRoom && StartIndex == INDEX_NONE)
			{
				StartIndex = i;
			}
		}

		if (HubIndex == INDEX_NONE)
		{
			return;
		}

		const FScrubbyPlacedRoom& Hub = Layout.PlacedRooms[HubIndex];
		int32 CoreMinX = Hub.GridOrigin.X;
		int32 CoreMaxX = Hub.GridOrigin.X + Hub.SizeCells.X - 1;
		int32 CoreMinY = Hub.GridOrigin.Y;
		int32 CoreMaxY = Hub.GridOrigin.Y + Hub.SizeCells.Y - 1;

		// Include any fixed room directly stacked above Hub (e.g., 03 Stage) in the circuit core.
		int32 CoreTopIndex = HubIndex;
		for (int32 i = 0; i < Layout.PlacedRooms.Num(); ++i)
		{
			const FScrubbyPlacedRoom& R = Layout.PlacedRooms[i];
			if (i == HubIndex || !R.bIsFixedRoom || R.bIsStartRoom)
			{
				continue;
			}
			if (R.GridOrigin.Y >= Hub.GridOrigin.Y + Hub.SizeCells.Y - 1
				&& R.GridOrigin.X < CoreMaxX + 1
				&& (R.GridOrigin.X + R.SizeCells.X) > CoreMinX)
			{
				CoreMinX = FMath::Min(CoreMinX, R.GridOrigin.X);
				CoreMaxX = FMath::Max(CoreMaxX, R.GridOrigin.X + R.SizeCells.X - 1);
				if ((R.GridOrigin.Y + R.SizeCells.Y - 1) > CoreMaxY)
				{
					CoreMaxY = R.GridOrigin.Y + R.SizeCells.Y - 1;
					CoreTopIndex = i;
				}
			}
		}

		const int32 LeftX = FMath::Clamp(CoreMinX - Stream.RandRange(2, 3), 1, CoreMinX - 1);
		const int32 RightX = FMath::Clamp(CoreMaxX + Stream.RandRange(2, 3), CoreMaxX + 1, Layout.GridWidthCells - 2);
		const int32 RearY = FMath::Clamp(CoreMaxY + Stream.RandRange(2, 3), CoreMaxY + 1, Layout.GridHeightCells - 2);

		auto TryCarveCell = [&Layout](int32 X, int32 Y)
		{
			const FIntPoint C(X, Y);
			if (!Layout.IsValidCoord(C))
			{
				return;
			}
			const int32 Idx = Layout.ToIndex(C);
			if (Layout.Cells[Idx] == EScrubbyMapCellType::Empty)
			{
				Layout.Cells[Idx] = EScrubbyMapCellType::Corridor;
			}
		};

		// Carve Left, Right, and Rear backstage loop legs
		for (int32 Y = CoreMinY; Y <= RearY; ++Y)
		{
			TryCarveCell(LeftX, Y);
			TryCarveCell(RightX, Y);
		}
		for (int32 X = LeftX; X <= RightX; ++X)
		{
			TryCarveCell(X, RearY);
		}

		auto ConnectRoomSlotRange = [&](int32 RoomIdx, EScrubbyCardinalDir Side, int32 TargetCoord)
		{
			if (!Layout.PlacedRooms.IsValidIndex(RoomIdx) || !PlacedDefinitions.IsValidIndex(RoomIdx))
			{
				return;
			}

			const FScrubbyPlacedRoom& Room = Layout.PlacedRooms[RoomIdx];
			const TArray<FDoorApproachCandidate> Candidates = BuildDoorApproachesForRoom(
				PlacedDefinitions[RoomIdx],
				Room.GridOrigin,
				Layout.GridWidthCells,
				Layout.GridHeightCells,
				false,
				false);

			for (const FDoorApproachCandidate& Cand : Candidates)
			{
				if (Cand.Direction != Side)
				{
					continue;
				}
				const int32 OutIdx = Layout.ToIndex(Cand.OutsideCell);
				if (Layout.Cells[OutIdx] == EScrubbyMapCellType::FixedRoom || Layout.Cells[OutIdx] == EScrubbyMapCellType::RandomRoom)
				{
					continue;
				}

				if (Side == EScrubbyCardinalDir::West || Side == EScrubbyCardinalDir::East)
				{
					const int32 MinX = FMath::Min(Cand.OutsideCell.X, TargetCoord);
					const int32 MaxX = FMath::Max(Cand.OutsideCell.X, TargetCoord);
					for (int32 X = MinX; X <= MaxX; ++X)
					{
						TryCarveCell(X, Cand.OutsideCell.Y);
					}
				}
				else
				{
					const int32 MinY = FMath::Min(Cand.OutsideCell.Y, TargetCoord);
					const int32 MaxY = FMath::Max(Cand.OutsideCell.Y, TargetCoord);
					for (int32 Y = MinY; Y <= MaxY; ++Y)
					{
						TryCarveCell(Cand.OutsideCell.X, Y);
					}
				}

				FScrubbyDoorwayPlacement Door;
				Door.RoomIndex = RoomIdx;
				Door.RoomId = Room.RoomId;
				Door.RoomCell = Cand.RoomCell;
				Door.OutsideCell = Cand.OutsideCell;
				Door.DirectionFromRoom = Cand.Direction;
				Door.ElevationDeltaCm = -Room.ElevationCm;
				AddDoorwayUnique(Layout, Door);
			}
		};

		// Connect Hub left/right side aisles
		ConnectRoomSlotRange(HubIndex, EScrubbyCardinalDir::West, LeftX);
		ConnectRoomSlotRange(HubIndex, EScrubbyCardinalDir::East, RightX);

		// Connect Stage/CoreTop backstage exits up to RearY
		if (CoreTopIndex != INDEX_NONE)
		{
			ConnectRoomSlotRange(CoreTopIndex, EScrubbyCardinalDir::North, RearY);
		}

		// Connect Foyer North corridor exits into LeftX/RightX
		if (StartIndex != INDEX_NONE && PlacedDefinitions.IsValidIndex(StartIndex))
		{
			const FScrubbyPlacedRoom& StartRoom = Layout.PlacedRooms[StartIndex];
			const TArray<FDoorApproachCandidate> StartSlots = BuildDoorApproachesForRoom(
				PlacedDefinitions[StartIndex],
				StartRoom.GridOrigin,
				Layout.GridWidthCells,
				Layout.GridHeightCells,
				false,
				false);

			for (const FDoorApproachCandidate& Cand : StartSlots)
			{
				if (Cand.Direction != EScrubbyCardinalDir::North)
				{
					continue;
				}
				const int32 TargetX = (Cand.OutsideCell.X < CoreMinX) ? LeftX : RightX;
				const int32 MinX = FMath::Min(Cand.OutsideCell.X, TargetX);
				const int32 MaxX = FMath::Max(Cand.OutsideCell.X, TargetX);
				for (int32 X = MinX; X <= MaxX; ++X)
				{
					TryCarveCell(X, Cand.OutsideCell.Y);
				}

				FScrubbyDoorwayPlacement Door;
				Door.RoomIndex = StartIndex;
				Door.RoomId = StartRoom.RoomId;
				Door.RoomCell = Cand.RoomCell;
				Door.OutsideCell = Cand.OutsideCell;
				Door.DirectionFromRoom = Cand.Direction;
				Door.ElevationDeltaCm = -StartRoom.ElevationCm;
				AddDoorwayUnique(Layout, Door);
			}
		}
	}

	static void GenerateCorridorWindows(const FScrubbyMapGenSolverParams& Params, FScrubbyMapGenLayout& Layout)
	{
		Layout.CorridorWindows.Reset();
		if (!Params.bGenerateCorridorWindows)
		{
			return;
		}

		int32 StartMinX = -1;
		int32 StartMaxX = -1;
		for (const FScrubbyPlacedRoom& Room : Layout.PlacedRooms)
		{
			if (Room.bIsStartRoom)
			{
				StartMinX = Room.GridOrigin.X;
				StartMaxX = Room.GridOrigin.X + Room.SizeCells.X - 1;
				break;
			}
		}

		static const EScrubbyCardinalDir Dirs[4] = {
			EScrubbyCardinalDir::North,
			EScrubbyCardinalDir::East,
			EScrubbyCardinalDir::South,
			EScrubbyCardinalDir::West
		};

		const int32 MinDistSq = FMath::Square(FMath::Max(1, Params.MinWindowSpacingCells));

		for (int32 Y = 0; Y < Layout.GridHeightCells; ++Y)
		{
			for (int32 X = 0; X < Layout.GridWidthCells; ++X)
			{
				const FIntPoint Cell(X, Y);
				if (Layout.Cells[Layout.ToIndex(Cell)] != EScrubbyMapCellType::Corridor)
				{
					continue;
				}

				bool bTooClose = false;
				for (const FScrubbyCorridorWindowPlacement& Existing : Layout.CorridorWindows)
				{
					const int32 DX = Cell.X - Existing.Cell.X;
					const int32 DY = Cell.Y - Existing.Cell.Y;
					if ((DX * DX + DY * DY) < MinDistSq)
					{
						bTooClose = true;
						break;
					}
				}
				if (bTooClose)
				{
					continue;
				}

				for (int32 d = 0; d < 4; ++d)
				{
					const EScrubbyCardinalDir Dir = Dirs[d];
					const FIntPoint Outside = Cell + FScrubbyMapGenAlgorithm::DirToDelta(Dir);
					if (Layout.IsValidCoord(Outside) && Layout.Cells[Layout.ToIndex(Outside)] != EScrubbyMapCellType::Empty)
					{
						continue;
					}

					// Keep front Bus/Van facade clean if corridor sits beside South edge of Foyer
					if (Outside.Y < 0 && Outside.X >= StartMinX && Outside.X <= StartMaxX)
					{
						continue;
					}

					FScrubbyCorridorWindowPlacement Win;
					Win.Cell = Cell;
					Win.Side = Dir;
					Layout.CorridorWindows.Add(Win);
					break;
				}
			}
		}
	}
} // namespace ScrubbyMapGenInternal

FScrubbyMapGenSolverParams FScrubbyMapGenSolverParams::FromTheme(
	const UScrubbyMapThemeDataAsset* Theme,
	EScrubbyMissionDifficulty Difficulty)
{
	if (!Theme)
	{
		return MakeAbandonedTheatreDefaultParams();
	}

	FScrubbyMapGenSolverParams Params;
	Params.GridWidthCells = Theme->GridWidthCells;
	Params.GridHeightCells = Theme->GridHeightCells;
	Params.CellSizeCm = Theme->CellSizeCm;
	Params.MinRoomSpacingCells = Theme->MinRoomSpacingCells;
	Params.MinFixedRoomSpacingCells = Theme->MinFixedRoomSpacingCells;
	Params.OuterRoomPlacementMarginCells = Theme->OuterRoomPlacementMarginCells;
	Params.bForceHubLoopEdge = Theme->bForceHubLoopEdge;
	Params.bCarveHubBackstageCircuit = Theme->bCarveHubBackstageCircuit;
	Params.ExtraLoopEdgeChance = Theme->ExtraLoopEdgeChance;
	Params.EmptyCellCarveCost = Theme->EmptyCellCarveCost;
	Params.ExistingCorridorCost = Theme->ExistingCorridorCost;
	Params.CorridorTurnPenalty = Theme->CorridorTurnPenalty;
	Params.CorridorClump2x2Penalty = Theme->CorridorClump2x2Penalty;
	Params.MaxRoomPlacementAttempts = Theme->MaxRoomPlacementAttempts;
	Params.MaxSeedRetries = Theme->MaxSeedRetries;
	Params.bGenerateCorridorWindows = Theme->LightingAndWindows.bGenerateCorridorWindows;
	Params.MinWindowSpacingCells = Theme->LightingAndWindows.MinWindowSpacingCells;
	Params.MinClearWalkwayWidthCm = Theme->MinClearWalkwayWidthCm;
	Params.OptionalRoomCount = Theme->BaseOptionalRoomCount;
	Params.ValidationRules = Theme->ValidationRules;
	Params.FixedRooms = Theme->FixedRooms;
	Params.RequiredRandomRooms = Theme->RequiredRandomRooms;
	Params.OptionalRoomPool = Theme->OptionalRoomPool;
	Params.CorridorPropRules = Theme->CorridorPropRules;

	auto ApplyPrefabClassOverride = [](UClass* PrefabClass, FScrubbyMapRoomDefinition& InOutDef)
	{
		const AScrubbyRoomPrefabBase* CDO = PrefabClass ? Cast<AScrubbyRoomPrefabBase>(PrefabClass->GetDefaultObject()) : nullptr;
		if (!CDO)
		{
			return;
		}

		const FScrubbyMapRoomDefinition FromCDO = CDO->BuildRoomDefinition();
		InOutDef.SizeCells = FromCDO.SizeCells;
		if (FromCDO.DoorSlots.Num() > 0)
		{
			InOutDef.DoorSlots = FromCDO.DoorSlots;
		}
		if (!FromCDO.RoomCode.IsEmpty())
		{
			InOutDef.RoomCode = FromCDO.RoomCode;
		}
		if (!FromCDO.DisplayName.IsEmpty())
		{
			InOutDef.DisplayName = FromCDO.DisplayName;
		}
		if (FromCDO.RoleTags.Num() > 0)
		{
			InOutDef.RoleTags = FromCDO.RoleTags;
		}
		InOutDef.ElevationCm = FromCDO.ElevationCm;
		InOutDef.bIsStartRoom = InOutDef.bIsStartRoom || FromCDO.bIsStartRoom;
		InOutDef.bIsHubRoom = InOutDef.bIsHubRoom || FromCDO.bIsHubRoom;
		InOutDef.bIsPuppetSpawnRoom = InOutDef.bIsPuppetSpawnRoom || FromCDO.bIsPuppetSpawnRoom;
		InOutDef.bAllow90DegreeRotation = FromCDO.bAllow90DegreeRotation;
		InOutDef.OptionalPoolWeight = FromCDO.OptionalPoolWeight;
		InOutDef.bSkipGreyboxShell = InOutDef.bSkipGreyboxShell || FromCDO.bSkipGreyboxShell;
		if (!FromCDO.FloorMaterialOverride.IsNull())
		{
			InOutDef.FloorMaterialOverride = FromCDO.FloorMaterialOverride;
		}
		if (!FromCDO.WallMaterialOverride.IsNull())
		{
			InOutDef.WallMaterialOverride = FromCDO.WallMaterialOverride;
		}
		if (!FromCDO.CeilingMaterialOverride.IsNull())
		{
			InOutDef.CeilingMaterialOverride = FromCDO.CeilingMaterialOverride;
		}
	};

	// Pull authoritative SizeCells/DoorSlots/Materials from any BP_Room_* already assigned on fallback definitions
	for (FScrubbyMapRoomDefinition& Room : Params.FixedRooms)
	{
		if (UClass* Loaded = Room.RoomPrefabClass.Get())
		{
			ApplyPrefabClassOverride(Loaded, Room);
		}
	}
	for (FScrubbyMapRoomDefinition& Room : Params.RequiredRandomRooms)
	{
		if (UClass* Loaded = Room.RoomPrefabClass.Get())
		{
			ApplyPrefabClassOverride(Loaded, Room);
		}
	}
	for (FScrubbyMapRoomDefinition& Room : Params.OptionalRoomPool)
	{
		if (UClass* Loaded = Room.RoomPrefabClass.Get())
		{
			ApplyPrefabClassOverride(Loaded, Room);
		}
	}

	auto UpsertFromPrefabCDO = [](TArray<FScrubbyMapRoomDefinition>& TargetArray, const FScrubbyMapRoomDefinition& NewDef)
	{
		for (FScrubbyMapRoomDefinition& Existing : TargetArray)
		{
			if (Existing.RoomId == NewDef.RoomId)
			{
				FScrubbyMapRoomDefinition Merged = NewDef;
				Merged.bIsStartRoom = Existing.bIsStartRoom || NewDef.bIsStartRoom;
				Merged.bIsHubRoom = Existing.bIsHubRoom || NewDef.bIsHubRoom;
				Merged.bIsPuppetSpawnRoom = Existing.bIsPuppetSpawnRoom || NewDef.bIsPuppetSpawnRoom;
				if (Merged.RoleTags.IsEmpty())
				{
					Merged.RoleTags = Existing.RoleTags;
				}
				Existing = Merged;
				return;
			}
		}
		TargetArray.Add(NewDef);
	};

	for (const FScrubbyFixedRoomPrefabEntry& Entry : Theme->FixedRoomPrefabs)
	{
		if (UClass* Loaded = Entry.RoomPrefabClass.Get())
		{
			if (const AScrubbyRoomPrefabBase* CDO = Cast<AScrubbyRoomPrefabBase>(Loaded->GetDefaultObject()))
			{
				FScrubbyMapRoomDefinition Def = CDO->BuildRoomDefinition();
				Def.bIsFixedRoom = true;
				Def.FixedGridOrigin = Entry.FixedGridOrigin;
				UpsertFromPrefabCDO(Params.FixedRooms, Def);
			}
		}
	}

	for (const TSoftClassPtr<AScrubbyRoomPrefabBase>& PrefabPtr : Theme->RequiredRoomPrefabs)
	{
		if (UClass* Loaded = PrefabPtr.Get())
		{
			if (const AScrubbyRoomPrefabBase* CDO = Cast<AScrubbyRoomPrefabBase>(Loaded->GetDefaultObject()))
			{
				UpsertFromPrefabCDO(Params.RequiredRandomRooms, CDO->BuildRoomDefinition());
			}
		}
	}

	for (const TSoftClassPtr<AScrubbyRoomPrefabBase>& PrefabPtr : Theme->OptionalRoomPrefabPool)
	{
		if (UClass* Loaded = PrefabPtr.Get())
		{
			if (const AScrubbyRoomPrefabBase* CDO = Cast<AScrubbyRoomPrefabBase>(Loaded->GetDefaultObject()))
			{
				UpsertFromPrefabCDO(Params.OptionalRoomPool, CDO->BuildRoomDefinition());
			}
		}
	}

	if (const FScrubbyMapDifficultyModifier* Mod = Theme->DifficultyModifiers.Find(Difficulty))
	{
		Params.OptionalRoomCount = FMath::Max(0, Params.OptionalRoomCount + Mod->ExtraOptionalRooms);
		if (Mod->ExtraLoopEdgeChanceOverride >= 0.0f)
		{
			Params.ExtraLoopEdgeChance = FMath::Clamp(Mod->ExtraLoopEdgeChanceOverride, 0.0f, 1.0f);
		}
		Params.CorridorPropChanceMultiplier = FMath::Max(0.0f, Mod->CorridorPropChanceMultiplier);
	}

	return Params;
}

FScrubbyMapGenSolverParams FScrubbyMapGenSolverParams::MakeAbandonedTheatreDefaultParams()
{
	UScrubbyMapThemeDataAsset* TempTheme = NewObject<UScrubbyMapThemeDataAsset>(GetTransientPackage());
	if (TempTheme)
	{
		return FromTheme(TempTheme, EScrubbyMissionDifficulty::Normal);
	}
	return FScrubbyMapGenSolverParams();
}

FIntPoint FScrubbyMapGenAlgorithm::DirToDelta(EScrubbyCardinalDir Dir)
{
	switch (Dir)
	{
	case EScrubbyCardinalDir::North:
		return FIntPoint(0, 1);
	case EScrubbyCardinalDir::East:
		return FIntPoint(1, 0);
	case EScrubbyCardinalDir::South:
		return FIntPoint(0, -1);
	case EScrubbyCardinalDir::West:
	default:
		return FIntPoint(-1, 0);
	}
}

EScrubbyCardinalDir FScrubbyMapGenAlgorithm::OppositeDir(EScrubbyCardinalDir Dir)
{
	switch (Dir)
	{
	case EScrubbyCardinalDir::North:
		return EScrubbyCardinalDir::South;
	case EScrubbyCardinalDir::East:
		return EScrubbyCardinalDir::West;
	case EScrubbyCardinalDir::South:
		return EScrubbyCardinalDir::North;
	case EScrubbyCardinalDir::West:
	default:
		return EScrubbyCardinalDir::East;
	}
}

EScrubbyCardinalDir FScrubbyMapGenAlgorithm::RotateDirCW(EScrubbyCardinalDir Dir, int32 Steps90)
{
	const int32 CleanSteps = ((Steps90 % 4) + 4) % 4;
	const uint8 Base = static_cast<uint8>(Dir);
	return static_cast<EScrubbyCardinalDir>((Base + CleanSteps) % 4);
}

float FScrubbyMapGenAlgorithm::DirToYawDegrees(EScrubbyCardinalDir Dir)
{
	switch (Dir)
	{
	case EScrubbyCardinalDir::North:
		return 0.0f;
	case EScrubbyCardinalDir::East:
		return 90.0f;
	case EScrubbyCardinalDir::South:
		return 180.0f;
	case EScrubbyCardinalDir::West:
	default:
		return 270.0f;
	}
}

FVector FScrubbyMapGenAlgorithm::GridCellToLocalCenter(const FIntPoint& Cell, float CellSizeCm, float ElevationCm)
{
	return FVector(
		(static_cast<double>(Cell.Y) + 0.5) * static_cast<double>(CellSizeCm),
		(static_cast<double>(Cell.X) + 0.5) * static_cast<double>(CellSizeCm),
		static_cast<double>(ElevationCm));
}

FIntPoint FScrubbyMapGenAlgorithm::LocalPositionToGridCell(const FVector& LocalPos, float CellSizeCm)
{
	const float SafeCell = FMath::Max(1.0f, CellSizeCm);
	return FIntPoint(
		FMath::FloorToInt(LocalPos.Y / SafeCell),
		FMath::FloorToInt(LocalPos.X / SafeCell));
}

bool FScrubbyMapGenAlgorithm::GetRoomIndexAtCell(const FScrubbyMapGenLayout& Layout, const FIntPoint& Cell, int32& OutRoomIndex)
{
	if (!Layout.IsValidCoord(Cell))
	{
		OutRoomIndex = INDEX_NONE;
		return false;
	}

	OutRoomIndex = Layout.CellRoomIndex[Layout.ToIndex(Cell)];
	return OutRoomIndex != INDEX_NONE;
}

FString FScrubbyMapGenAlgorithm::MakeCorridorSegmentName(int32 SortedIndex)
{
	if (SortedIndex < 26)
	{
		const TCHAR Letter = static_cast<TCHAR>(TEXT('A') + SortedIndex);
		return FString::Printf(TEXT("09-%c"), Letter);
	}

	const int32 First = (SortedIndex / 26) - 1;
	const int32 Second = SortedIndex % 26;
	return FString::Printf(TEXT("09-%c%c"), static_cast<TCHAR>(TEXT('A') + First), static_cast<TCHAR>(TEXT('A') + Second));
}

void FScrubbyMapGenAlgorithm::ComputeDelaunayTriangulation(
	const TArray<FVector2D>& Points,
	TArray<FScrubbyGraphEdge>& OutEdges)
{
	OutEdges.Reset();
	const int32 NumPts = Points.Num();
	if (NumPts < 2)
	{
		return;
	}

	if (NumPts == 2)
	{
		FScrubbyGraphEdge Edge;
		Edge.NodeA = 0;
		Edge.NodeB = 1;
		Edge.Distance = static_cast<float>(FVector2D::Distance(Points[0], Points[1]));
		OutEdges.Add(Edge);
		return;
	}

	// Double-precision vertices with tiny deterministic collinearity jitter so Bowyer-Watson never degenerates.
	TArray<FVector2d> Verts;
	Verts.Reserve(NumPts + 3);
	double MinX = DBL_MAX;
	double MinY = DBL_MAX;
	double MaxX = -DBL_MAX;
	double MaxY = -DBL_MAX;

	for (int32 i = 0; i < NumPts; ++i)
	{
		const double JitterX = 1e-4 * static_cast<double>((i * 7 + 3) % 11 - 5);
		const double JitterY = 1e-4 * static_cast<double>((i * 13 + 5) % 11 - 5);
		const FVector2d P(Points[i].X + JitterX, Points[i].Y + JitterY);
		Verts.Add(P);
		MinX = FMath::Min(MinX, P.X);
		MinY = FMath::Min(MinY, P.Y);
		MaxX = FMath::Max(MaxX, P.X);
		MaxY = FMath::Max(MaxY, P.Y);
	}

	const double DX = FMath::Max(1.0, MaxX - MinX);
	const double DY = FMath::Max(1.0, MaxY - MinY);
	const double DeltaMax = FMath::Max(DX, DY);
	const double MidX = (MinX + MaxX) * 0.5;
	const double MidY = (MinY + MaxY) * 0.5;

	// Super-triangle vertices
	const int32 SuperA = Verts.Add(FVector2d(MidX - 20.0 * DeltaMax, MidY - DeltaMax));
	const int32 SuperB = Verts.Add(FVector2d(MidX, MidY + 20.0 * DeltaMax));
	const int32 SuperC = Verts.Add(FVector2d(MidX + 20.0 * DeltaMax, MidY - DeltaMax));

	struct FTri
	{
		int32 V[3];
		bool bBad = false;
	};

	TArray<FTri> Triangles;
	Triangles.Add({ { SuperA, SuperB, SuperC }, false });

	auto IsPointInCircumcircle = [&Verts](const FTri& Tri, const FVector2d& P) -> bool
	{
		const FVector2d& A = Verts[Tri.V[0]];
		const FVector2d& B = Verts[Tri.V[1]];
		const FVector2d& C = Verts[Tri.V[2]];

		const double AX = A.X - P.X;
		const double AY = A.Y - P.Y;
		const double BX = B.X - P.X;
		const double BY = B.Y - P.Y;
		const double CX = C.X - P.X;
		const double CY = C.Y - P.Y;

		const double Orient = (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
		const double Det =
			(AX * AX + AY * AY) * (BX * CY - CX * BY) -
			(BX * BX + BY * BY) * (AX * CY - CX * AY) +
			(CX * CX + CY * CY) * (AX * BY - BX * AY);

		return (Orient >= 0.0) ? (Det > 1e-9) : (Det < -1e-9);
	};

	for (int32 PointIdx = 0; PointIdx < NumPts; ++PointIdx)
	{
		const FVector2d& P = Verts[PointIdx];

		for (FTri& Tri : Triangles)
		{
			Tri.bBad = IsPointInCircumcircle(Tri, P);
		}

		struct FEdgePair
		{
			int32 A = 0;
			int32 B = 0;
			bool operator==(const FEdgePair& Other) const
			{
				return (A == Other.A && B == Other.B) || (A == Other.B && B == Other.A);
			}
		};

		TArray<FEdgePair> AllBadEdges;
		for (const FTri& Tri : Triangles)
		{
			if (!Tri.bBad)
			{
				continue;
			}
			AllBadEdges.Add({ Tri.V[0], Tri.V[1] });
			AllBadEdges.Add({ Tri.V[1], Tri.V[2] });
			AllBadEdges.Add({ Tri.V[2], Tri.V[0] });
		}

		TArray<FEdgePair> PolygonBoundary;
		for (int32 i = 0; i < AllBadEdges.Num(); ++i)
		{
			bool bShared = false;
			for (int32 j = 0; j < AllBadEdges.Num(); ++j)
			{
				if (i != j && AllBadEdges[i] == AllBadEdges[j])
				{
					bShared = true;
					break;
				}
			}
			if (!bShared)
			{
				PolygonBoundary.Add(AllBadEdges[i]);
			}
		}

		Triangles.RemoveAll([](const FTri& Tri) { return Tri.bBad; });

		for (const FEdgePair& Edge : PolygonBoundary)
		{
			Triangles.Add({ { Edge.A, Edge.B, PointIdx }, false });
		}
	}

	TSet<uint64> SeenEdges;
	for (const FTri& Tri : Triangles)
	{
		if (Tri.V[0] >= NumPts || Tri.V[1] >= NumPts || Tri.V[2] >= NumPts)
		{
			continue;
		}

		const int32 Pairs[3][2] = {
			{ Tri.V[0], Tri.V[1] },
			{ Tri.V[1], Tri.V[2] },
			{ Tri.V[2], Tri.V[0] }
		};

		for (int32 p = 0; p < 3; ++p)
		{
			const int32 A = FMath::Min(Pairs[p][0], Pairs[p][1]);
			const int32 B = FMath::Max(Pairs[p][0], Pairs[p][1]);
			if (A == B)
			{
				continue;
			}

			const uint64 Key = (static_cast<uint64>(A) << 32) | static_cast<uint32>(B);
			if (!SeenEdges.Contains(Key))
			{
				SeenEdges.Add(Key);
				FScrubbyGraphEdge Edge;
				Edge.NodeA = A;
				Edge.NodeB = B;
				Edge.Distance = static_cast<float>(FVector2D::Distance(Points[A], Points[B]));
				OutEdges.Add(Edge);
			}
		}
	}
}

void FScrubbyMapGenAlgorithm::ComputeMSTAndLoops(
	int32 NumRooms,
	const TArray<FScrubbyPlacedRoom>& PlacedRooms,
	const TArray<FScrubbyGraphEdge>& DelaunayEdges,
	const TArray<FScrubbyGraphEdge>& InternalStructuralEdges,
	const FScrubbyMapGenSolverParams& Params,
	FRandomStream& Stream,
	TArray<FScrubbyGraphEdge>& OutSelectedEdges)
{
	OutSelectedEdges.Reset();
	if (NumRooms <= 1)
	{
		return;
	}

	auto MakeEdgeKey = [](int32 A, int32 B) -> uint64
	{
		const int32 Lo = FMath::Min(A, B);
		const int32 Hi = FMath::Max(A, B);
		return (static_cast<uint64>(Lo) << 32) | static_cast<uint32>(Hi);
	};

	TSet<uint64> SelectedKeys;
	TArray<bool> Visited;
	Visited.Init(false, NumRooms);

	for (const FScrubbyGraphEdge& StructEdge : InternalStructuralEdges)
	{
		FScrubbyGraphEdge Copy = StructEdge;
		Copy.bIsInternalStructuralEdge = true;
		Copy.bIsMSTEdge = true;
		OutSelectedEdges.Add(Copy);
		SelectedKeys.Add(MakeEdgeKey(Copy.NodeA, Copy.NodeB));
	}

	// Start Prim's MST from node 0 (Foyer), immediately absorbing any internal structural passages at 0 cost.
	Visited[0] = true;
	int32 VisitedCount = 1;

	bool bAbsorbed = true;
	while (bAbsorbed)
	{
		bAbsorbed = false;
		for (const FScrubbyGraphEdge& StructEdge : InternalStructuralEdges)
		{
			if (Visited[StructEdge.NodeA] != Visited[StructEdge.NodeB])
			{
				Visited[StructEdge.NodeA] = true;
				Visited[StructEdge.NodeB] = true;
				++VisitedCount;
				bAbsorbed = true;
			}
		}
	}

	while (VisitedCount < NumRooms)
	{
		const FScrubbyGraphEdge* BestDelaunay = nullptr;
		for (const FScrubbyGraphEdge& Edge : DelaunayEdges)
		{
			const bool bA = Visited[Edge.NodeA];
			const bool bB = Visited[Edge.NodeB];
			if (bA != bB)
			{
				if (!BestDelaunay || Edge.Distance < BestDelaunay->Distance)
				{
					BestDelaunay = &Edge;
				}
			}
		}

		if (BestDelaunay)
		{
			FScrubbyGraphEdge MSTEdge = *BestDelaunay;
			MSTEdge.bIsMSTEdge = true;
			OutSelectedEdges.Add(MSTEdge);
			SelectedKeys.Add(MakeEdgeKey(MSTEdge.NodeA, MSTEdge.NodeB));

			if (!Visited[MSTEdge.NodeA])
			{
				Visited[MSTEdge.NodeA] = true;
				++VisitedCount;
			}
			if (!Visited[MSTEdge.NodeB])
			{
				Visited[MSTEdge.NodeB] = true;
				++VisitedCount;
			}
		}
		else
		{
			// Fallback if Delaunay was disconnected (e.g. < 3 rooms or degenerate input)
			float BestDist = FLT_MAX;
			int32 BestA = INDEX_NONE;
			int32 BestB = INDEX_NONE;
			for (int32 i = 0; i < NumRooms; ++i)
			{
				if (!Visited[i])
				{
					continue;
				}
				for (int32 j = 0; j < NumRooms; ++j)
				{
					if (Visited[j])
					{
						continue;
					}
					const float D = static_cast<float>(FVector2D::Distance(PlacedRooms[i].CenterGrid, PlacedRooms[j].CenterGrid));
					if (D < BestDist)
					{
						BestDist = D;
						BestA = i;
						BestB = j;
					}
				}
			}

			if (BestA == INDEX_NONE || BestB == INDEX_NONE)
			{
				break;
			}

			FScrubbyGraphEdge FallbackEdge;
			FallbackEdge.NodeA = BestA;
			FallbackEdge.NodeB = BestB;
			FallbackEdge.Distance = BestDist;
			FallbackEdge.bIsMSTEdge = true;
			OutSelectedEdges.Add(FallbackEdge);
			SelectedKeys.Add(MakeEdgeKey(BestA, BestB));
			Visited[BestB] = true;
			++VisitedCount;
		}
	}

	// Forced Hub Loop Edge (e.g., Auditorium)
	if (Params.bForceHubLoopEdge)
	{
		int32 HubIndex = INDEX_NONE;
		for (int32 i = 0; i < PlacedRooms.Num(); ++i)
		{
			if (PlacedRooms[i].bIsHubRoom)
			{
				HubIndex = i;
				break;
			}
		}

		if (HubIndex != INDEX_NONE)
		{
			// Determine which X side of the hub already has MST corridor links
			int32 LeftConnections = 0;
			int32 RightConnections = 0;
			const double HubCenterX = PlacedRooms[HubIndex].CenterGrid.X;

			for (const FScrubbyGraphEdge& Edge : OutSelectedEdges)
			{
				if (Edge.bIsInternalStructuralEdge)
				{
					continue;
				}
				if (Edge.NodeA == HubIndex || Edge.NodeB == HubIndex)
				{
					const int32 Other = (Edge.NodeA == HubIndex) ? Edge.NodeB : Edge.NodeA;
					if (PlacedRooms[Other].CenterGrid.X < HubCenterX)
					{
						++LeftConnections;
					}
					else
					{
						++RightConnections;
					}
				}
			}

			const FScrubbyGraphEdge* BestHubLoop = nullptr;
			float BestHubScore = FLT_MAX;

			for (const FScrubbyGraphEdge& Edge : DelaunayEdges)
			{
				if (Edge.NodeA != HubIndex && Edge.NodeB != HubIndex)
				{
					continue;
				}
				const uint64 Key = MakeEdgeKey(Edge.NodeA, Edge.NodeB);
				if (SelectedKeys.Contains(Key))
				{
					continue;
				}

				const int32 Other = (Edge.NodeA == HubIndex) ? Edge.NodeB : Edge.NodeA;
				const bool bOtherOnLeft = PlacedRooms[Other].CenterGrid.X < HubCenterX;
				const bool bBalancesSides = (bOtherOnLeft && LeftConnections == 0) || (!bOtherOnLeft && RightConnections == 0);
				const float Score = Edge.Distance - (bBalancesSides ? 100.0f : 0.0f);

				if (Score < BestHubScore)
				{
					BestHubScore = Score;
					BestHubLoop = &Edge;
				}
			}

			if (BestHubLoop)
			{
				FScrubbyGraphEdge ForcedEdge = *BestHubLoop;
				ForcedEdge.bIsForcedHubLoopEdge = true;
				OutSelectedEdges.Add(ForcedEdge);
				SelectedKeys.Add(MakeEdgeKey(ForcedEdge.NodeA, ForcedEdge.NodeB));
			}
		}
	}

	// Add remaining Delaunay edges with ExtraLoopEdgeChance (GDD: 12.5%)
	for (const FScrubbyGraphEdge& Edge : DelaunayEdges)
	{
		const uint64 Key = MakeEdgeKey(Edge.NodeA, Edge.NodeB);
		if (SelectedKeys.Contains(Key))
		{
			continue;
		}
		if (Stream.FRand() < Params.ExtraLoopEdgeChance)
		{
			FScrubbyGraphEdge LoopEdge = Edge;
			LoopEdge.bIsExtraLoopEdge = true;
			OutSelectedEdges.Add(LoopEdge);
			SelectedKeys.Add(Key);
		}
	}
}

void FScrubbyMapGenAlgorithm::ValidateLayout(
	const FScrubbyMapGenSolverParams& Params,
	FScrubbyMapGenLayout& InOutLayout)
{
	FScrubbyMapGenValidationReport& Report = InOutLayout.ValidationReport;
	Report.bPassed = false;
	Report.TotalRoomCount = InOutLayout.PlacedRooms.Num();
	Report.ReachableRoomCount = 0;
	Report.bAllRoomsReachable = false;
	Report.HubLoopCount = 0;
	Report.TotalCorridorCells = 0;
	Report.TotalCorridorMeters = 0.0f;
	Report.DeadEndCount = 0;
	Report.MaxWalkDistanceMeters = 0.0f;
	Report.FailureReason.Empty();

	for (int32 i = 0; i < InOutLayout.Cells.Num(); ++i)
	{
		if (InOutLayout.Cells[i] == EScrubbyMapCellType::Corridor)
		{
			++Report.TotalCorridorCells;
			if (InOutLayout.CellCorridorKind.IsValidIndex(i)
				&& InOutLayout.CellCorridorKind[i] == EScrubbyCorridorCellKind::DeadEnd)
			{
				++Report.DeadEndCount;
			}
		}
	}
	Report.TotalCorridorMeters = static_cast<float>(Report.TotalCorridorCells) * (Params.CellSizeCm / 100.0f);

	const int32 NumRooms = InOutLayout.PlacedRooms.Num();
	const int32 NumGrid = InOutLayout.GridWidthCells * InOutLayout.GridHeightCells;
	const int32 TotalNodes = NumRooms + NumGrid;

	TArray<TArray<int32>> Adj;
	Adj.SetNum(TotalNodes);

	auto AddUndirected = [&Adj](int32 U, int32 V)
	{
		Adj[U].AddUnique(V);
		Adj[V].AddUnique(U);
	};

	// Corridor-to-corridor orthogonal adjacency
	static const EScrubbyCardinalDir Dirs[4] = {
		EScrubbyCardinalDir::North,
		EScrubbyCardinalDir::East,
		EScrubbyCardinalDir::South,
		EScrubbyCardinalDir::West
	};

	for (int32 Y = 0; Y < InOutLayout.GridHeightCells; ++Y)
	{
		for (int32 X = 0; X < InOutLayout.GridWidthCells; ++X)
		{
			const FIntPoint Cell(X, Y);
			const int32 Idx = InOutLayout.ToIndex(Cell);
			if (InOutLayout.Cells[Idx] != EScrubbyMapCellType::Corridor)
			{
				continue;
			}
			for (int32 d = 0; d < 2; ++d) // North & East only for canonical undirected add
			{
				const FIntPoint N = Cell + DirToDelta(Dirs[d]);
				if (InOutLayout.IsValidCoord(N))
				{
					const int32 NIdx = InOutLayout.ToIndex(N);
					if (InOutLayout.Cells[NIdx] == EScrubbyMapCellType::Corridor)
					{
						AddUndirected(NumRooms + Idx, NumRooms + NIdx);
					}
				}
			}
		}
	}

	// Doorway & internal passage edges
	int32 HubIndex = INDEX_NONE;
	int32 StartIndex = 0;
	for (int32 i = 0; i < NumRooms; ++i)
	{
		if (InOutLayout.PlacedRooms[i].bIsStartRoom)
		{
			StartIndex = i;
		}
		if (InOutLayout.PlacedRooms[i].bIsHubRoom)
		{
			HubIndex = i;
		}
	}

	TArray<int32> HubPortTargetNodes;
	TSet<int32> HubInternalRoomsAdded;

	for (const FScrubbyDoorwayPlacement& Door : InOutLayout.Doorways)
	{
		if (Door.bIsMainEntrance || Door.RoomIndex < 0 || Door.RoomIndex >= NumRooms)
		{
			continue;
		}

		if (Door.bIsInternalPassage)
		{
			int32 OtherRoomIdx = INDEX_NONE;
			if (GetRoomIndexAtCell(InOutLayout, Door.OutsideCell, OtherRoomIdx))
			{
				AddUndirected(Door.RoomIndex, OtherRoomIdx);
				if (Door.RoomIndex == HubIndex && !HubInternalRoomsAdded.Contains(OtherRoomIdx))
				{
					HubInternalRoomsAdded.Add(OtherRoomIdx);
					HubPortTargetNodes.Add(OtherRoomIdx);
				}
				else if (OtherRoomIdx == HubIndex && !HubInternalRoomsAdded.Contains(Door.RoomIndex))
				{
					HubInternalRoomsAdded.Add(Door.RoomIndex);
					HubPortTargetNodes.Add(Door.RoomIndex);
				}
			}
		}
		else if (InOutLayout.IsValidCoord(Door.OutsideCell))
		{
			const int32 OutsideIdx = InOutLayout.ToIndex(Door.OutsideCell);
			if (InOutLayout.Cells[OutsideIdx] == EScrubbyMapCellType::Corridor)
			{
				const int32 CorridorNode = NumRooms + OutsideIdx;
				AddUndirected(Door.RoomIndex, CorridorNode);
				if (Door.RoomIndex == HubIndex)
				{
					HubPortTargetNodes.AddUnique(CorridorNode);
				}
			}
		}
	}

	// 1. Reachability BFS + walk distance estimate from StartRoom
	TArray<int32> DistSteps;
	DistSteps.Init(INDEX_NONE, TotalNodes);
	TQueue<int32> Queue;

	DistSteps[StartIndex] = 0;
	Queue.Enqueue(StartIndex);

	while (!Queue.IsEmpty())
	{
		int32 Cur = INDEX_NONE;
		Queue.Dequeue(Cur);

		for (int32 Next : Adj[Cur])
		{
			if (DistSteps[Next] == INDEX_NONE)
			{
				DistSteps[Next] = DistSteps[Cur] + 1;
				Queue.Enqueue(Next);
			}
		}
	}

	const float StepMeters = Params.CellSizeCm / 100.0f;
	for (int32 r = 0; r < NumRooms; ++r)
	{
		if (DistSteps[r] != INDEX_NONE)
		{
			++Report.ReachableRoomCount;
			const float WalkMeters = static_cast<float>(DistSteps[r]) * StepMeters;
			Report.MaxWalkDistanceMeters = FMath::Max(Report.MaxWalkDistanceMeters, WalkMeters);
		}
	}
	Report.bAllRoomsReachable = (Report.ReachableRoomCount == NumRooms);

	// 2. Exact Hub Loop count via connected components of G \ {HubIndex}
	if (HubIndex != INDEX_NONE && HubPortTargetNodes.Num() >= 2)
	{
		TArray<int32> ComponentId;
		ComponentId.Init(INDEX_NONE, TotalNodes);
		int32 NextCompId = 0;

		for (int32 PortNode : HubPortTargetNodes)
		{
			if (ComponentId[PortNode] != INDEX_NONE)
			{
				continue;
			}

			TQueue<int32> CompQueue;
			ComponentId[PortNode] = NextCompId;
			CompQueue.Enqueue(PortNode);

			while (!CompQueue.IsEmpty())
			{
				int32 Cur = INDEX_NONE;
				CompQueue.Dequeue(Cur);

				for (int32 Next : Adj[Cur])
				{
					if (Next == HubIndex || ComponentId[Next] != INDEX_NONE)
					{
						continue;
					}
					ComponentId[Next] = NextCompId;
					CompQueue.Enqueue(Next);
				}
			}
			++NextCompId;
		}

		TArray<int32> PortsPerComponent;
		PortsPerComponent.Init(0, NextCompId);
		for (int32 PortNode : HubPortTargetNodes)
		{
			if (ComponentId[PortNode] != INDEX_NONE)
			{
				++PortsPerComponent[ComponentId[PortNode]];
			}
		}

		for (int32 Count : PortsPerComponent)
		{
			if (Count >= 2)
			{
				Report.HubLoopCount += (Count - 1);
			}
		}
	}

	// 3. Evaluate all rules
	TArray<FString> Failures;
	if (Params.ValidationRules.bRequireAllRoomsReachable && !Report.bAllRoomsReachable)
	{
		Failures.Add(FString::Printf(TEXT("Reachable %d/%d"), Report.ReachableRoomCount, Report.TotalRoomCount));
	}
	if (HubIndex != INDEX_NONE && Report.HubLoopCount < Params.ValidationRules.MinHubLoops)
	{
		Failures.Add(FString::Printf(TEXT("HubLoops %d < %d"), Report.HubLoopCount, Params.ValidationRules.MinHubLoops));
	}
	if (Report.TotalCorridorCells < Params.ValidationRules.MinCorridorCells)
	{
		Failures.Add(FString::Printf(TEXT("CorridorCells %d < %d"), Report.TotalCorridorCells, Params.ValidationRules.MinCorridorCells));
	}
	if (Report.DeadEndCount > Params.ValidationRules.MaxDeadEnds)
	{
		Failures.Add(FString::Printf(TEXT("DeadEnds %d > %d"), Report.DeadEndCount, Params.ValidationRules.MaxDeadEnds));
	}
	if (Params.ValidationRules.MinMaxWalkDistanceMeters > 0.0f && Report.MaxWalkDistanceMeters < Params.ValidationRules.MinMaxWalkDistanceMeters)
	{
		Failures.Add(FString::Printf(TEXT("MaxWalk %.1fm < %.1fm"), Report.MaxWalkDistanceMeters, Params.ValidationRules.MinMaxWalkDistanceMeters));
	}
	if (Params.ValidationRules.MaxWalkDistanceMeters > 0.0f && Report.MaxWalkDistanceMeters > Params.ValidationRules.MaxWalkDistanceMeters)
	{
		Failures.Add(FString::Printf(TEXT("MaxWalk %.1fm > %.1fm"), Report.MaxWalkDistanceMeters, Params.ValidationRules.MaxWalkDistanceMeters));
	}

	if (Failures.IsEmpty())
	{
		Report.bPassed = true;
	}
	else
	{
		Report.bPassed = false;
		Report.FailureReason = FString::Join(Failures, TEXT(", "));
	}
}

bool FScrubbyMapGenAlgorithm::GenerateSingleAttempt(
	const FScrubbyMapGenSolverParams& Params,
	int32 Seed,
	FScrubbyMapGenLayout& OutLayout)
{
	OutLayout = FScrubbyMapGenLayout();
	OutLayout.GridWidthCells = FMath::Max(4, Params.GridWidthCells);
	OutLayout.GridHeightCells = FMath::Max(4, Params.GridHeightCells);
	OutLayout.CellSizeCm = FMath::Max(50.0f, Params.CellSizeCm);

	const int32 NumGrid = OutLayout.GridWidthCells * OutLayout.GridHeightCells;
	OutLayout.Cells.Init(EScrubbyMapCellType::Empty, NumGrid);
	OutLayout.CellRoomIndex.Init(INDEX_NONE, NumGrid);
	OutLayout.CellCorridorSegmentIndex.Init(INDEX_NONE, NumGrid);
	OutLayout.CellCorridorKind.Init(EScrubbyCorridorCellKind::Normal, NumGrid);
	OutLayout.ValidationReport.RequestedSeed = Seed;
	OutLayout.ValidationReport.ResolvedSeed = Seed;
	OutLayout.ValidationReport.AttemptsUsed = 1;

	FRandomStream Stream(Seed);

	// Step 1: Place Fixed Landmark Rooms
	for (const FScrubbyMapRoomDefinition& FixedDef : Params.FixedRooms)
	{
		if (FixedDef.FixedGridOrigin.X < 0
			|| FixedDef.FixedGridOrigin.Y < 0
			|| (FixedDef.FixedGridOrigin.X + FixedDef.SizeCells.X) > OutLayout.GridWidthCells
			|| (FixedDef.FixedGridOrigin.Y + FixedDef.SizeCells.Y) > OutLayout.GridHeightCells)
		{
			OutLayout.ValidationReport.FailureReason = FString::Printf(TEXT("Fixed room '%s' out of grid bounds"), *FixedDef.RoomId.ToString());
			return false;
		}

		for (int32 DY = 0; DY < FixedDef.SizeCells.Y; ++DY)
		{
			for (int32 DX = 0; DX < FixedDef.SizeCells.X; ++DX)
			{
				const int32 Idx = OutLayout.ToIndex(FIntPoint(FixedDef.FixedGridOrigin.X + DX, FixedDef.FixedGridOrigin.Y + DY));
				if (OutLayout.Cells[Idx] != EScrubbyMapCellType::Empty)
				{
					OutLayout.ValidationReport.FailureReason = FString::Printf(TEXT("Fixed room '%s' overlaps another fixed room"), *FixedDef.RoomId.ToString());
					return false;
				}
			}
		}

		ScrubbyMapGenInternal::StampRoomIntoLayout(OutLayout, FixedDef, FixedDef.FixedGridOrigin, 0);
	}

	// Build internal passages & MainEntrance anchor for fixed rooms
	TArray<FScrubbyGraphEdge> InternalStructuralEdges;
	TSet<uint64> InternalPairSet;
	bool bFoundMainEntrance = false;

	for (int32 r = 0; r < Params.FixedRooms.Num(); ++r)
	{
		const FScrubbyMapRoomDefinition& FixedDef = Params.FixedRooms[r];
		const TArray<ScrubbyMapGenInternal::FDoorApproachCandidate> AllSlots = ScrubbyMapGenInternal::BuildDoorApproachesForRoom(
			FixedDef,
			FixedDef.FixedGridOrigin,
			OutLayout.GridWidthCells,
			OutLayout.GridHeightCells,
			true,
			true);

		// Main entrance can lie on grid edge Y=0 (OutsideCell = (X, -1)), so check MainEntrance slots directly too.
		for (const FScrubbyDoorSlotSpec& Slot : FixedDef.DoorSlots)
		{
			if (!Slot.bIsMainEntrance)
			{
				continue;
			}

			const int32 SideLength = (Slot.Side == EScrubbyCardinalDir::North || Slot.Side == EScrubbyCardinalDir::South)
				? FixedDef.SizeCells.X
				: FixedDef.SizeCells.Y;
			const int32 Offset = (Slot.OffsetAlongSide >= 0)
				? FMath::Clamp(Slot.OffsetAlongSide, 0, FMath::Max(0, SideLength - 1))
				: (SideLength / 2);

			FIntPoint RoomCell = FixedDef.FixedGridOrigin;
			switch (Slot.Side)
			{
			case EScrubbyCardinalDir::North:
				RoomCell = FIntPoint(FixedDef.FixedGridOrigin.X + Offset, FixedDef.FixedGridOrigin.Y + FixedDef.SizeCells.Y - 1);
				break;
			case EScrubbyCardinalDir::South:
				RoomCell = FIntPoint(FixedDef.FixedGridOrigin.X + Offset, FixedDef.FixedGridOrigin.Y);
				break;
			case EScrubbyCardinalDir::East:
				RoomCell = FIntPoint(FixedDef.FixedGridOrigin.X + FixedDef.SizeCells.X - 1, FixedDef.FixedGridOrigin.Y + Offset);
				break;
			case EScrubbyCardinalDir::West:
			default:
				RoomCell = FIntPoint(FixedDef.FixedGridOrigin.X, FixedDef.FixedGridOrigin.Y + Offset);
				break;
			}

			const FIntPoint Delta = DirToDelta(Slot.Side);
			FScrubbyDoorwayPlacement MainDoor;
			MainDoor.RoomIndex = r;
			MainDoor.RoomId = FixedDef.RoomId;
			MainDoor.RoomCell = RoomCell;
			MainDoor.OutsideCell = RoomCell + Delta;
			MainDoor.DirectionFromRoom = Slot.Side;
			MainDoor.bIsMainEntrance = true;
			MainDoor.ElevationDeltaCm = -FixedDef.ElevationCm;
			ScrubbyMapGenInternal::AddDoorwayUnique(OutLayout, MainDoor);

			if (!bFoundMainEntrance)
			{
				OutLayout.MainEntranceLocalAnchor = GridCellToLocalCenter(RoomCell, OutLayout.CellSizeCm, FixedDef.ElevationCm)
					+ FVector(Delta.Y, Delta.X, 0.0f) * (0.5f * OutLayout.CellSizeCm);
				bFoundMainEntrance = true;
			}
		}

		for (const ScrubbyMapGenInternal::FDoorApproachCandidate& Cand : AllSlots)
		{
			int32 OtherRoomIdx = INDEX_NONE;
			if (GetRoomIndexAtCell(OutLayout, Cand.OutsideCell, OtherRoomIdx) && OtherRoomIdx != r)
			{
				FScrubbyDoorwayPlacement Passage;
				Passage.RoomIndex = r;
				Passage.RoomId = FixedDef.RoomId;
				Passage.RoomCell = Cand.RoomCell;
				Passage.OutsideCell = Cand.OutsideCell;
				Passage.DirectionFromRoom = Cand.Direction;
				Passage.bIsInternalPassage = true;
				Passage.ElevationDeltaCm = OutLayout.PlacedRooms[OtherRoomIdx].ElevationCm - FixedDef.ElevationCm;
				ScrubbyMapGenInternal::AddDoorwayUnique(OutLayout, Passage);

				const int32 Lo = FMath::Min(r, OtherRoomIdx);
				const int32 Hi = FMath::Max(r, OtherRoomIdx);
				const uint64 Key = (static_cast<uint64>(Lo) << 32) | static_cast<uint32>(Hi);
				if (!InternalPairSet.Contains(Key))
				{
					InternalPairSet.Add(Key);
					FScrubbyGraphEdge Edge;
					Edge.NodeA = Lo;
					Edge.NodeB = Hi;
					Edge.Distance = static_cast<float>(FVector2D::Distance(OutLayout.PlacedRooms[Lo].CenterGrid, OutLayout.PlacedRooms[Hi].CenterGrid));
					Edge.bIsInternalStructuralEdge = true;
					Edge.bIsMSTEdge = true;
					InternalStructuralEdges.Add(Edge);
				}
			}
		}
	}

	// Step 2: Select Required + weighted Optional rooms, then place largest-area first
	// Retry placement deterministically up to MaxRoomPlacementAttempts if an earlier greedy pick blocks later rooms.
	TArray<FScrubbyMapRoomDefinition> RoomsToPlace;
	const FScrubbyMapGenLayout FixedBaseLayout = OutLayout;
	const int32 MaxPlacementAttempts = FMath::Clamp(Params.MaxRoomPlacementAttempts, 1, 64);
	bool bAllRandomRoomsPlaced = false;
	FString LastPlacementFailure;

	for (int32 PlaceAttempt = 0; PlaceAttempt < MaxPlacementAttempts; ++PlaceAttempt)
	{
		OutLayout = FixedBaseLayout;
		RoomsToPlace = Params.RequiredRandomRooms;

		if (Params.OptionalRoomCount > 0 && Params.OptionalRoomPool.Num() > 0)
		{
			TArray<FScrubbyMapRoomDefinition> Pool = Params.OptionalRoomPool;
			const int32 TargetPicks = FMath::Min(Params.OptionalRoomCount, Pool.Num());
			for (int32 Pick = 0; Pick < TargetPicks; ++Pick)
			{
				float TotalWeight = 0.0f;
				for (const FScrubbyMapRoomDefinition& Cand : Pool)
				{
					TotalWeight += FMath::Max(0.01f, Cand.OptionalPoolWeight);
				}
				float Roll = Stream.FRandRange(0.0f, TotalWeight);
				int32 ChosenIdx = 0;
				for (int32 i = 0; i < Pool.Num(); ++i)
				{
					Roll -= FMath::Max(0.01f, Pool[i].OptionalPoolWeight);
					if (Roll <= 0.0f || i == Pool.Num() - 1)
					{
						ChosenIdx = i;
						break;
					}
				}
				RoomsToPlace.Add(Pool[ChosenIdx]);
				Pool.RemoveAtSwap(ChosenIdx);
			}
		}

		// Sort largest area first for highest packing success
		RoomsToPlace.Sort([](const FScrubbyMapRoomDefinition& A, const FScrubbyMapRoomDefinition& B)
		{
			const int32 AreaA = A.SizeCells.X * A.SizeCells.Y;
			const int32 AreaB = B.SizeCells.X * B.SizeCells.Y;
			if (AreaA != AreaB)
			{
				return AreaA > AreaB;
			}
			return A.RoomId.LexicalLess(B.RoomId);
		});

		bool bAttemptPlacedAll = true;
		for (const FScrubbyMapRoomDefinition& RawRoomDef : RoomsToPlace)
		{
			struct FCandidatePlacement
			{
				FIntPoint Origin;
				int32 RotSteps = 0;
				FScrubbyMapRoomDefinition EffectiveDef;
			};

			TArray<FCandidatePlacement> Candidates;
			const int32 MaxRotSteps = RawRoomDef.bAllow90DegreeRotation ? 4 : 1;

			for (int32 Pass = 0; Pass < 2 && Candidates.IsEmpty(); ++Pass)
			{
				const bool bRequireAllClear = (Pass == 0);
				for (int32 Rot = 0; Rot < MaxRotSteps; ++Rot)
				{
					const FScrubbyMapRoomDefinition RotDef = ScrubbyMapGenInternal::RotateDefinitionCW(RawRoomDef, Rot);
					for (int32 Y = 0; Y <= OutLayout.GridHeightCells - Params.OuterRoomPlacementMarginCells - RotDef.SizeCells.Y; ++Y)
					{
						for (int32 X = Params.OuterRoomPlacementMarginCells; X <= OutLayout.GridWidthCells - Params.OuterRoomPlacementMarginCells - RotDef.SizeCells.X; ++X)
						{
							const FIntPoint Origin(X, Y);
							if (ScrubbyMapGenInternal::DoesRoomFitAt(OutLayout, RotDef, Origin, Params, OutLayout.PlacedRooms, bRequireAllClear))
							{
								Candidates.Add({ Origin, Rot, RotDef });
							}
						}
					}
				}
			}

			if (Candidates.IsEmpty())
			{
				LastPlacementFailure = FString::Printf(TEXT("Failed to place random room '%s'"), *RawRoomDef.RoomId.ToString());
				bAttemptPlacedAll = false;
				break;
			}

			const FCandidatePlacement& Chosen = Candidates[Stream.RandRange(0, Candidates.Num() - 1)];
			ScrubbyMapGenInternal::StampRoomIntoLayout(OutLayout, Chosen.EffectiveDef, Chosen.Origin, Chosen.RotSteps);
		}

		if (bAttemptPlacedAll)
		{
			bAllRandomRoomsPlaced = true;
			break;
		}
	}

	if (!bAllRandomRoomsPlaced)
	{
		OutLayout.ValidationReport.FailureReason = LastPlacementFailure;
		return false;
	}

	// Keep an immutable parallel list of effective definitions matching PlacedRooms indices
	TArray<FScrubbyMapRoomDefinition> PlacedDefinitions;
	PlacedDefinitions.Reserve(OutLayout.PlacedRooms.Num());
	for (const FScrubbyPlacedRoom& PR : OutLayout.PlacedRooms)
	{
		if (PR.bIsFixedRoom)
		{
			for (const FScrubbyMapRoomDefinition& FDef : Params.FixedRooms)
			{
				if (FDef.RoomId == PR.RoomId)
				{
					PlacedDefinitions.Add(FDef);
					break;
				}
			}
		}
		else
		{
			for (const FScrubbyMapRoomDefinition& RDef : RoomsToPlace)
			{
				if (RDef.RoomId == PR.RoomId && PlacedDefinitions.Num() == PR.RoomIndex)
				{
					PlacedDefinitions.Add(ScrubbyMapGenInternal::RotateDefinitionCW(RDef, PR.RotationSteps90));
					break;
				}
			}
		}
	}

	if (PlacedDefinitions.Num() != OutLayout.PlacedRooms.Num())
	{
		OutLayout.ValidationReport.FailureReason = TEXT("Internal mismatch between PlacedRooms and PlacedDefinitions");
		return false;
	}

	// Step 3: Delaunay Triangulation
	TArray<FVector2D> RoomCenters;
	RoomCenters.Reserve(OutLayout.PlacedRooms.Num());
	for (const FScrubbyPlacedRoom& Room : OutLayout.PlacedRooms)
	{
		RoomCenters.Add(Room.CenterGrid);
	}
	ComputeDelaunayTriangulation(RoomCenters, OutLayout.DelaunayEdges);

	// Step 4: Prim's MST + Forced Hub Loop + 12.5% Extra Loops
	ComputeMSTAndLoops(
		OutLayout.PlacedRooms.Num(),
		OutLayout.PlacedRooms,
		OutLayout.DelaunayEdges,
		InternalStructuralEdges,
		Params,
		Stream,
		OutLayout.SelectedGraphEdges);

	// Step 4.5: Guaranteed Hub Backstage & Side Circuit (optional per Theme)
	ScrubbyMapGenInternal::PreCarveHubBackstageCircuit(Params, PlacedDefinitions, Stream, OutLayout);

	// Step 5: Door-Slot-Constrained A* Corridor Carving (shortest edges first to maximize reuse)
	TArray<FScrubbyGraphEdge> EdgesToCarve;
	for (const FScrubbyGraphEdge& Edge : OutLayout.SelectedGraphEdges)
	{
		if (!Edge.bIsInternalStructuralEdge)
		{
			EdgesToCarve.Add(Edge);
		}
	}
	EdgesToCarve.Sort([](const FScrubbyGraphEdge& A, const FScrubbyGraphEdge& B)
	{
		return A.Distance < B.Distance;
	});

	for (const FScrubbyGraphEdge& Edge : EdgesToCarve)
	{
		const TArray<ScrubbyMapGenInternal::FDoorApproachCandidate> ApproachesA = ScrubbyMapGenInternal::BuildDoorApproachesForRoom(
			PlacedDefinitions[Edge.NodeA],
			OutLayout.PlacedRooms[Edge.NodeA].GridOrigin,
			OutLayout.GridWidthCells,
			OutLayout.GridHeightCells,
			false,
			false);

		const TArray<ScrubbyMapGenInternal::FDoorApproachCandidate> ApproachesB = ScrubbyMapGenInternal::BuildDoorApproachesForRoom(
			PlacedDefinitions[Edge.NodeB],
			OutLayout.PlacedRooms[Edge.NodeB].GridOrigin,
			OutLayout.GridWidthCells,
			OutLayout.GridHeightCells,
			false,
			false);

		struct FApproachPair
		{
			int32 IndexA = 0;
			int32 IndexB = 0;
			int32 Score = INT32_MAX;
		};
		TArray<FApproachPair> Pairs;

		for (int32 i = 0; i < ApproachesA.Num(); ++i)
		{
			const EScrubbyMapCellType TypeA = OutLayout.Cells[OutLayout.ToIndex(ApproachesA[i].OutsideCell)];
			if (TypeA == EScrubbyMapCellType::FixedRoom || TypeA == EScrubbyMapCellType::RandomRoom)
			{
				continue;
			}

			for (int32 j = 0; j < ApproachesB.Num(); ++j)
			{
				const EScrubbyMapCellType TypeB = OutLayout.Cells[OutLayout.ToIndex(ApproachesB[j].OutsideCell)];
				if (TypeB == EScrubbyMapCellType::FixedRoom || TypeB == EScrubbyMapCellType::RandomRoom)
				{
					continue;
				}

				int32 Score = FMath::Abs(ApproachesA[i].OutsideCell.X - ApproachesB[j].OutsideCell.X)
					+ FMath::Abs(ApproachesA[i].OutsideCell.Y - ApproachesB[j].OutsideCell.Y);

				if (TypeA == EScrubbyMapCellType::Corridor)
				{
					Score -= 2;
				}
				if (TypeB == EScrubbyMapCellType::Corridor)
				{
					Score -= 2;
				}

				Pairs.Add({ i, j, Score });
			}
		}

		Pairs.Sort([](const FApproachPair& A, const FApproachPair& B) { return A.Score < B.Score; });

		bool bCarved = false;
		TArray<FIntPoint> ChosenPath;
		ScrubbyMapGenInternal::FDoorApproachCandidate ChosenA;
		ScrubbyMapGenInternal::FDoorApproachCandidate ChosenB;

		const int32 MaxPairChecks = FMath::Min(Pairs.Num(), 8);
		for (int32 p = 0; p < MaxPairChecks; ++p)
		{
			const ScrubbyMapGenInternal::FDoorApproachCandidate& CandA = ApproachesA[Pairs[p].IndexA];
			const ScrubbyMapGenInternal::FDoorApproachCandidate& CandB = ApproachesB[Pairs[p].IndexB];

			if (ScrubbyMapGenInternal::FindCorridorPathAStar(OutLayout, CandA.OutsideCell, CandB.OutsideCell, Params, ChosenPath))
			{
				ChosenA = CandA;
				ChosenB = CandB;
				bCarved = true;
				break;
			}
		}

		if (!bCarved)
		{
			OutLayout.ValidationReport.FailureReason = FString::Printf(
				TEXT("A* failed to connect '%s' and '%s'"),
				*OutLayout.PlacedRooms[Edge.NodeA].RoomId.ToString(),
				*OutLayout.PlacedRooms[Edge.NodeB].RoomId.ToString());
			return false;
		}

		for (const FIntPoint& Cell : ChosenPath)
		{
			OutLayout.Cells[OutLayout.ToIndex(Cell)] = EScrubbyMapCellType::Corridor;
		}

		FScrubbyDoorwayPlacement DoorA;
		DoorA.RoomIndex = Edge.NodeA;
		DoorA.RoomId = OutLayout.PlacedRooms[Edge.NodeA].RoomId;
		DoorA.RoomCell = ChosenA.RoomCell;
		DoorA.OutsideCell = ChosenA.OutsideCell;
		DoorA.DirectionFromRoom = ChosenA.Direction;
		DoorA.ElevationDeltaCm = -OutLayout.PlacedRooms[Edge.NodeA].ElevationCm;
		ScrubbyMapGenInternal::AddDoorwayUnique(OutLayout, DoorA);

		FScrubbyDoorwayPlacement DoorB;
		DoorB.RoomIndex = Edge.NodeB;
		DoorB.RoomId = OutLayout.PlacedRooms[Edge.NodeB].RoomId;
		DoorB.RoomCell = ChosenB.RoomCell;
		DoorB.OutsideCell = ChosenB.OutsideCell;
		DoorB.DirectionFromRoom = ChosenB.Direction;
		DoorB.ElevationDeltaCm = -OutLayout.PlacedRooms[Edge.NodeB].ElevationCm;
		ScrubbyMapGenInternal::AddDoorwayUnique(OutLayout, DoorB);
	}

	// Step 6: Topology Classification, Segment Naming (09-A...), and Validation
	ScrubbyMapGenInternal::ClassifyAndSegmentCorridors(OutLayout, OutLayout.CellSizeCm);
	ValidateLayout(Params, OutLayout);
	if (!OutLayout.ValidationReport.bPassed)
	{
		return false;
	}

	// Step 7: Corridor Props & Exterior Windows (only generated for validated layouts)
	ScrubbyMapGenInternal::GenerateCorridorPropPlacements(Params, Stream, OutLayout);
	ScrubbyMapGenInternal::GenerateCorridorWindows(Params, OutLayout);
	return true;
}

bool FScrubbyMapGenAlgorithm::GenerateValidatedLayout(
	const FScrubbyMapGenSolverParams& Params,
	int32 RequestedSeed,
	FScrubbyMapGenLayout& OutLayout)
{
	const int32 BaseSeed = (RequestedSeed != 0) ? RequestedSeed : 2026;
	const int32 MaxRetries = FMath::Max(1, Params.MaxSeedRetries);

	FScrubbyMapGenLayout LastAttempt;
	for (int32 Attempt = 0; Attempt < MaxRetries; ++Attempt)
	{
		const int32 CandidateSeed = BaseSeed + Attempt;
		if (GenerateSingleAttempt(Params, CandidateSeed, OutLayout))
		{
			OutLayout.ValidationReport.RequestedSeed = BaseSeed;
			OutLayout.ValidationReport.ResolvedSeed = CandidateSeed;
			OutLayout.ValidationReport.AttemptsUsed = Attempt + 1;
			return true;
		}

		if (Attempt == MaxRetries - 1)
		{
			LastAttempt = MoveTemp(OutLayout);
		}
	}

	OutLayout = MoveTemp(LastAttempt);
	OutLayout.ValidationReport.RequestedSeed = BaseSeed;
	OutLayout.ValidationReport.AttemptsUsed = MaxRetries;
	return false;
}
