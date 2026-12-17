// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/MapGen/ScrubbyGhostSpawnDirectorComponent.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "NavigationSystem.h"
#include "ScrubbyBooGame.h"
#include "Systems/AI/ScrubbyGhostAIController.h"
#include "Systems/AI/ScrubbyGhostBehaviorBase.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/MapGen/ScrubbyMapGenAlgorithm.h"
#include "Systems/MapGen/ScrubbyMapThemeDataAsset.h"
#include "Systems/Mission/ScrubbyMissionGameState.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"

namespace ScrubbyGhostDirectorInternal
{
	static const FName DirectorOwnedActorTag(TEXT("ScrubbyMapGenOwned"));
	static constexpr float DirectorTickIntervalSeconds = 0.5f;

	static bool IsPuppetStorageRoom(const FScrubbyPlacedRoom& Room)
	{
		if (Room.bIsPuppetSpawnRoom || Room.RoomId == TEXT("PuppetStorage"))
		{
			return true;
		}
		if (Room.RoleTags.Contains(TEXT("Room.GhostSpawn.Puppet")))
		{
			return true;
		}
		return !Room.RoomPrefabClass.IsNull() && Room.RoomPrefabClass.ToString().Contains(TEXT("PuppetStorage"));
	}

	static int32 FindRoomContainingWorldPoint(
		const FScrubbyMapGenLayout& Layout,
		const FTransform& GeneratorTransform,
		const FVector& WorldPoint)
	{
		if (Layout.PlacedRooms.IsEmpty() || Layout.CellSizeCm <= 1.0f)
		{
			return INDEX_NONE;
		}

		// Invert GeneratorTransform -> LayoutRawLocal -> grid (X, Y)
		const FVector ShiftedLocal = GeneratorTransform.InverseTransformPosition(WorldPoint);
		const FVector RawLayoutLocal = ShiftedLocal + Layout.MainEntranceLocalAnchor;
		const FIntPoint GridCoord(
			FMath::FloorToInt(RawLayoutLocal.Y / Layout.CellSizeCm),
			FMath::FloorToInt(RawLayoutLocal.X / Layout.CellSizeCm));

		if (Layout.IsValidCoord(GridCoord) && Layout.CellRoomIndex.IsValidIndex(Layout.ToIndex(GridCoord)))
		{
			const int32 DirectRoomIdx = Layout.CellRoomIndex[Layout.ToIndex(GridCoord)];
			if (Layout.PlacedRooms.IsValidIndex(DirectRoomIdx))
			{
				return DirectRoomIdx;
			}
		}

		// Fallback (player in a corridor or outside walls): nearest non-start room center, or nearest room overall
		int32 BestRoom = INDEX_NONE;
		double BestDistSq = TNumericLimits<double>::Max();
		for (int32 i = 0; i < Layout.PlacedRooms.Num(); ++i)
		{
			const FVector RoomCenter = UScrubbyGhostSpawnDirectorComponent::ComputeRoomWorldCenter(Layout, GeneratorTransform, i);
			const double DistSq = FVector::DistSquared2D(WorldPoint, RoomCenter);
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				BestRoom = i;
			}
		}
		return BestRoom;
	}
}

UScrubbyGhostSpawnDirectorComponent::UScrubbyGhostSpawnDirectorComponent()
{
	SetIsReplicatedByDefault(false);
	PrimaryComponentTick.bCanEverTick = false;
}

void UScrubbyGhostSpawnDirectorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopAndClearDirector();
	Super::EndPlay(EndPlayReason);
}

void UScrubbyGhostSpawnDirectorComponent::StartDirector(
	const UScrubbyMapThemeDataAsset* Theme,
	const FScrubbyMapGenLayout& Layout,
	const FTransform& GeneratorTransform,
	EScrubbyMissionDifficulty Difficulty,
	int32 MatchSeed)
{
	StopAndClearDirector();

	AActor* OwnerActor = GetOwner();
	UWorld* World = GetWorld();
	if (!OwnerActor || !OwnerActor->HasAuthority() || !World || !World->IsGameWorld() || !Theme)
	{
		return;
	}

	CachedConfig = Theme->GhostDirectorConfig;
	CachedLayout = Layout;
	CachedGeneratorTransform = GeneratorTransform;
	CachedDifficulty = Difficulty;
	DirectorStream.Initialize(MatchSeed + 7919);

	const TArray<FScrubbyGhostPoolEntry> RolledEntries = RollRosterEntries(
		CachedConfig,
		Difficulty,
		DirectorStream);

	const FScrubbyGhostDifficultyRoster* RosterRule = CachedConfig.DifficultyRosters.Find(Difficulty);
	const float IdleMin = RosterRule ? FMath::Max(0.0f, RosterRule->IdleGraceMinSeconds) : 0.0f;
	const float IdleMax = RosterRule ? FMath::Max(IdleMin, RosterRule->IdleGraceMaxSeconds) : 0.0f;

	// Pre-assign distinct furthest rooms for non-Puppet ghosts, while pinning Puppet slots to Puppet Storage.
	TArray<int32> NonPuppetFurthestRooms = GatherRoomsSortedFurthestFromAnchor(
		CachedLayout,
		CachedGeneratorTransform.GetLocation(),
		CachedGeneratorTransform,
		true);
	if (NonPuppetFurthestRooms.IsEmpty())
	{
		NonPuppetFurthestRooms = GatherRoomsSortedFurthestFromAnchor(
			CachedLayout,
			CachedGeneratorTransform.GetLocation(),
			CachedGeneratorTransform,
			false);
	}
	int32 NextFurthestCursor = 0;

	Slots.Reserve(RolledEntries.Num());
	for (const FScrubbyGhostPoolEntry& Entry : RolledEntries)
	{
		UClass* LoadedClass = Entry.GhostClass.IsNull() ? nullptr : Entry.GhostClass.LoadSynchronous();
		if (!LoadedClass)
		{
			continue;
		}

		FDirectorSlot Slot;
		Slot.PoolEntry = Entry;
		Slot.ResolvedGhostClass = LoadedClass;
		Slot.State = EScrubbyGhostSlotState::PendingInitialSpawn;
		Slot.TimerRemaining = PickRange(CachedConfig.InitialSpawnDelayMinSeconds, CachedConfig.InitialSpawnDelayMaxSeconds);
		Slot.PendingIdleGraceDuration = PickRange(IdleMin, IdleMax);

		const int32 PreferredIdx = FindPreferredRoomIndex(Entry);
		if (PreferredIdx != INDEX_NONE)
		{
			Slot.AssignedInitialRoomIndex = PreferredIdx;
		}
		else if (NonPuppetFurthestRooms.Num() > 0)
		{
			Slot.AssignedInitialRoomIndex = NonPuppetFurthestRooms[NextFurthestCursor % NonPuppetFurthestRooms.Num()];
			++NextFurthestCursor;
		}
		else
		{
			Slot.AssignedInitialRoomIndex = 0;
		}

		Slots.Add(Slot);
	}

	bIsRunning = true;
	bExtractionEscalated = false;
	DirectorStartServerTime = World->GetTimeSeconds();
	LastNoiseReductionServerTime = -1000.0;

	// Bind global noise events (objects, footsteps, tools) for dynamic cooldown acceleration
	NoiseDelegateHandle = AScrubbyGhostCharacter::OnGlobalGhostNoiseReported.AddUObject(
		this,
		&UScrubbyGhostSpawnDirectorComponent::HandleGlobalNoiseReported);

	// Bind MissionGameState phase for Final Extraction Escalation (ReadyToExtract)
	if (AScrubbyMissionGameState* MissionGS = World->GetGameState<AScrubbyMissionGameState>())
	{
		BoundMissionGameState = MissionGS;
		MissionGS->OnMissionPhaseChanged.AddDynamic(this, &UScrubbyGhostSpawnDirectorComponent::HandleMissionPhaseChanged);
		if (MissionGS->GetMissionPhase() == EScrubbyMissionPhase::ReadyToExtract)
		{
			TriggerExtractionEscalation();
		}
	}

	World->GetTimerManager().SetTimer(
		DirectorTickTimerHandle,
		this,
		&UScrubbyGhostSpawnDirectorComponent::TickDirector,
		ScrubbyGhostDirectorInternal::DirectorTickIntervalSeconds,
		true);

	UE_LOG(
		LogScrubbyBooGame,
		Log,
		TEXT("GhostSpawnDirector: Started on %s (Difficulty=%d, Seed=%d, RolledSlots=%d)."),
		*GetNameSafe(OwnerActor),
		static_cast<int32>(Difficulty),
		MatchSeed,
		Slots.Num());

	OnGhostRosterRolled.Broadcast(Slots.Num());
}

void UScrubbyGhostSpawnDirectorComponent::StopAndClearDirector()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DirectorTickTimerHandle);
		World->GetTimerManager().ClearTimer(ExtractionPingTimerHandle);
	}

	UnbindExternalHooks();

	AActor* OwnerActor = GetOwner();
	const bool bHasAuth = !OwnerActor || OwnerActor->HasAuthority();

	for (FDirectorSlot& Slot : Slots)
	{
		if (AActor* Actor = Slot.ActiveActor.Get())
		{
			if (AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(Actor))
			{
				Ghost->OnGhostStateChanged.RemoveDynamic(this, &UScrubbyGhostSpawnDirectorComponent::HandleManagedGhostStateChanged);
			}
			if (IsValid(Actor) && bHasAuth)
			{
				Slot.bDespawnedIntentionally = true;
				Actor->Destroy();
			}
		}
	}

	Slots.Reset();
	bIsRunning = false;
	bExtractionEscalated = false;
}

void UScrubbyGhostSpawnDirectorComponent::NotifyGhostKilled(AActor* GhostActor)
{
	if (!bIsRunning || !IsValid(GhostActor))
	{
		return;
	}

	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (Slots[i].ActiveActor.Get() == GhostActor)
		{
			Slots[i].bDespawnedIntentionally = true;
			if (AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(GhostActor))
			{
				Ghost->OnGhostStateChanged.RemoveDynamic(this, &UScrubbyGhostSpawnDirectorComponent::HandleManagedGhostStateChanged);
			}
			Slots[i].ActiveActor.Reset();
			TransitionSlotToRespawnCooldown(i, true);
			return;
		}
	}
}

void UScrubbyGhostSpawnDirectorComponent::NotifyNoiseEvent(FVector /*NoiseLocation*/, float Loudness)
{
	if (!bIsRunning || Loudness <= KINDA_SMALL_NUMBER || CachedConfig.NoiseRespawnReductionSeconds <= 0.0f)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if ((Now - LastNoiseReductionServerTime) < CachedConfig.NoiseReductionCooldownSeconds)
	{
		return;
	}
	LastNoiseReductionServerTime = Now;

	for (FDirectorSlot& Slot : Slots)
	{
		if (Slot.State == EScrubbyGhostSlotState::RespawnCooldown)
		{
			Slot.TimerRemaining = FMath::Max(0.0f, Slot.TimerRemaining - CachedConfig.NoiseRespawnReductionSeconds);
		}
	}
}

void UScrubbyGhostSpawnDirectorComponent::TriggerExtractionEscalation()
{
	if (!bIsRunning || bExtractionEscalated)
	{
		return;
	}

	bExtractionEscalated = true;

	for (FDirectorSlot& Slot : Slots)
	{
		if (Slot.State == EScrubbyGhostSlotState::RespawnCooldown)
		{
			Slot.TimerRemaining = FMath::Min(Slot.TimerRemaining, CachedConfig.ExtractionRespawnSeconds);
		}
	}

	WakeAllIdleGraceSlots();
	SendSilentExtractionPings();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			ExtractionPingTimerHandle,
			this,
			&UScrubbyGhostSpawnDirectorComponent::SendSilentExtractionPings,
			FMath::Max(1.0f, CachedConfig.ExtractionPingIntervalSeconds),
			true);
	}

	UE_LOG(LogScrubbyBooGame, Log, TEXT("GhostSpawnDirector: Final Extraction Escalation activated!"));
	OnExtractionEscalationStarted.Broadcast();
}

int32 UScrubbyGhostSpawnDirectorComponent::GetActiveGhostCount() const
{
	int32 Count = 0;
	for (const FDirectorSlot& Slot : Slots)
	{
		if (Slot.ActiveActor.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

FString UScrubbyGhostSpawnDirectorComponent::BuildDebugStatusString() const
{
	FString Out = FString::Printf(TEXT("Director Running=%s | Slots=%d | Active=%d | Extraction=%s"),
		bIsRunning ? TEXT("True") : TEXT("False"),
		Slots.Num(),
		GetActiveGhostCount(),
		bExtractionEscalated ? TEXT("YES") : TEXT("No"));

	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const FDirectorSlot& Slot = Slots[i];
		Out += FString::Printf(
			TEXT("\n  Slot[%d] %s (T%d) | State=%d | Timer=%.1fs | Actor=%s"),
			i,
			*GetNameSafe(Slot.ResolvedGhostClass.Get()),
			static_cast<int32>(Slot.PoolEntry.Tier) + 1,
			static_cast<int32>(Slot.State),
			Slot.TimerRemaining,
			*GetNameSafe(Slot.ActiveActor.Get()));
	}
	return Out;
}

TArray<FScrubbyGhostPoolEntry> UScrubbyGhostSpawnDirectorComponent::RollRosterEntries(
	const FScrubbyGhostDirectorConfig& Config,
	EScrubbyMissionDifficulty Difficulty,
	FRandomStream& Stream)
{
	TArray<FScrubbyGhostPoolEntry> Result;

	FScrubbyGhostDifficultyRoster Roster;
	if (const FScrubbyGhostDifficultyRoster* Found = Config.DifficultyRosters.Find(Difficulty))
	{
		Roster = *Found;
	}
	else
	{
		switch (Difficulty)
		{
		case EScrubbyMissionDifficulty::Easy:
			Roster.Tier1Count = 1;
			Roster.Tier2Count = 0;
			Roster.Tier3Count = 1;
			break;
		case EScrubbyMissionDifficulty::Hard:
			Roster.Tier1Count = 2;
			Roster.Tier2Count = 2;
			Roster.Tier3Count = 2;
			break;
		case EScrubbyMissionDifficulty::Normal:
		default:
			Roster.Tier1Count = 1;
			Roster.Tier2Count = 1;
			Roster.Tier3Count = 1;
			break;
		}
	}

	TArray<FScrubbyGhostPoolEntry> Pools[3];
	for (const FScrubbyGhostPoolEntry& Entry : Config.TierGhostPool)
	{
		if (!Entry.GhostClass.IsNull())
		{
			Pools[static_cast<int32>(Entry.Tier)].Add(Entry);
		}
	}

	// Gather valid Tier 3 swarm packs
	TArray<FScrubbyGhostSwarmPack> ValidPacks;
	for (const FScrubbyGhostSwarmPack& Pack : Config.Tier3SwarmPacks)
	{
		if (!Pack.SwarmMemberClass.IsNull() && Pack.Count >= 2)
		{
			ValidPacks.Add(Pack);
		}
	}

	TMap<FSoftObjectPath, int32> PickedClassCounts;

	auto TryPickEligibleFromTier = [&Pools, &PickedClassCounts, &Result, &Stream](int32 TierIdx) -> bool
	{
		const TArray<FScrubbyGhostPoolEntry>& TierPool = Pools[TierIdx];
		if (TierPool.IsEmpty())
		{
			return false;
		}

		TArray<const FScrubbyGhostPoolEntry*> Eligible;
		Eligible.Reserve(TierPool.Num());
		for (const FScrubbyGhostPoolEntry& Candidate : TierPool)
		{
			const int32 ExistingCount = PickedClassCounts.FindRef(Candidate.GhostClass.ToSoftObjectPath());
			if (Candidate.MaxInstancesPerMatch <= 0 || ExistingCount < Candidate.MaxInstancesPerMatch)
			{
				Eligible.Add(&Candidate);
			}
		}

		if (Eligible.IsEmpty())
		{
			return false;
		}

		const FScrubbyGhostPoolEntry& Picked = *Eligible[Stream.RandRange(0, Eligible.Num() - 1)];
		Result.Add(Picked);
		++PickedClassCounts.FindOrAdd(Picked.GhostClass.ToSoftObjectPath());
		return true;
	};

	for (int32 i = 0; i < Roster.Tier1Count; ++i)
	{
		if (!TryPickEligibleFromTier(0))
		{
			break;
		}
	}

	for (int32 i = 0; i < Roster.Tier2Count; ++i)
	{
		if (!TryPickEligibleFromTier(1))
		{
			break;
		}
	}

	// Tier 3 rolls with optional Swarm Substitution (swarm packs intentionally spawn Pack.Count copies)
	for (int32 i = 0; i < Roster.Tier3Count; ++i)
	{
		const bool bDoSwarm = !ValidPacks.IsEmpty() && (Stream.FRand() < Config.Tier3SwarmSubstitutionChance);
		if (bDoSwarm)
		{
			const FScrubbyGhostSwarmPack& ChosenPack = ValidPacks[Stream.RandRange(0, ValidPacks.Num() - 1)];
			for (int32 MemberIdx = 0; MemberIdx < ChosenPack.Count; ++MemberIdx)
			{
				FScrubbyGhostPoolEntry SwarmEntry;
				SwarmEntry.GhostClass = ChosenPack.SwarmMemberClass;
				SwarmEntry.Tier = EScrubbyGhostTier::Tier1;
				Result.Add(SwarmEntry);
			}
		}
		else if (!TryPickEligibleFromTier(2))
		{
			if (ValidPacks.IsEmpty())
			{
				break;
			}
		}
	}

	return Result;
}

float UScrubbyGhostSpawnDirectorComponent::ComputeDecayedRespawnCooldown(
	const FScrubbyGhostDirectorConfig& Config,
	float ElapsedMatchSeconds,
	FRandomStream& Stream,
	bool bWasKilled)
{
	const float DecayDuration = FMath::Max(1.0f, Config.RespawnDecayFullDurationSeconds);
	const float Alpha = FMath::Clamp(ElapsedMatchSeconds / DecayDuration, 0.0f, 1.0f);

	const float BaseMin = FMath::Max(0.5f, Config.BaseRespawnCooldownMinSeconds);
	const float BaseMax = FMath::Max(BaseMin, Config.BaseRespawnCooldownMaxSeconds);
	const float FloorSec = FMath::Max(0.5f, Config.MinDecayedRespawnCooldownSeconds);

	const float DecayedMin = FMath::Lerp(BaseMin, FloorSec, Alpha);
	const float DecayedMax = FMath::Lerp(BaseMax, FloorSec, Alpha);
	const float RawCooldown = (DecayedMax > DecayedMin) ? Stream.FRandRange(DecayedMin, DecayedMax) : DecayedMin;

	return bWasKilled ? (RawCooldown * FMath::Max(1.0f, Config.KillRespawnCooldownMultiplier)) : RawCooldown;
}

FVector UScrubbyGhostSpawnDirectorComponent::ComputeRoomWorldCenter(
	const FScrubbyMapGenLayout& Layout,
	const FTransform& GeneratorTransform,
	int32 RoomIndex)
{
	if (!Layout.PlacedRooms.IsValidIndex(RoomIndex))
	{
		return GeneratorTransform.GetLocation();
	}

	const FScrubbyPlacedRoom& Room = Layout.PlacedRooms[RoomIndex];
	const FVector RawCenter(
		(static_cast<double>(Room.GridOrigin.Y) + static_cast<double>(Room.SizeCells.Y) * 0.5) * Layout.CellSizeCm,
		(static_cast<double>(Room.GridOrigin.X) + static_cast<double>(Room.SizeCells.X) * 0.5) * Layout.CellSizeCm,
		Room.ElevationCm);

	return GeneratorTransform.TransformPosition(RawCenter - Layout.MainEntranceLocalAnchor);
}

TArray<int32> UScrubbyGhostSpawnDirectorComponent::GatherRoomsSortedFurthestFromAnchor(
	const FScrubbyMapGenLayout& Layout,
	const FVector& AnchorWorldLoc,
	const FTransform& GeneratorTransform,
	bool bExcludePuppetSpawnRoom)
{
	TArray<TPair<int32, double>> Candidates;
	for (int32 i = 0; i < Layout.PlacedRooms.Num(); ++i)
	{
		const FScrubbyPlacedRoom& Room = Layout.PlacedRooms[i];
		if (Room.bIsStartRoom)
		{
			continue;
		}
		if (bExcludePuppetSpawnRoom && ScrubbyGhostDirectorInternal::IsPuppetStorageRoom(Room))
		{
			continue;
		}
		const FVector RoomCenter = ComputeRoomWorldCenter(Layout, GeneratorTransform, i);
		const double DistSq = FVector::DistSquared2D(AnchorWorldLoc, RoomCenter);
		Candidates.Add(TPair<int32, double>(i, DistSq));
	}

	Candidates.Sort([](const TPair<int32, double>& A, const TPair<int32, double>& B)
	{
		return A.Value > B.Value;
	});

	TArray<int32> SortedIndices;
	SortedIndices.Reserve(Candidates.Num());
	for (const TPair<int32, double>& Pair : Candidates)
	{
		SortedIndices.Add(Pair.Key);
	}
	return SortedIndices;
}

int32 UScrubbyGhostSpawnDirectorComponent::FindFurthestRoomIndexFromAnchor(
	const FScrubbyMapGenLayout& Layout,
	const FVector& AnchorWorldLoc,
	const FTransform& GeneratorTransform)
{
	const TArray<int32> Sorted = GatherRoomsSortedFurthestFromAnchor(Layout, AnchorWorldLoc, GeneratorTransform, false);
	if (Sorted.Num() > 0)
	{
		return Sorted[0];
	}
	return Layout.PlacedRooms.Num() > 0 ? 0 : INDEX_NONE;
}

TArray<int32> UScrubbyGhostSpawnDirectorComponent::GatherSafeRespawnRoomIndices(
	const FScrubbyMapGenLayout& Layout,
	const TArray<FVector>& AlivePlayerLocations,
	const FTransform& GeneratorTransform)
{
	TArray<int32> SafeRooms;
	const int32 NumRooms = Layout.PlacedRooms.Num();
	if (NumRooms <= 0)
	{
		return SafeRooms;
	}

	// Build room adjacency graph from SelectedGraphEdges and adjacent/internal doorways
	TMap<int32, TSet<int32>> Adjacency;
	for (const FScrubbyGraphEdge& Edge : Layout.SelectedGraphEdges)
	{
		if (Layout.PlacedRooms.IsValidIndex(Edge.NodeA) && Layout.PlacedRooms.IsValidIndex(Edge.NodeB))
		{
			Adjacency.FindOrAdd(Edge.NodeA).Add(Edge.NodeB);
			Adjacency.FindOrAdd(Edge.NodeB).Add(Edge.NodeA);
		}
	}

	for (const FScrubbyDoorwayPlacement& Door : Layout.Doorways)
	{
		if (!Layout.PlacedRooms.IsValidIndex(Door.RoomIndex) || !Layout.IsValidCoord(Door.OutsideCell))
		{
			continue;
		}
		const int32 OutsideIdx = Layout.ToIndex(Door.OutsideCell);
		if (Layout.CellRoomIndex.IsValidIndex(OutsideIdx))
		{
			const int32 NeighborRoom = Layout.CellRoomIndex[OutsideIdx];
			if (Layout.PlacedRooms.IsValidIndex(NeighborRoom) && NeighborRoom != Door.RoomIndex)
			{
				Adjacency.FindOrAdd(Door.RoomIndex).Add(NeighborRoom);
				Adjacency.FindOrAdd(NeighborRoom).Add(Door.RoomIndex);
			}
		}
	}

	// Strictly exclude every alive player's current room and adjacent rooms
	TSet<int32> CurrentPlayerRooms;
	TSet<int32> ExcludedRooms;
	for (const FVector& PlayerLoc : AlivePlayerLocations)
	{
		const int32 RoomIdx = ScrubbyGhostDirectorInternal::FindRoomContainingWorldPoint(Layout, GeneratorTransform, PlayerLoc);
		if (RoomIdx != INDEX_NONE)
		{
			CurrentPlayerRooms.Add(RoomIdx);
			ExcludedRooms.Add(RoomIdx);
			if (const TSet<int32>* Neighbors = Adjacency.Find(RoomIdx))
			{
				for (int32 NeighborIdx : *Neighbors)
				{
					ExcludedRooms.Add(NeighborIdx);
				}
			}
		}
	}

	for (int32 i = 0; i < NumRooms; ++i)
	{
		if (!Layout.PlacedRooms[i].bIsStartRoom && !ExcludedRooms.Contains(i))
		{
			SafeRooms.Add(i);
		}
	}

	// Fallback if all non-start rooms were excluded (e.g., 4 players spread across a tiny map):
	// pick non-start rooms not directly occupied, or finally the single furthest room from all players.
	if (SafeRooms.IsEmpty())
	{
		for (int32 i = 0; i < NumRooms; ++i)
		{
			if (!Layout.PlacedRooms[i].bIsStartRoom && !CurrentPlayerRooms.Contains(i))
			{
				SafeRooms.Add(i);
			}
		}
	}

	if (SafeRooms.IsEmpty())
	{
		int32 BestRoom = INDEX_NONE;
		double BestMinDistSq = -1.0;
		for (int32 i = 0; i < NumRooms; ++i)
		{
			if (Layout.PlacedRooms[i].bIsStartRoom)
			{
				continue;
			}
			const FVector RoomCenter = ComputeRoomWorldCenter(Layout, GeneratorTransform, i);
			double MinDistSq = TNumericLimits<double>::Max();
			for (const FVector& PlayerLoc : AlivePlayerLocations)
			{
				MinDistSq = FMath::Min(MinDistSq, FVector::DistSquared2D(RoomCenter, PlayerLoc));
			}
			if (MinDistSq > BestMinDistSq)
			{
				BestMinDistSq = MinDistSq;
				BestRoom = i;
			}
		}
		if (BestRoom != INDEX_NONE)
		{
			SafeRooms.Add(BestRoom);
		}
		else
		{
			SafeRooms.Add(0);
		}
	}

	return SafeRooms;
}

void UScrubbyGhostSpawnDirectorComponent::TickDirector()
{
	if (!bIsRunning)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Dt = ScrubbyGhostDirectorInternal::DirectorTickIntervalSeconds;
	const float ProximityRangeSq = FMath::Square(FMath::Max(100.0f, CachedConfig.ProximityRangeCm));
	const TArray<FVector> AlivePlayerLocations = GatherAlivePlayerLocations();

	auto IsAnyPlayerWithinRange = [&AlivePlayerLocations, ProximityRangeSq](const FVector& ActorLoc) -> bool
	{
		for (const FVector& PlayerLoc : AlivePlayerLocations)
		{
			if (FVector::DistSquared2D(ActorLoc, PlayerLoc) <= ProximityRangeSq)
			{
				return true;
			}
		}
		return false;
	};

	const int32 NumSlots = Slots.Num();
	for (int32 i = 0; i < NumSlots; ++i)
	{
		if (!bIsRunning || !Slots.IsValidIndex(i))
		{
			return;
		}

		FDirectorSlot& Slot = Slots[i];

		// Detect external kills/destructions cleanly while a ghost is supposed to be alive
		if (Slot.State == EScrubbyGhostSlotState::IdleGrace
			|| Slot.State == EScrubbyGhostSlotState::ActiveGrace
			|| Slot.State == EScrubbyGhostSlotState::DespawnCountdown)
		{
			AActor* LiveActor = Slot.ActiveActor.Get();
			if (!IsValid(LiveActor))
			{
				if (!Slot.bDespawnedIntentionally)
				{
					TransitionSlotToRespawnCooldown(i, true);
				}
				continue;
			}
		}

		switch (Slot.State)
		{
		case EScrubbyGhostSlotState::PendingInitialSpawn:
		{
			Slot.TimerRemaining -= Dt;
			if (Slot.TimerRemaining <= 0.0f)
			{
				const int32 RoomIdx = (Slot.AssignedInitialRoomIndex != INDEX_NONE)
					? Slot.AssignedInitialRoomIndex
					: ResolveInitialSpawnRoomIndex(Slot.PoolEntry);
				const bool bStartDormant = (!bExtractionEscalated && Slot.PendingIdleGraceDuration > 0.05f);
				AActor* Spawned = SpawnGhostForSlot(i, RoomIdx, bStartDormant);
				if (Spawned)
				{
					if (bStartDormant)
					{
						Slot.State = EScrubbyGhostSlotState::IdleGrace;
						Slot.TimerRemaining = Slot.PendingIdleGraceDuration;
					}
					else
					{
						Slot.State = EScrubbyGhostSlotState::ActiveGrace;
						Slot.TimerRemaining = PickRange(CachedConfig.ActiveGraceMinSeconds, CachedConfig.ActiveGraceMaxSeconds);
					}
					OnGhostSlotSpawned.Broadcast(i, Spawned, false);
				}
				else
				{
					// Retry briefly on spawn failure rather than dropping the slot
					Slot.TimerRemaining = 1.0f;
				}
			}
			break;
		}

		case EScrubbyGhostSlotState::IdleGrace:
		{
			AActor* LiveActor = Slot.ActiveActor.Get();
			const bool bPlayerEnteredProximity = LiveActor && IsAnyPlayerWithinRange(LiveActor->GetActorLocation());
			Slot.TimerRemaining -= Dt;

			if (bExtractionEscalated || bPlayerEnteredProximity || Slot.TimerRemaining <= 0.0f)
			{
				if (AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(LiveActor))
				{
					Ghost->SetDirectorDormantIdle(false);
				}
				Slot.State = EScrubbyGhostSlotState::ActiveGrace;
				Slot.TimerRemaining = PickRange(CachedConfig.ActiveGraceMinSeconds, CachedConfig.ActiveGraceMaxSeconds);
			}
			break;
		}

		case EScrubbyGhostSlotState::ActiveGrace:
		{
			Slot.TimerRemaining -= Dt;
			if (Slot.TimerRemaining <= 0.0f)
			{
				Slot.State = EScrubbyGhostSlotState::DespawnCountdown;
				Slot.TimerRemaining = PickRange(CachedConfig.DespawnCountdownMinSeconds, CachedConfig.DespawnCountdownMaxSeconds);
			}
			break;
		}

		case EScrubbyGhostSlotState::DespawnCountdown:
		{
			AActor* LiveActor = Slot.ActiveActor.Get();
			// Pause countdown (do not reset) whenever any player is within ProximityRangeCm
			if (LiveActor && !IsAnyPlayerWithinRange(LiveActor->GetActorLocation()))
			{
				Slot.TimerRemaining -= Dt;
				if (Slot.TimerRemaining <= 0.0f)
				{
					Slot.bDespawnedIntentionally = true;
					if (AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(LiveActor))
					{
						Ghost->OnGhostStateChanged.RemoveDynamic(this, &UScrubbyGhostSpawnDirectorComponent::HandleManagedGhostStateChanged);
					}
					LiveActor->Destroy();
					Slot.ActiveActor.Reset();
					TransitionSlotToRespawnCooldown(i, false);
				}
			}
			break;
		}

		case EScrubbyGhostSlotState::RespawnCooldown:
		{
			Slot.TimerRemaining -= Dt;
			if (Slot.TimerRemaining <= 0.0f)
			{
				const TArray<int32> SafeRooms = GatherSafeRespawnRoomIndices(
					CachedLayout,
					AlivePlayerLocations,
					CachedGeneratorTransform);

				int32 ChosenRoom = INDEX_NONE;
				const int32 PreferredIdx = FindPreferredRoomIndex(Slot.PoolEntry);
				if (PreferredIdx != INDEX_NONE && SafeRooms.Contains(PreferredIdx))
				{
					// Pin Puppet back to Puppet Storage whenever it isn't occupied or adjacent to any player
					ChosenRoom = PreferredIdx;
				}
				else if (SafeRooms.Num() > 0)
				{
					TArray<int32> FilteredRooms = SafeRooms;
					if (!Slot.PoolEntry.bPreferPuppetSpawnRoom)
					{
						FilteredRooms.RemoveAll([this](int32 RoomIdx)
						{
							return CachedLayout.PlacedRooms.IsValidIndex(RoomIdx)
								&& ScrubbyGhostDirectorInternal::IsPuppetStorageRoom(CachedLayout.PlacedRooms[RoomIdx]);
						});
					}
					const TArray<int32>& PoolToPick = (FilteredRooms.Num() > 0) ? FilteredRooms : SafeRooms;
					ChosenRoom = PoolToPick[DirectorStream.RandRange(0, PoolToPick.Num() - 1)];
				}

				AActor* Respawned = SpawnGhostForSlot(i, ChosenRoom, false);
				if (Respawned)
				{
					Slot.State = EScrubbyGhostSlotState::ActiveGrace;
					Slot.TimerRemaining = PickRange(CachedConfig.ActiveGraceMinSeconds, CachedConfig.ActiveGraceMaxSeconds);
					OnGhostSlotSpawned.Broadcast(i, Respawned, true);
					if (bExtractionEscalated)
					{
						SendSilentExtractionPings();
					}
				}
				else
				{
					Slot.TimerRemaining = 1.0f;
				}
			}
			break;
		}

		default:
			break;
		}
	}
}

void UScrubbyGhostSpawnDirectorComponent::SendSilentExtractionPings()
{
	if (!bIsRunning)
	{
		return;
	}

	TArray<APawn*> AlivePawns;
	const TArray<FVector> AliveLocations = GatherAlivePlayerLocations(&AlivePawns);
	if (AlivePawns.IsEmpty())
	{
		return;
	}

	for (const FDirectorSlot& Slot : Slots)
	{
		AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(Slot.ActiveActor.Get());
		if (!IsValid(Ghost) || Ghost->IsDirectorDormantIdle())
		{
			continue;
		}

		const FVector GhostLoc = Ghost->GetActorLocation();
		APawn* NearestPawn = AlivePawns[0];
		double BestDistSq = FVector::DistSquared(GhostLoc, AliveLocations[0]);
		for (int32 p = 1; p < AlivePawns.Num(); ++p)
		{
			const double DistSq = FVector::DistSquared(GhostLoc, AliveLocations[p]);
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				NearestPawn = AlivePawns[p];
			}
		}

		if (IsValid(NearestPawn))
		{
			const FVector PingLoc = NearestPawn->GetActorLocation();
			if (AScrubbyGhostAIController* AI = Cast<AScrubbyGhostAIController>(Ghost->GetController()))
			{
				AI->SetLastKnownLocation(PingLoc);
			}
			if (UScrubbyGhostBehaviorBase* BehaviorComp = Ghost->FindComponentByClass<UScrubbyGhostBehaviorBase>())
			{
				BehaviorComp->OnChaosDirectorStimulus(PingLoc, NearestPawn, false);
			}
		}
	}
}

void UScrubbyGhostSpawnDirectorComponent::WakeAllIdleGraceSlots()
{
	if (!bIsRunning)
	{
		return;
	}

	for (FDirectorSlot& Slot : Slots)
	{
		if (Slot.State == EScrubbyGhostSlotState::IdleGrace)
		{
			if (AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(Slot.ActiveActor.Get()))
			{
				Ghost->SetDirectorDormantIdle(false);
			}
			Slot.State = EScrubbyGhostSlotState::ActiveGrace;
			Slot.TimerRemaining = PickRange(CachedConfig.ActiveGraceMinSeconds, CachedConfig.ActiveGraceMaxSeconds);
		}
	}
}

void UScrubbyGhostSpawnDirectorComponent::TransitionSlotToRespawnCooldown(int32 SlotIndex, bool bWasKilled)
{
	if (!Slots.IsValidIndex(SlotIndex))
	{
		return;
	}

	const UWorld* World = GetWorld();
	const float ElapsedSeconds = World ? static_cast<float>(FMath::Max(0.0, World->GetTimeSeconds() - DirectorStartServerTime)) : 0.0f;

	float Cooldown = ComputeDecayedRespawnCooldown(CachedConfig, ElapsedSeconds, DirectorStream, bWasKilled);
	if (bExtractionEscalated)
	{
		Cooldown = FMath::Min(Cooldown, CachedConfig.ExtractionRespawnSeconds);
	}

	Slots[SlotIndex].State = EScrubbyGhostSlotState::RespawnCooldown;
	Slots[SlotIndex].TimerRemaining = Cooldown;
	OnGhostSlotDespawned.Broadcast(SlotIndex, bWasKilled);
}

AActor* UScrubbyGhostSpawnDirectorComponent::SpawnGhostForSlot(int32 SlotIndex, int32 RoomIndex, bool bStartDormantIdle)
{
	UWorld* World = GetWorld();
	if (!World || !Slots.IsValidIndex(SlotIndex))
	{
		return nullptr;
	}

	FDirectorSlot& Slot = Slots[SlotIndex];
	UClass* GhostClass = Slot.ResolvedGhostClass.Get();
	if (!GhostClass)
	{
		return nullptr;
	}

	FVector SpawnLoc = ComputeRoomWorldCenter(CachedLayout, CachedGeneratorTransform, RoomIndex);
	if (CachedLayout.PlacedRooms.IsValidIndex(RoomIndex))
	{
		const FScrubbyPlacedRoom& Room = CachedLayout.PlacedRooms[RoomIndex];
		const float MaxJitter = FMath::Max(0.0f, FMath::Min(Room.SizeCells.X, Room.SizeCells.Y) * CachedLayout.CellSizeCm * 0.22f);
		if (MaxJitter > 10.0f)
		{
			SpawnLoc.X += DirectorStream.FRandRange(-MaxJitter, MaxJitter);
			SpawnLoc.Y += DirectorStream.FRandRange(-MaxJitter, MaxJitter);
		}
	}

	if (const UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World))
	{
		FNavLocation Projected;
		if (NavSys->ProjectPointToNavigation(SpawnLoc, Projected, FVector(160.0, 160.0, 320.0)))
		{
			SpawnLoc = Projected.Location + FVector(0.0, 0.0, 92.0);
		}
		else
		{
			SpawnLoc.Z += 95.0;
		}
	}
	else
	{
		SpawnLoc.Z += 95.0;
	}

	const FRotator SpawnRot(0.0f, DirectorStream.FRandRange(0.0f, 360.0f), 0.0f);
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = GetOwner();
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	AActor* Spawned = World->SpawnActor<AActor>(GhostClass, FTransform(SpawnRot, SpawnLoc), SpawnParams);
	if (!Spawned)
	{
		return nullptr;
	}

	Spawned->Tags.AddUnique(ScrubbyGhostDirectorInternal::DirectorOwnedActorTag);
	Slot.ActiveActor = Spawned;
	Slot.bDespawnedIntentionally = false;

	if (AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(Spawned))
	{
		Ghost->OnGhostStateChanged.AddDynamic(this, &UScrubbyGhostSpawnDirectorComponent::HandleManagedGhostStateChanged);
		if (bStartDormantIdle)
		{
			Ghost->SetDirectorDormantIdle(true);
		}
		else
		{
			Ghost->SetDirectorDormantIdle(false);
		}
	}

	return Spawned;
}

int32 UScrubbyGhostSpawnDirectorComponent::FindPreferredRoomIndex(const FScrubbyGhostPoolEntry& Entry) const
{
	if (Entry.bPreferPuppetSpawnRoom)
	{
		for (int32 i = 0; i < CachedLayout.PlacedRooms.Num(); ++i)
		{
			if (ScrubbyGhostDirectorInternal::IsPuppetStorageRoom(CachedLayout.PlacedRooms[i]))
			{
				return i;
			}
		}
	}

	if (!Entry.PreferredRoomRoleTag.IsNone())
	{
		for (int32 i = 0; i < CachedLayout.PlacedRooms.Num(); ++i)
		{
			if (CachedLayout.PlacedRooms[i].RoleTags.Contains(Entry.PreferredRoomRoleTag))
			{
				return i;
			}
		}
	}

	return INDEX_NONE;
}

int32 UScrubbyGhostSpawnDirectorComponent::ResolveInitialSpawnRoomIndex(const FScrubbyGhostPoolEntry& Entry) const
{
	const int32 PreferredIdx = FindPreferredRoomIndex(Entry);
	if (PreferredIdx != INDEX_NONE)
	{
		return PreferredIdx;
	}

	// Default R.E.P.O. rule: spawn at the room furthest from the Bus / Main Entrance (Generator origin)
	return FindFurthestRoomIndexFromAnchor(CachedLayout, CachedGeneratorTransform.GetLocation(), CachedGeneratorTransform);
}

TArray<FVector> UScrubbyGhostSpawnDirectorComponent::GatherAlivePlayerLocations(TArray<APawn*>* OutAlivePawns) const
{
	TArray<FVector> Locations;
	const UWorld* World = GetWorld();
	if (!World)
	{
		return Locations;
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!IsValid(Pawn) || !Pawn->IsPlayerControlled())
		{
			continue;
		}
		if (const UScrubbyDurabilityComponent* DurabilityComp = Pawn->FindComponentByClass<UScrubbyDurabilityComponent>())
		{
			if (DurabilityComp->IsSoulDetached())
			{
				continue;
			}
		}

		Locations.Add(Pawn->GetActorLocation());
		if (OutAlivePawns)
		{
			OutAlivePawns->Add(Pawn);
		}
	}

	return Locations;
}

float UScrubbyGhostSpawnDirectorComponent::PickRange(float MinVal, float MaxVal)
{
	const float SafeMin = FMath::Max(0.0f, MinVal);
	const float SafeMax = FMath::Max(SafeMin, MaxVal);
	return (SafeMax > SafeMin) ? DirectorStream.FRandRange(SafeMin, SafeMax) : SafeMin;
}

void UScrubbyGhostSpawnDirectorComponent::UnbindExternalHooks()
{
	if (NoiseDelegateHandle.IsValid())
	{
		AScrubbyGhostCharacter::OnGlobalGhostNoiseReported.Remove(NoiseDelegateHandle);
		NoiseDelegateHandle.Reset();
	}

	if (AScrubbyMissionGameState* MissionGS = BoundMissionGameState.Get())
	{
		MissionGS->OnMissionPhaseChanged.RemoveDynamic(this, &UScrubbyGhostSpawnDirectorComponent::HandleMissionPhaseChanged);
	}
	BoundMissionGameState.Reset();
}

void UScrubbyGhostSpawnDirectorComponent::HandleGlobalNoiseReported(UWorld* World, FVector NoiseLocation, float Loudness, AActor* /*NoiseInstigator*/)
{
	if (World == GetWorld())
	{
		NotifyNoiseEvent(NoiseLocation, Loudness);
	}
}

void UScrubbyGhostSpawnDirectorComponent::HandleManagedGhostStateChanged(EScrubbyGhostState NewState, EScrubbyGhostState /*OldState*/)
{
	if (NewState == EScrubbyGhostState::Attack || NewState == EScrubbyGhostState::JumpScare)
	{
		WakeAllIdleGraceSlots();
	}
}

void UScrubbyGhostSpawnDirectorComponent::HandleMissionPhaseChanged(EScrubbyMissionPhase NewPhase)
{
	if (NewPhase == EScrubbyMissionPhase::ReadyToExtract)
	{
		TriggerExtractionEscalation();
	}
}
