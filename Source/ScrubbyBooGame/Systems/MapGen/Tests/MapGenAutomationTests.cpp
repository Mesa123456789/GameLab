// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "Systems/MapGen/ScrubbyGhostSpawnDirectorComponent.h"
#include "Systems/MapGen/ScrubbyMapGenAlgorithm.h"
#include "Systems/MapGen/ScrubbyMapGenTypes.h"
#include "Systems/MapGen/ScrubbyMapThemeDataAsset.h"
#include "Systems/MapGen/ScrubbyRoomPrefabBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMapGenDelaunayAndMSTTest,
	"ScrubbyBoo.MapGen.DelaunayAndMST",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FMapGenDelaunayAndMSTTest::RunTest(const FString& Parameters)
{
	TArray<FVector2D> Points = {
		FVector2D(11.0, 1.0),
		FVector2D(10.5, 5.0),
		FVector2D(10.5, 9.5),
		FVector2D(3.0, 5.0),
		FVector2D(3.0, 10.5),
		FVector2D(17.5, 4.0),
		FVector2D(18.5, 9.0),
		FVector2D(16.0, 11.5),
		FVector2D(5.5, 2.0)
	};

	TArray<FScrubbyGraphEdge> DelaunayEdges;
	FScrubbyMapGenAlgorithm::ComputeDelaunayTriangulation(Points, DelaunayEdges);
	TestTrue(TEXT("Delaunay produced edges"), DelaunayEdges.Num() >= Points.Num());

	TSet<uint64> SeenPairs;
	for (const FScrubbyGraphEdge& Edge : DelaunayEdges)
	{
		TestTrue(TEXT("Valid NodeA"), Edge.NodeA >= 0 && Edge.NodeA < Points.Num());
		TestTrue(TEXT("Valid NodeB"), Edge.NodeB >= 0 && Edge.NodeB < Points.Num());
		TestTrue(TEXT("No self loops"), Edge.NodeA != Edge.NodeB);
		const int32 Lo = FMath::Min(Edge.NodeA, Edge.NodeB);
		const int32 Hi = FMath::Max(Edge.NodeA, Edge.NodeB);
		const uint64 Key = (static_cast<uint64>(Lo) << 32) | static_cast<uint32>(Hi);
		TestFalse(TEXT("No duplicate edges"), SeenPairs.Contains(Key));
		SeenPairs.Add(Key);
	}

	// Verify MST connects all nodes plus forced hub loop
	TArray<FScrubbyPlacedRoom> FakeRooms;
	for (int32 i = 0; i < Points.Num(); ++i)
	{
		FScrubbyPlacedRoom R;
		R.RoomIndex = i;
		R.CenterGrid = Points[i];
		R.bIsStartRoom = (i == 0);
		R.bIsHubRoom = (i == 1);
		FakeRooms.Add(R);
	}

	FScrubbyMapGenSolverParams Params = FScrubbyMapGenSolverParams::MakeAbandonedTheatreDefaultParams();
	FRandomStream Stream(2026);
	TArray<FScrubbyGraphEdge> Selected;
	FScrubbyMapGenAlgorithm::ComputeMSTAndLoops(Points.Num(), FakeRooms, DelaunayEdges, {}, Params, Stream, Selected);

	int32 MSTCount = 0;
	int32 ForcedHubCount = 0;
	for (const FScrubbyGraphEdge& Edge : Selected)
	{
		if (Edge.bIsMSTEdge)
		{
			++MSTCount;
		}
		if (Edge.bIsForcedHubLoopEdge)
		{
			++ForcedHubCount;
		}
	}

	TestEqual(TEXT("Prim MST has N-1 spanning edges"), MSTCount, Points.Num() - 1);
	TestEqual(TEXT("Forced Hub Loop edge added"), ForcedHubCount, 1);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMapGenDeterminismTest,
	"ScrubbyBoo.MapGen.AbandonedTheatreDeterminism",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FMapGenDeterminismTest::RunTest(const FString& Parameters)
{
	const FScrubbyMapGenSolverParams Params = FScrubbyMapGenSolverParams::MakeAbandonedTheatreDefaultParams();
	const int32 ReferenceSeeds[3] = { 2026, 9945, 17864 };

	for (int32 Seed : ReferenceSeeds)
	{
		FScrubbyMapGenLayout LayoutA;
		FScrubbyMapGenLayout LayoutB;
		const bool bOkA = FScrubbyMapGenAlgorithm::GenerateValidatedLayout(Params, Seed, LayoutA);
		const bool bOkB = FScrubbyMapGenAlgorithm::GenerateValidatedLayout(Params, Seed, LayoutB);

		TestTrue(FString::Printf(TEXT("Seed %d layout A validated (%s)"), Seed, *LayoutA.ValidationReport.FailureReason), bOkA);
		TestTrue(FString::Printf(TEXT("Seed %d layout B validated (%s)"), Seed, *LayoutB.ValidationReport.FailureReason), bOkB);
		TestEqual(TEXT("ResolvedSeed matches"), LayoutA.ValidationReport.ResolvedSeed, LayoutB.ValidationReport.ResolvedSeed);
		TestEqual(TEXT("Cells count matches"), LayoutA.Cells.Num(), LayoutB.Cells.Num());
		TestEqual(TEXT("Doorways count matches"), LayoutA.Doorways.Num(), LayoutB.Doorways.Num());
		TestEqual(TEXT("CorridorSegments count matches"), LayoutA.CorridorSegments.Num(), LayoutB.CorridorSegments.Num());
		TestTrue(TEXT("MainEntranceLocalAnchor matches"), LayoutA.MainEntranceLocalAnchor.Equals(LayoutB.MainEntranceLocalAnchor, 0.01));

		for (int32 i = 0; i < LayoutA.Cells.Num(); ++i)
		{
			if (LayoutA.Cells[i] != LayoutB.Cells[i])
			{
				AddError(FString::Printf(TEXT("Seed %d cell %d mismatch"), Seed, i));
				return false;
			}
		}

		for (int32 i = 0; i < LayoutA.PlacedRooms.Num(); ++i)
		{
			TestEqual(TEXT("PlacedRoom GridOrigin matches"), LayoutA.PlacedRooms[i].GridOrigin, LayoutB.PlacedRooms[i].GridOrigin);
			TestEqual(TEXT("PlacedRoom SizeCells matches"), LayoutA.PlacedRooms[i].SizeCells, LayoutB.PlacedRooms[i].SizeCells);
		}

		for (int32 i = 0; i < LayoutA.CorridorSegments.Num(); ++i)
		{
			TestEqual(TEXT("Corridor segment name matches"), LayoutA.CorridorSegments[i].CorridorName, LayoutB.CorridorSegments[i].CorridorName);
			TestEqual(TEXT("Corridor segment length matches"), LayoutA.CorridorSegments[i].LengthCells, LayoutB.CorridorSegments[i].LengthCells);
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMapGenValidationBatchTest,
	"ScrubbyBoo.MapGen.ValidationBatch25Seeds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FMapGenValidationBatchTest::RunTest(const FString& Parameters)
{
	FScrubbyMapGenSolverParams Params = FScrubbyMapGenSolverParams::MakeAbandonedTheatreDefaultParams();

	// Add a sample corridor prop rule to validate clear-walkway >= 120 cm
	FScrubbyCorridorPropRule DeadEndChest;
	DeadEndChest.PropId = TEXT("DeadEndChest");
	DeadEndChest.TargetCellKind = EScrubbyCorridorCellKind::DeadEnd;
	DeadEndChest.FootprintDepthFromWallCm = 65.0f;
	DeadEndChest.SpawnChance = 1.0f;
	DeadEndChest.MaxInstances = 3;
	Params.CorridorPropRules.Add(DeadEndChest);

	for (int32 Offset = 0; Offset < 25; ++Offset)
	{
		const int32 Seed = 2026 + Offset;
		FScrubbyMapGenLayout Layout;
		const bool bPassed = FScrubbyMapGenAlgorithm::GenerateValidatedLayout(Params, Seed, Layout);

		TestTrue(FString::Printf(TEXT("Batch seed %d passed (%s)"), Seed, *Layout.ValidationReport.FailureReason), bPassed);
		TestEqual(TEXT("Spacious 38x26 grid width"), Layout.GridWidthCells, 38);
		TestEqual(TEXT("Spacious 38x26 grid height"), Layout.GridHeightCells, 26);
		TestTrue(TEXT("Corridor windows generated"), Layout.CorridorWindows.Num() > 0);
		TestTrue(TEXT("All rooms reachable"), Layout.ValidationReport.bAllRoomsReachable);
		TestEqual(TEXT("9 total rooms placed (3 fixed + 6 random)"), Layout.PlacedRooms.Num(), 9);
		TestEqual(TEXT("All 9 rooms reachable"), Layout.ValidationReport.ReachableRoomCount, 9);
		TestTrue(TEXT("HubLoopCount >= 1"), Layout.ValidationReport.HubLoopCount >= 1);
		TestTrue(TEXT("TotalCorridorCells >= 26"), Layout.ValidationReport.TotalCorridorCells >= 26);
		TestTrue(TEXT("DeadEndCount <= 3"), Layout.ValidationReport.DeadEndCount <= 3);

		bool bFoundPuppetRoom = false;
		for (const FScrubbyPlacedRoom& Room : Layout.PlacedRooms)
		{
			if (Room.bIsPuppetSpawnRoom)
			{
				bFoundPuppetRoom = true;
			}
			TestEqual(TEXT("Theatre rooms never rotate"), Room.RotationSteps90, 0);
		}
		TestTrue(TEXT("Puppet spawn room present"), bFoundPuppetRoom);

		if (Layout.CorridorSegments.Num() > 0)
		{
			TestEqual(TEXT("First corridor named 09-A"), Layout.CorridorSegments[0].CorridorName, FString(TEXT("09-A")));
			for (int32 s = 1; s < Layout.CorridorSegments.Num(); ++s)
			{
				TestTrue(TEXT("Corridors sorted longest first"), Layout.CorridorSegments[s - 1].LengthCells >= Layout.CorridorSegments[s].LengthCells);
			}
		}

		// Verify no two rooms overlap and spacing rules hold
		for (int32 i = 0; i < Layout.PlacedRooms.Num(); ++i)
		{
			for (int32 j = i + 1; j < Layout.PlacedRooms.Num(); ++j)
			{
				const FScrubbyPlacedRoom& A = Layout.PlacedRooms[i];
				const FScrubbyPlacedRoom& B = Layout.PlacedRooms[j];
				if (A.bIsFixedRoom && B.bIsFixedRoom)
				{
					continue;
				}
				const int32 GapX = FMath::Max(A.GridOrigin.X - (B.GridOrigin.X + B.SizeCells.X), B.GridOrigin.X - (A.GridOrigin.X + A.SizeCells.X));
				const int32 GapY = FMath::Max(A.GridOrigin.Y - (B.GridOrigin.Y + B.SizeCells.Y), B.GridOrigin.Y - (A.GridOrigin.Y + A.SizeCells.Y));
				const int32 Gap = FMath::Max(GapX, GapY);
				const int32 MinReq = (A.bIsFixedRoom || B.bIsFixedRoom) ? Params.MinFixedRoomSpacingCells : Params.MinRoomSpacingCells;
				TestTrue(TEXT("Room spacing respected"), Gap >= MinReq);
			}
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMapGenMultiThemeRotationTest,
	"ScrubbyBoo.MapGen.MultiThemeAndRotation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FMapGenMultiThemeRotationTest::RunTest(const FString& Parameters)
{
	UScrubbyMapThemeDataAsset* CustomTheme = NewObject<UScrubbyMapThemeDataAsset>(GetTransientPackage());
	TestNotNull(TEXT("Created transient theme"), CustomTheme);
	if (!CustomTheme)
	{
		return false;
	}

	// Spacious 38x26 grid comfortably fits 10 rooms (3 fixed + 6 required + 1 optional)
	CustomTheme->GridWidthCells = 38;
	CustomTheme->GridHeightCells = 26;

	// Enable 90-degree rotation on a random room and add an OptionalRoomPool entry + Hard modifier
	for (FScrubbyMapRoomDefinition& Room : CustomTheme->RequiredRandomRooms)
	{
		Room.bAllow90DegreeRotation = true;
	}

	FScrubbyMapRoomDefinition BonusRoom;
	BonusRoom.RoomId = TEXT("BonusArchive");
	BonusRoom.RoomCode = TEXT("10");
	BonusRoom.DisplayName = FText::FromString(TEXT("ARCHIVE"));
	BonusRoom.SizeCells = FIntPoint(2, 2);
	BonusRoom.bAllow90DegreeRotation = true;
	BonusRoom.OptionalPoolWeight = 2.0f;
	FScrubbyDoorSlotSpec Slot;
	Slot.Side = EScrubbyCardinalDir::South;
	BonusRoom.DoorSlots.Add(Slot);
	CustomTheme->OptionalRoomPool.Add(BonusRoom);
	CustomTheme->BaseOptionalRoomCount = 0;

	FScrubbyMapDifficultyModifier HardMod;
	HardMod.ExtraOptionalRooms = 1;
	HardMod.ExtraLoopEdgeChanceOverride = 0.25f;
	CustomTheme->DifficultyModifiers.Add(EScrubbyMissionDifficulty::Hard, HardMod);

	const FScrubbyMapGenSolverParams HardParams = FScrubbyMapGenSolverParams::FromTheme(CustomTheme, EScrubbyMissionDifficulty::Hard);
	TestEqual(TEXT("Difficulty added 1 optional room"), HardParams.OptionalRoomCount, 1);
	TestEqual(TEXT("Difficulty overrode loop chance"), HardParams.ExtraLoopEdgeChance, 0.25f);

	FScrubbyMapGenLayout HardLayout;
	const bool bPassed = FScrubbyMapGenAlgorithm::GenerateValidatedLayout(HardParams, 4040, HardLayout);
	TestTrue(TEXT("Multi-theme rotated layout validated"), bPassed);
	TestEqual(TEXT("10 total rooms placed with optional pool"), HardLayout.PlacedRooms.Num(), 10);

	bool bFoundOptional = false;
	for (const FScrubbyPlacedRoom& R : HardLayout.PlacedRooms)
	{
		if (R.RoomId == TEXT("BonusArchive"))
		{
			bFoundOptional = true;
		}
	}
	TestTrue(TEXT("Optional room BonusArchive spawned on Hard"), bFoundOptional);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMapGenPrefabCDOAuthorityTest,
	"ScrubbyBoo.MapGen.PrefabCDOAuthority",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FMapGenPrefabCDOAuthorityTest::RunTest(const FString& Parameters)
{
	const AScrubbyRoomPrefabBase* BaseCDO = GetDefault<AScrubbyRoomPrefabBase>();
	TestNotNull(TEXT("AScrubbyRoomPrefabBase CDO exists"), BaseCDO);
	if (!BaseCDO)
	{
		return false;
	}

	const FScrubbyMapRoomDefinition CDODef = BaseCDO->BuildRoomDefinition();
	TestEqual(TEXT("Default CDO SizeCells is 3x3"), CDODef.SizeCells, FIntPoint(3, 3));
	TestFalse(TEXT("CDO RoomPrefabClass is populated"), CDODef.RoomPrefabClass.IsNull());

	UScrubbyMapThemeDataAsset* Theme = NewObject<UScrubbyMapThemeDataAsset>(GetTransientPackage());
	TestNotNull(TEXT("Created transient theme for CDO test"), Theme);
	if (!Theme)
	{
		return false;
	}

	// Put a deliberately mismatched fallback (1x1) with matching RoomId, then add CDO to RequiredRoomPrefabs
	FScrubbyMapRoomDefinition StaleFallback;
	StaleFallback.RoomId = CDODef.RoomId;
	StaleFallback.SizeCells = FIntPoint(1, 1);
	Theme->RequiredRandomRooms.Add(StaleFallback);
	Theme->RequiredRoomPrefabs.Add(TSoftClassPtr<AScrubbyRoomPrefabBase>(AScrubbyRoomPrefabBase::StaticClass()));

	const FScrubbyMapGenSolverParams Params = FScrubbyMapGenSolverParams::FromTheme(Theme, EScrubbyMissionDifficulty::Normal);

	int32 FoundMatches = 0;
	FIntPoint ResolvedSize = FIntPoint::ZeroValue;
	for (const FScrubbyMapRoomDefinition& R : Params.RequiredRandomRooms)
	{
		if (R.RoomId == CDODef.RoomId)
		{
			++FoundMatches;
			ResolvedSize = R.SizeCells;
		}
	}

	TestEqual(TEXT("Prefab upserted without duplicating RoomId"), FoundMatches, 1);
	TestEqual(TEXT("CDO SizeCells (3x3) overrode stale fallback (1x1)"), ResolvedSize, FIntPoint(3, 3));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMapGenGhostDirectorRosterAndSafeZoneTest,
	"ScrubbyBoo.MapGen.GhostDirectorRosterAndSafeZone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::EngineFilter)

bool FMapGenGhostDirectorRosterAndSafeZoneTest::RunTest(const FString& Parameters)
{
	UScrubbyMapThemeDataAsset* Theme = NewObject<UScrubbyMapThemeDataAsset>(GetTransientPackage());
	TestNotNull(TEXT("Created transient theme"), Theme);
	if (!Theme)
	{
		return false;
	}

	FRandomStream Stream(1337);
	UClass* TierClasses[3] = { AActor::StaticClass(), APawn::StaticClass(), ACharacter::StaticClass() };
	const EScrubbyGhostTier Tiers[3] = { EScrubbyGhostTier::Tier1, EScrubbyGhostTier::Tier2, EScrubbyGhostTier::Tier3 };
	for (int32 t = 0; t < 3; ++t)
	{
		FScrubbyGhostPoolEntry PoolEntry;
		PoolEntry.GhostClass = TierClasses[t];
		PoolEntry.Tier = Tiers[t];
		PoolEntry.MaxInstancesPerMatch = 1;
		Theme->GhostDirectorConfig.TierGhostPool.Add(PoolEntry);
	}

	// 1. Verify R.E.P.O.-adapted difficulty roster counts & no-duplicate enforcement
	const TArray<FScrubbyGhostPoolEntry> EasyRoster = UScrubbyGhostSpawnDirectorComponent::RollRosterEntries(
		Theme->GhostDirectorConfig, EScrubbyMissionDifficulty::Easy, Stream);
	const TArray<FScrubbyGhostPoolEntry> NormalRoster = UScrubbyGhostSpawnDirectorComponent::RollRosterEntries(
		Theme->GhostDirectorConfig, EScrubbyMissionDifficulty::Normal, Stream);
	const TArray<FScrubbyGhostPoolEntry> HardUniqueRoster = UScrubbyGhostSpawnDirectorComponent::RollRosterEntries(
		Theme->GhostDirectorConfig, EScrubbyMissionDifficulty::Hard, Stream);

	TestEqual(TEXT("Easy difficulty rolls 2 unique ghosts (1 T1 + 0 T2 + 1 T3)"), EasyRoster.Num(), 2);
	TestEqual(TEXT("Normal difficulty rolls 3 unique ghosts (1 T1 + 1 T2 + 1 T3)"), NormalRoster.Num(), 3);
	TestEqual(TEXT("Hard caps at 3 unique ghosts when MaxInstancesPerMatch == 1 (no duplicates)"), HardUniqueRoster.Num(), 3);

	FScrubbyGhostDirectorConfig UnlimitedCfg = Theme->GhostDirectorConfig;
	for (FScrubbyGhostPoolEntry& Entry : UnlimitedCfg.TierGhostPool)
	{
		Entry.MaxInstancesPerMatch = 0;
	}
	const TArray<FScrubbyGhostPoolEntry> HardUnlimitedRoster = UScrubbyGhostSpawnDirectorComponent::RollRosterEntries(
		UnlimitedCfg, EScrubbyMissionDifficulty::Hard, Stream);
	TestEqual(TEXT("Hard rolls all 6 slots when MaxInstancesPerMatch == 0"), HardUnlimitedRoster.Num(), 6);

	// 2. Verify Tier 3 Swarm Substitution expands the T3 slot into Pack.Count slots
	FScrubbyGhostDirectorConfig SwarmConfig = Theme->GhostDirectorConfig;
	SwarmConfig.Tier3SwarmSubstitutionChance = 1.0f;
	FScrubbyGhostSwarmPack Pack;
	Pack.PackId = TEXT("BangerTest");
	Pack.SwarmMemberClass = AActor::StaticClass();
	Pack.Count = 6;
	SwarmConfig.Tier3SwarmPacks.Add(Pack);

	const TArray<FScrubbyGhostPoolEntry> SwarmRoster = UScrubbyGhostSpawnDirectorComponent::RollRosterEntries(
		SwarmConfig, EScrubbyMissionDifficulty::Normal, Stream);
	TestEqual(TEXT("Normal + forced 6-member Tier 3 Swarm Substitution yields 8 slots (1+1+6)"), SwarmRoster.Num(), 8);

	// 3. Verify Respawn Cooldown time decay and 3x kill penalty
	FRandomStream FixedMinStream(42);
	FScrubbyGhostDirectorConfig DeterministicCooldownCfg = Theme->GhostDirectorConfig;
	DeterministicCooldownCfg.BaseRespawnCooldownMinSeconds = 100.0f;
	DeterministicCooldownCfg.BaseRespawnCooldownMaxSeconds = 100.0f;
	DeterministicCooldownCfg.MinDecayedRespawnCooldownSeconds = 2.0f;
	DeterministicCooldownCfg.RespawnDecayFullDurationSeconds = 1200.0f;
	DeterministicCooldownCfg.KillRespawnCooldownMultiplier = 3.0f;

	const float EarlyNormal = UScrubbyGhostSpawnDirectorComponent::ComputeDecayedRespawnCooldown(
		DeterministicCooldownCfg, 0.0f, FixedMinStream, false);
	const float EarlyKilled = UScrubbyGhostSpawnDirectorComponent::ComputeDecayedRespawnCooldown(
		DeterministicCooldownCfg, 0.0f, FixedMinStream, true);
	const float LateNormal = UScrubbyGhostSpawnDirectorComponent::ComputeDecayedRespawnCooldown(
		DeterministicCooldownCfg, 1200.0f, FixedMinStream, false);

	TestTrue(TEXT("Early respawn cooldown == 100s"), FMath::IsNearlyEqual(EarlyNormal, 100.0f, 0.1f));
	TestTrue(TEXT("Killed respawn cooldown triples to 300s"), FMath::IsNearlyEqual(EarlyKilled, 300.0f, 0.1f));
	TestTrue(TEXT("Late respawn cooldown decays to 2s"), FMath::IsNearlyEqual(LateNormal, 2.0f, 0.1f));

	// 4. Verify Safe-Zone Respawn excludes player's current room and adjacent rooms
	FScrubbyMapGenLayout Layout;
	const FScrubbyMapGenSolverParams Params = FScrubbyMapGenSolverParams::FromTheme(Theme, EScrubbyMissionDifficulty::Normal);
	TestTrue(TEXT("Theatre layout generated for safe-zone test"), FScrubbyMapGenAlgorithm::GenerateValidatedLayout(Params, 2026, Layout));

	// Pick room index 1 (Auditorium) and place a simulated player at its center
	const int32 OccupiedRoom = 1;
	const FVector PlayerPos = UScrubbyGhostSpawnDirectorComponent::ComputeRoomWorldCenter(Layout, FTransform::Identity, OccupiedRoom);
	const TArray<int32> SafeRooms = UScrubbyGhostSpawnDirectorComponent::GatherSafeRespawnRoomIndices(
		Layout, { PlayerPos }, FTransform::Identity);

	TestFalse(TEXT("Occupied room is excluded from safe respawn list"), SafeRooms.Contains(OccupiedRoom));
	for (const FScrubbyGraphEdge& Edge : Layout.SelectedGraphEdges)
	{
		if (Edge.NodeA == OccupiedRoom)
		{
			TestFalse(TEXT("Adjacent room B excluded from safe respawn list"), SafeRooms.Contains(Edge.NodeB));
		}
		else if (Edge.NodeB == OccupiedRoom)
		{
			TestFalse(TEXT("Adjacent room A excluded from safe respawn list"), SafeRooms.Contains(Edge.NodeA));
		}
	}

	// 5. Verify Furthest-Rooms sort order & Puppet Storage exclusion for spreading non-Puppet ghosts
	const TArray<int32> SortedNonPuppet = UScrubbyGhostSpawnDirectorComponent::GatherRoomsSortedFurthestFromAnchor(
		Layout, FVector::ZeroVector, FTransform::Identity, true);
	TestTrue(TEXT("At least 2 distinct furthest non-Puppet rooms returned"), SortedNonPuppet.Num() >= 2);
	double PrevDistSq = TNumericLimits<double>::Max();
	for (int32 RoomIdx : SortedNonPuppet)
	{
		TestFalse(TEXT("PuppetStorage excluded from non-Puppet furthest list"), Layout.PlacedRooms[RoomIdx].bIsPuppetSpawnRoom);
		const FVector RoomCenter = UScrubbyGhostSpawnDirectorComponent::ComputeRoomWorldCenter(Layout, FTransform::Identity, RoomIdx);
		const double DistSq = FVector::DistSquared2D(FVector::ZeroVector, RoomCenter);
		TestTrue(TEXT("Rooms sorted in descending distance from Bus anchor"), DistSq <= PrevDistSq + 1.0);
		PrevDistSq = DistSq;
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
