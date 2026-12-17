// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/MapGen/ScrubbyMapThemeDataAsset.h"
#include "Systems/MapGen/ScrubbyRoomPrefabBase.h"

UScrubbyMapThemeDataAsset::UScrubbyMapThemeDataAsset()
{
	FillAbandonedTheatreDefaults(this);
}

FPrimaryAssetId UScrubbyMapThemeDataAsset::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("ScrubbyMapTheme"), GetFName());
}

void UScrubbyMapThemeDataAsset::PopulateAbandonedTheatreDefaults()
{
#if WITH_EDITOR
	Modify();
#endif
	FillAbandonedTheatreDefaults(this);
}

void UScrubbyMapThemeDataAsset::FillAbandonedTheatreDefaults(UScrubbyMapThemeDataAsset* TargetTheme)
{
	if (!TargetTheme)
	{
		return;
	}

	TargetTheme->ThemeId = TEXT("AbandonedTheatre");
	TargetTheme->ThemeDisplayName = NSLOCTEXT("ScrubbyMapGen", "TheatreName", "Abandoned Theatre");

	// Spacious 76 x 52 m area (38 x 26 cells at 200 cm) matching Stage_1 proportions
	TargetTheme->GridWidthCells = 38;
	TargetTheme->GridHeightCells = 26;
	TargetTheme->CellSizeCm = 200.0f;
	TargetTheme->WallHeightCm = 360.0f;
	TargetTheme->WallThicknessCm = 25.0f;
	TargetTheme->FloorThicknessCm = 24.0f;
	TargetTheme->CeilingThicknessCm = 24.0f;
	TargetTheme->DoorOpeningWidthCm = 140.0f;
	TargetTheme->DoorOpeningHeightCm = 240.0f;

	TargetTheme->MinRoomSpacingCells = 3;
	TargetTheme->MinFixedRoomSpacingCells = 4;
	TargetTheme->OuterRoomPlacementMarginCells = 1;
	TargetTheme->bForceHubLoopEdge = true;
	TargetTheme->bCarveHubBackstageCircuit = true;
	TargetTheme->ExtraLoopEdgeChance = 0.125f;
	TargetTheme->EmptyCellCarveCost = 3.0f;
	TargetTheme->ExistingCorridorCost = 1.0f;
	TargetTheme->CorridorTurnPenalty = 0.6f;
	TargetTheme->CorridorClump2x2Penalty = 2.5f;
	TargetTheme->MaxRoomPlacementAttempts = 200;
	TargetTheme->MaxSeedRetries = 64;
	TargetTheme->BaseOptionalRoomCount = 0;
	TargetTheme->MinClearWalkwayWidthCm = 120.0f;

	TargetTheme->ValidationRules.bRequireAllRoomsReachable = true;
	TargetTheme->ValidationRules.MinHubLoops = 1;
	TargetTheme->ValidationRules.MinCorridorCells = 26;
	TargetTheme->ValidationRules.MaxDeadEnds = 3;
	TargetTheme->ValidationRules.MinMaxWalkDistanceMeters = 0.0f;
	TargetTheme->ValidationRules.MaxWalkDistanceMeters = 0.0f;

	TargetTheme->FixedRooms.Reset();
	TargetTheme->RequiredRandomRooms.Reset();

	auto MakeSlot = [](EScrubbyCardinalDir Side, int32 Offset, bool bAnyCell, bool bInternal, bool bMainEntrance) -> FScrubbyDoorSlotSpec
	{
		FScrubbyDoorSlotSpec Spec;
		Spec.Side = Side;
		Spec.OffsetAlongSide = Offset;
		Spec.bAllowAnyCellOnSide = bAnyCell;
		Spec.bIsInternalPassage = bInternal;
		Spec.bIsMainEntrance = bMainEntrance;
		return Spec;
	};

	// 01 · Foyer / Ticket Counter (36 x 8 m -> 18 x 4 cells, centered at X=10..27, Y=0..3)
	{
		FScrubbyMapRoomDefinition Foyer;
		Foyer.RoomId = TEXT("Foyer");
		Foyer.RoomCode = TEXT("01");
		Foyer.DisplayName = NSLOCTEXT("ScrubbyMapGen", "Room_Foyer", "THEATER LOBBY");
		Foyer.RoleTags = { TEXT("Room.Start"), TEXT("Room.Fixed") };
		Foyer.SizeCells = FIntPoint(18, 4);
		Foyer.bIsFixedRoom = true;
		Foyer.FixedGridOrigin = FIntPoint(10, 0);
		Foyer.ElevationCm = 0.0f;
		Foyer.bIsStartRoom = true;
		Foyer.bAllow90DegreeRotation = false;
		Foyer.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::South, 8, false, false, true)); // Main Entrance (Bus/Van anchor)
		Foyer.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::North, 8, false, true, false)); // Double doors -> Auditorium
		Foyer.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::North, 9, false, true, false));
		Foyer.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::North, 3, false, false, false)); // X=13 corridor exit
		Foyer.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::North, 14, false, false, false)); // X=24 corridor exit
		Foyer.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::West, 2, false, false, false));
		Foyer.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::East, 2, false, false, false));
		TargetTheme->FixedRooms.Add(Foyer);
	}

	// 02 · Auditorium / 60 Seats (20 x 18 m -> 10 x 9 cells, centered at X=14..23, Y=4..12)
	{
		FScrubbyMapRoomDefinition Auditorium;
		Auditorium.RoomId = TEXT("Auditorium");
		Auditorium.RoomCode = TEXT("02");
		Auditorium.DisplayName = NSLOCTEXT("ScrubbyMapGen", "Room_Auditorium", "AUDITORIUM");
		Auditorium.RoleTags = { TEXT("Room.Hub"), TEXT("Room.Fixed") };
		Auditorium.SizeCells = FIntPoint(10, 9);
		Auditorium.bIsFixedRoom = true;
		Auditorium.FixedGridOrigin = FIntPoint(14, 4);
		Auditorium.ElevationCm = 0.0f;
		Auditorium.bIsHubRoom = true;
		Auditorium.bAllow90DegreeRotation = false;
		Auditorium.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::South, 4, false, true, false)); // Double doors <- Foyer
		Auditorium.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::South, 5, false, true, false));
		Auditorium.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::North, -1, true, true, false)); // Open front to Stage
		Auditorium.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::West, 4, false, false, false)); // Side aisle doors (Y=8)
		Auditorium.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::East, 4, false, false, false));
		TargetTheme->FixedRooms.Add(Auditorium);
	}

	// 03 · Stage (20 x 8 m -> 10 x 4 cells, elevated +0.60 m, X=14..23, Y=13..16)
	{
		FScrubbyMapRoomDefinition Stage;
		Stage.RoomId = TEXT("Stage");
		Stage.RoomCode = TEXT("03");
		Stage.DisplayName = NSLOCTEXT("ScrubbyMapGen", "Room_Stage", "STAGE");
		Stage.RoleTags = { TEXT("Room.Stage"), TEXT("Room.Fixed") };
		Stage.SizeCells = FIntPoint(10, 4);
		Stage.bIsFixedRoom = true;
		Stage.FixedGridOrigin = FIntPoint(14, 13);
		Stage.ElevationCm = 60.0f;
		Stage.bAllow90DegreeRotation = false;
		Stage.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::South, -1, true, true, false)); // Faces Auditorium
		Stage.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::North, 2, false, false, false)); // Backstage X=16
		Stage.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::North, 7, false, false, false)); // Backstage X=21
		Stage.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::West, 2, false, false, false));
		Stage.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::East, 2, false, false, false));
		TargetTheme->FixedRooms.Add(Stage);
	}

	// 6 Random Unrotated Prefab Rooms (GDD Section 13 table)
	// 05 · Prop / Scenery Storage (6 x 8 m -> 3 x 4 cells; doors: Top, Bottom, Right)
	{
		FScrubbyMapRoomDefinition PropStorage;
		PropStorage.RoomId = TEXT("PropStorage");
		PropStorage.RoomCode = TEXT("05");
		PropStorage.DisplayName = NSLOCTEXT("ScrubbyMapGen", "Room_PropStorage", "PROP STORAGE");
		PropStorage.SizeCells = FIntPoint(3, 4);
		PropStorage.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::North, -1, false, false, false));
		PropStorage.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::South, -1, false, false, false));
		PropStorage.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::East, -1, false, false, false));
		TargetTheme->RequiredRandomRooms.Add(PropStorage);
	}

	// 06 · Puppet Storage (6 x 6 m -> 3 x 3 cells; doors: Right, Bottom; Puppet starts here)
	{
		FScrubbyMapRoomDefinition PuppetStorage;
		PuppetStorage.RoomId = TEXT("PuppetStorage");
		PuppetStorage.RoomCode = TEXT("06");
		PuppetStorage.DisplayName = NSLOCTEXT("ScrubbyMapGen", "Room_PuppetStorage", "PUPPET STORAGE");
		PuppetStorage.RoleTags = { TEXT("Room.GhostSpawn.Puppet") };
		PuppetStorage.SizeCells = FIntPoint(3, 3);
		PuppetStorage.bIsPuppetSpawnRoom = true;
		PuppetStorage.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::East, -1, false, false, false));
		PuppetStorage.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::South, -1, false, false, false));
		TargetTheme->RequiredRandomRooms.Add(PuppetStorage);
	}

	// 07 · Restroom + Janitor Store (6 x 4 m -> 3 x 2 cells; doors: Top, Right)
	{
		FScrubbyMapRoomDefinition Restroom;
		Restroom.RoomId = TEXT("RestroomJanitor");
		Restroom.RoomCode = TEXT("07");
		Restroom.DisplayName = NSLOCTEXT("ScrubbyMapGen", "Room_Restroom", "RESTROOM & JANITOR");
		Restroom.SizeCells = FIntPoint(3, 2);
		Restroom.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::North, -1, false, false, false));
		Restroom.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::East, -1, false, false, false));
		TargetTheme->RequiredRandomRooms.Add(Restroom);
	}

	// 04 · Dressing Room (4 x 6 m -> 2 x 3 cells; doors: Left, Bottom)
	{
		FScrubbyMapRoomDefinition DressingRoom;
		DressingRoom.RoomId = TEXT("DressingRoom");
		DressingRoom.RoomCode = TEXT("04");
		DressingRoom.DisplayName = NSLOCTEXT("ScrubbyMapGen", "Room_Dressing", "DRESSING ROOM");
		DressingRoom.SizeCells = FIntPoint(2, 3);
		DressingRoom.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::West, -1, false, false, false));
		DressingRoom.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::South, -1, false, false, false));
		TargetTheme->RequiredRandomRooms.Add(DressingRoom);
	}

	// 04 · Costume Room (4 x 4 m -> 2 x 2 cells; doors: Left, Right)
	{
		FScrubbyMapRoomDefinition CostumeRoom;
		CostumeRoom.RoomId = TEXT("CostumeRoom");
		CostumeRoom.RoomCode = TEXT("04");
		CostumeRoom.DisplayName = NSLOCTEXT("ScrubbyMapGen", "Room_Costume", "COSTUME ROOM");
		CostumeRoom.SizeCells = FIntPoint(2, 2);
		CostumeRoom.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::West, -1, false, false, false));
		CostumeRoom.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::East, -1, false, false, false));
		TargetTheme->RequiredRandomRooms.Add(CostumeRoom);
	}

	// 08 · Sound Control (4 x 6 m -> 2 x 3 cells; doors: Right, Top)
	{
		FScrubbyMapRoomDefinition SoundControl;
		SoundControl.RoomId = TEXT("SoundControl");
		SoundControl.RoomCode = TEXT("08");
		SoundControl.DisplayName = NSLOCTEXT("ScrubbyMapGen", "Room_SoundControl", "SOUND CONTROL");
		SoundControl.SizeCells = FIntPoint(2, 3);
		SoundControl.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::East, -1, false, false, false));
		SoundControl.DoorSlots.Add(MakeSlot(EScrubbyCardinalDir::North, -1, false, false, false));
		TargetTheme->RequiredRandomRooms.Add(SoundControl);
	}

	// Default Theater materials from Content/ScrubbyBoo/Theater/Materials (gracefully ignored if missing)
	TargetTheme->FloorMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/ScrubbyBoo/Theater/Materials/MI_Theater_383430.MI_Theater_383430")));
	TargetTheme->WallMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/ScrubbyBoo/Theater/Materials/MI_Theater_5c574f.MI_Theater_5c574f")));
	TargetTheme->CeilingMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/ScrubbyBoo/Theater/Materials/MI_Theater_09090b.MI_Theater_09090b")));
	TargetTheme->StageFloorMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/ScrubbyBoo/Theater/Materials/MI_Theater_85420e.MI_Theater_85420e")));
	TargetTheme->LightingAndWindows.WindowGlassMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/ScrubbyBoo/Theater/Materials/M_TheaterWindow.M_TheaterWindow")));

	// Default Difficulty Modifiers
	TargetTheme->DifficultyModifiers.Reset();
	{
		FScrubbyMapDifficultyModifier EasyMod;
		EasyMod.CleaningTaskCountMultiplier = 0.85f;
		EasyMod.BreakableCountMultiplier = 0.75f;
		EasyMod.CorridorPropChanceMultiplier = 0.8f;
		TargetTheme->DifficultyModifiers.Add(EScrubbyMissionDifficulty::Easy, EasyMod);

		FScrubbyMapDifficultyModifier NormalMod;
		TargetTheme->DifficultyModifiers.Add(EScrubbyMissionDifficulty::Normal, NormalMod);

		FScrubbyMapDifficultyModifier HardMod;
		HardMod.CleaningTaskCountMultiplier = 1.25f;
		HardMod.BreakableCountMultiplier = 1.35f;
		HardMod.CorridorPropChanceMultiplier = 1.15f;
		TargetTheme->DifficultyModifiers.Add(EScrubbyMissionDifficulty::Hard, HardMod);
	}

	// Default R.E.P.O.-style Ghost Director Rosters (Easy / Normal / Hard)
	TargetTheme->GhostDirectorConfig.DifficultyRosters.Reset();
	{
		FScrubbyGhostDifficultyRoster EasyRoster;
		EasyRoster.Tier1Count = 1;
		EasyRoster.Tier2Count = 0;
		EasyRoster.Tier3Count = 1;
		EasyRoster.IdleGraceMinSeconds = 60.0f;
		EasyRoster.IdleGraceMaxSeconds = 90.0f;
		TargetTheme->GhostDirectorConfig.DifficultyRosters.Add(EScrubbyMissionDifficulty::Easy, EasyRoster);

		FScrubbyGhostDifficultyRoster NormalRoster;
		NormalRoster.Tier1Count = 1;
		NormalRoster.Tier2Count = 1;
		NormalRoster.Tier3Count = 1;
		NormalRoster.IdleGraceMinSeconds = 30.0f;
		NormalRoster.IdleGraceMaxSeconds = 45.0f;
		TargetTheme->GhostDirectorConfig.DifficultyRosters.Add(EScrubbyMissionDifficulty::Normal, NormalRoster);

		FScrubbyGhostDifficultyRoster HardRoster;
		HardRoster.Tier1Count = 2;
		HardRoster.Tier2Count = 2;
		HardRoster.Tier3Count = 2;
		HardRoster.IdleGraceMinSeconds = 0.0f;
		HardRoster.IdleGraceMaxSeconds = 0.0f;
		TargetTheme->GhostDirectorConfig.DifficultyRosters.Add(EScrubbyMissionDifficulty::Hard, HardRoster);
	}
}

void UScrubbyMapThemeDataAsset::GatherSoftAssetPathsForAsyncLoad(TArray<FSoftObjectPath>& OutPaths) const
{
	auto AddPathIfValid = [&OutPaths](const FSoftObjectPath& Path)
	{
		if (Path.IsValid())
		{
			OutPaths.AddUnique(Path);
		}
	};

	auto GatherRoomPaths = [&AddPathIfValid](const TArray<FScrubbyMapRoomDefinition>& Rooms)
	{
		for (const FScrubbyMapRoomDefinition& Room : Rooms)
		{
			AddPathIfValid(Room.RoomPrefabClass.ToSoftObjectPath());
			AddPathIfValid(Room.FloorMaterialOverride.ToSoftObjectPath());
			AddPathIfValid(Room.WallMaterialOverride.ToSoftObjectPath());
			AddPathIfValid(Room.CeilingMaterialOverride.ToSoftObjectPath());
		}
	};

	GatherRoomPaths(FixedRooms);
	GatherRoomPaths(RequiredRandomRooms);
	GatherRoomPaths(OptionalRoomPool);

	for (const FScrubbyFixedRoomPrefabEntry& Entry : FixedRoomPrefabs)
	{
		AddPathIfValid(Entry.RoomPrefabClass.ToSoftObjectPath());
	}
	for (const TSoftClassPtr<AScrubbyRoomPrefabBase>& PrefabPtr : RequiredRoomPrefabs)
	{
		AddPathIfValid(PrefabPtr.ToSoftObjectPath());
	}
	for (const TSoftClassPtr<AScrubbyRoomPrefabBase>& PrefabPtr : OptionalRoomPrefabPool)
	{
		AddPathIfValid(PrefabPtr.ToSoftObjectPath());
	}

	for (const FScrubbyCorridorPropRule& Rule : CorridorPropRules)
	{
		AddPathIfValid(Rule.PropMesh.ToSoftObjectPath());
		AddPathIfValid(Rule.PropActorClass.ToSoftObjectPath());
	}

	AddPathIfValid(Atmosphere.BackgroundAmbienceSound.ToSoftObjectPath());
	AddPathIfValid(LightingAndWindows.WindowGlassMaterial.ToSoftObjectPath());
	AddPathIfValid(FloorMesh.ToSoftObjectPath());
	AddPathIfValid(CeilingMesh.ToSoftObjectPath());
	AddPathIfValid(WallMesh.ToSoftObjectPath());
	AddPathIfValid(CornerPillarMesh.ToSoftObjectPath());
	AddPathIfValid(StepMesh.ToSoftObjectPath());
	AddPathIfValid(FloorMaterial.ToSoftObjectPath());
	AddPathIfValid(CeilingMaterial.ToSoftObjectPath());
	AddPathIfValid(WallMaterial.ToSoftObjectPath());
	AddPathIfValid(StageFloorMaterial.ToSoftObjectPath());
	AddPathIfValid(DoorActorClass.ToSoftObjectPath());
	AddPathIfValid(MainEntranceDoorActorClass.ToSoftObjectPath());

	for (const FScrubbyGhostPoolEntry& PoolEntry : GhostDirectorConfig.TierGhostPool)
	{
		AddPathIfValid(PoolEntry.GhostClass.ToSoftObjectPath());
	}
	for (const FScrubbyGhostSwarmPack& SwarmPack : GhostDirectorConfig.Tier3SwarmPacks)
	{
		AddPathIfValid(SwarmPack.SwarmMemberClass.ToSoftObjectPath());
	}

	for (const TSoftClassPtr<AActor>& ClassPtr : StainClasses)
	{
		AddPathIfValid(ClassPtr.ToSoftObjectPath());
	}
	for (const TSoftClassPtr<AActor>& ClassPtr : CobwebClasses)
	{
		AddPathIfValid(ClassPtr.ToSoftObjectPath());
	}
	for (const TSoftClassPtr<AActor>& ClassPtr : GarbageClasses)
	{
		AddPathIfValid(ClassPtr.ToSoftObjectPath());
	}
	for (const TSoftClassPtr<AActor>& ClassPtr : BreakableCollectibleClasses)
	{
		AddPathIfValid(ClassPtr.ToSoftObjectPath());
	}
}

void UScrubbyMapThemeDataAsset::LoadRoomPrefabClassesSynchronous() const
{
	for (const FScrubbyFixedRoomPrefabEntry& Entry : FixedRoomPrefabs)
	{
		if (!Entry.RoomPrefabClass.IsNull())
		{
			Entry.RoomPrefabClass.LoadSynchronous();
		}
	}
	for (const TSoftClassPtr<AScrubbyRoomPrefabBase>& PrefabPtr : RequiredRoomPrefabs)
	{
		if (!PrefabPtr.IsNull())
		{
			PrefabPtr.LoadSynchronous();
		}
	}
	for (const TSoftClassPtr<AScrubbyRoomPrefabBase>& PrefabPtr : OptionalRoomPrefabPool)
	{
		if (!PrefabPtr.IsNull())
		{
			PrefabPtr.LoadSynchronous();
		}
	}

	auto LoadFallbackList = [](const TArray<FScrubbyMapRoomDefinition>& Rooms)
	{
		for (const FScrubbyMapRoomDefinition& Room : Rooms)
		{
			if (!Room.RoomPrefabClass.IsNull())
			{
				Room.RoomPrefabClass.LoadSynchronous();
			}
		}
	};

	LoadFallbackList(FixedRooms);
	LoadFallbackList(RequiredRandomRooms);
	LoadFallbackList(OptionalRoomPool);
}
