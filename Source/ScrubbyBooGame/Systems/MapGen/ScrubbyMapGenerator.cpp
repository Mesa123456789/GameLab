// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/MapGen/ScrubbyMapGenerator.h"

#include "Components/AudioComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/AssetManager.h"
#include "Engine/CollisionProfile.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "NavigationSystem.h"
#include "Net/UnrealNetwork.h"
#include "ScrubbyBooGame.h"
#include "Sound/SoundBase.h"
#include "Systems/Cleaning/ScrubbyCleanableComponent.h"
#include "Systems/Cleaning/ScrubbyCleaningProgressComponent.h"
#include "Systems/MapGen/ScrubbyGhostSpawnDirectorComponent.h"
#include "Systems/MapGen/ScrubbyMapGenAlgorithm.h"
#include "Systems/MapGen/ScrubbyMapMarkerComponent.h"
#include "Systems/MapGen/ScrubbyMapRoomInterface.h"
#include "Systems/MapGen/ScrubbyMapThemeDataAsset.h"
#include "Systems/MapGen/ScrubbyRoomPrefabBase.h"
#include "Systems/Mission/ScrubbyMissionPlayerState.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	static const FName ScrubbyMapGenOwnedTag(TEXT("ScrubbyMapGenOwned"));
}

namespace ScrubbyMapGenConsole
{
	static AScrubbyMapGenerator* FindFirstGenerator(UWorld* World)
	{
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<AScrubbyMapGenerator> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				return *It;
			}
		}
		return nullptr;
	}

	static FAutoConsoleCommandWithWorldAndArgs CmdRegenerate(
		TEXT("ScrubbyMapGen.Regenerate"),
		TEXT("Regenerate the procedural map on the server. Usage: ScrubbyMapGen.Regenerate [Seed]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AScrubbyMapGenerator* Gen = FindFirstGenerator(World);
			if (!Gen)
			{
				UE_LOG(LogScrubbyBooGame, Warning, TEXT("[MapGen] No AScrubbyMapGenerator found in world."));
				return;
			}
			if (!Gen->HasAuthority())
			{
				UE_LOG(LogScrubbyBooGame, Warning, TEXT("[MapGen] ScrubbyMapGen.Regenerate must run on the Server/Host."));
				return;
			}
			int32 Seed = 0;
			if (Args.Num() > 0)
			{
				Seed = FCString::Atoi(*Args[0]);
			}
			Gen->ServerGenerateMap(Seed, Gen->GetActiveTheme(), EScrubbyMissionDifficulty::Normal);
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdDumpReport(
		TEXT("ScrubbyMapGen.DumpReport"),
		TEXT("Logs the current procedural map layout report and corridor names."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			const AScrubbyMapGenerator* Gen = FindFirstGenerator(World);
			if (!Gen)
			{
				UE_LOG(LogScrubbyBooGame, Warning, TEXT("[MapGen] No AScrubbyMapGenerator found in world."));
				return;
			}
			const FScrubbyMapGenValidationReport& R = Gen->GetValidationReport();
			const FScrubbyMapGenLayout& L = Gen->GetCurrentLayout();
			UE_LOG(LogScrubbyBooGame, Log,
				TEXT("[MapGen] Passed=%s RequestedSeed=%d ResolvedSeed=%d Attempts=%d Rooms=%d/%d HubLoops=%d Corridors=%d cells (%.1fm) DeadEnds=%d MaxWalk=%.1fm AllClientsReady=%s"),
				R.bPassed ? TEXT("true") : TEXT("false"),
				R.RequestedSeed,
				R.ResolvedSeed,
				R.AttemptsUsed,
				R.ReachableRoomCount,
				R.TotalRoomCount,
				R.HubLoopCount,
				R.TotalCorridorCells,
				R.TotalCorridorMeters,
				R.DeadEndCount,
				R.MaxWalkDistanceMeters,
				Gen->AreAllClientsMapReady() ? TEXT("true") : TEXT("false"));
			for (const FScrubbyCorridorSegment& Seg : L.CorridorSegments)
			{
				UE_LOG(LogScrubbyBooGame, Log, TEXT("  Corridor %s: %d cells (%.1fm)"), *Seg.CorridorName, Seg.LengthCells, Seg.LengthMeters);
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdDrawDebug(
		TEXT("ScrubbyMapGen.DrawDebug"),
		TEXT("Draws the Delaunay, MST, Loop, Room, and Corridor overlay. Usage: ScrubbyMapGen.DrawDebug [DurationSec]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const AScrubbyMapGenerator* Gen = FindFirstGenerator(World);
			if (!Gen)
			{
				return;
			}
			const float Duration = (Args.Num() > 0) ? FMath::Max(1.0f, FCString::Atof(*Args[0])) : 30.0f;
			Gen->DrawDebugLayout(Duration);
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdActivateGhosts(
		TEXT("ScrubbyMapGen.ActivateGhosts"),
		TEXT("Server-only: spawns/activates deferred ghosts immediately."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (AScrubbyMapGenerator* Gen = FindFirstGenerator(World))
			{
				if (Gen->HasAuthority())
				{
					Gen->ServerActivateGeneratedGhosts();
				}
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdGhostDirectorStatus(
		TEXT("ScrubbyMapGen.GhostDirectorStatus"),
		TEXT("Logs the active Ghost Spawn Director slot states and timers on the server."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			const AScrubbyMapGenerator* Gen = FindFirstGenerator(World);
			const UScrubbyGhostSpawnDirectorComponent* Director = Gen ? Gen->GetGhostSpawnDirector() : nullptr;
			if (!Director)
			{
				UE_LOG(LogScrubbyBooGame, Warning, TEXT("[GhostDirector] No AScrubbyMapGenerator / GhostSpawnDirector in world."));
				return;
			}
			UE_LOG(LogScrubbyBooGame, Log, TEXT("[GhostDirector]\n%s"), *Director->BuildDebugStatusString());
		}));
} // namespace ScrubbyMapGenConsole

AScrubbyMapGenerator::AScrubbyMapGenerator()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
	PrimaryActorTick.bCanEverTick = false;

	GeneratorRoot = CreateDefaultSubobject<USceneComponent>(TEXT("GeneratorRoot"));
	SetRootComponent(GeneratorRoot);

	AmbienceAudioComponent = CreateDefaultSubobject<UAudioComponent>(TEXT("AmbienceAudioComponent"));
	AmbienceAudioComponent->SetupAttachment(GeneratorRoot);
	AmbienceAudioComponent->bAutoActivate = false;

	GhostSpawnDirector = CreateDefaultSubobject<UScrubbyGhostSpawnDirectorComponent>(TEXT("GhostSpawnDirector"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		FallbackUnitCubeMesh = CubeFinder.Object;
	}
}

void AScrubbyMapGenerator::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyMapGenerator, ReplicatedMapState);
}

void AScrubbyMapGenerator::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority() && bAutoGenerateOnBeginPlay && !ReplicatedMapState.bIsGenerated)
	{
		// When bAutoGenerateFromMissionGameMode is true, MissionGameMode may drive BeginPlay first.
		// If MissionGameMode hasn't triggered ServerGenerateMap yet (e.g., standalone test level), trigger now.
		ServerGenerateMap(PreviewSeed, DefaultTheme, EScrubbyMissionDifficulty::Normal);
	}
	else if (!HasAuthority() && ReplicatedMapState.bIsGenerated && LastBuiltNonce != ReplicatedMapState.GenerationNonce)
	{
		OnRep_MapSeedState();
	}
}

void AScrubbyMapGenerator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ClientReadyRetryTimerHandle);
		World->GetTimerManager().ClearTimer(ClientReadyTimeoutTimerHandle);
	}

	if (ActiveAsyncLoadHandle.IsValid())
	{
		ActiveAsyncLoadHandle->CancelHandle();
		ActiveAsyncLoadHandle.Reset();
	}

	ClearGeneratedMap();
	Super::EndPlay(EndPlayReason);
}

UScrubbyMapThemeDataAsset* AScrubbyMapGenerator::ResolveFallbackTransientTheme()
{
	static TWeakObjectPtr<UScrubbyMapThemeDataAsset> CachedTransientTheme;
	if (!CachedTransientTheme.IsValid())
	{
		CachedTransientTheme = NewObject<UScrubbyMapThemeDataAsset>(GetTransientPackage());
		if (CachedTransientTheme.IsValid())
		{
			CachedTransientTheme->AddToRoot();
		}
	}
	return CachedTransientTheme.Get();
}

void AScrubbyMapGenerator::ServerGenerateMap(
	int32 InSeed,
	UScrubbyMapThemeDataAsset* OverrideTheme,
	EScrubbyMissionDifficulty InDifficulty)
{
	if (!HasAuthority())
	{
		return;
	}

	UScrubbyMapThemeDataAsset* ResolvedTheme = OverrideTheme ? OverrideTheme : DefaultTheme.Get();
	const UScrubbyMapThemeDataAsset* EffectiveTheme = ResolvedTheme ? ResolvedTheme : ResolveFallbackTransientTheme();
	if (EffectiveTheme)
	{
		EffectiveTheme->LoadRoomPrefabClassesSynchronous();
	}

	int32 RequestedSeed = InSeed;
	if (RequestedSeed == 0)
	{
		if (PreviewSeed != 0)
		{
			RequestedSeed = PreviewSeed;
		}
		else
		{
			const int32 GuidSeed = static_cast<int32>(FGuid::NewGuid().A & 0x7fffffffu);
			RequestedSeed = (GuidSeed != 0) ? GuidSeed : 2026;
		}
	}

	const FScrubbyMapGenSolverParams Params = FScrubbyMapGenSolverParams::FromTheme(EffectiveTheme, InDifficulty);
	FScrubbyMapGenLayout ValidatedLayout;
	const bool bPassed = FScrubbyMapGenAlgorithm::GenerateValidatedLayout(Params, RequestedSeed, ValidatedLayout);

	if (!bPassed)
	{
		UE_LOG(LogScrubbyBooGame, Warning,
			TEXT("[MapGen] Seed %d exhausted %d retries (Reason: %s). Building best-effort layout."),
			RequestedSeed,
			Params.MaxSeedRetries,
			*ValidatedLayout.ValidationReport.FailureReason);
	}

	ReadyPlayerIds.Reset();
	bBroadcastedAllClientsReady = false;
	bGhostsActivated = false;

	ReplicatedMapState.ThemeAssetPath = ResolvedTheme ? FSoftObjectPath(ResolvedTheme) : FSoftObjectPath();
	ReplicatedMapState.RequestedSeed = RequestedSeed;
	ReplicatedMapState.ResolvedSeed = (ValidatedLayout.ValidationReport.ResolvedSeed != 0)
		? ValidatedLayout.ValidationReport.ResolvedSeed
		: RequestedSeed;
	ReplicatedMapState.Difficulty = InDifficulty;
	++ReplicatedMapState.GenerationNonce;
	ReplicatedMapState.bIsGenerated = true;
	ReplicatedMapState.bAllClientsReady = false;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ClientReadyTimeoutTimerHandle);
		if (World->IsGameWorld())
		{
			World->GetTimerManager().SetTimer(
				ClientReadyTimeoutTimerHandle,
				this,
				&AScrubbyMapGenerator::HandleClientReadyTimeout,
				FMath::Max(1.0f, ClientReadyTimeoutSeconds),
				false);
		}
	}

	OnRep_MapSeedState();
	ForceNetUpdate();
}

void AScrubbyMapGenerator::ServerClearMap()
{
	if (!HasAuthority())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ClientReadyTimeoutTimerHandle);
	}

	ReadyPlayerIds.Reset();
	bBroadcastedAllClientsReady = false;
	bGhostsActivated = false;

	ReplicatedMapState.bIsGenerated = false;
	ReplicatedMapState.bAllClientsReady = false;
	++ReplicatedMapState.GenerationNonce;

	OnRep_MapSeedState();
	ForceNetUpdate();
}

void AScrubbyMapGenerator::OnRep_MapSeedState()
{
	if (!ReplicatedMapState.bIsGenerated)
	{
		if (LastBuiltNonce != ReplicatedMapState.GenerationNonce)
		{
			LastBuiltNonce = ReplicatedMapState.GenerationNonce;
			ClearGeneratedMap();
		}
		return;
	}

	if (LastBuiltNonce != ReplicatedMapState.GenerationNonce)
	{
		StartAsyncLoadAndBuild();
	}

	if (ReplicatedMapState.bAllClientsReady && !bBroadcastedAllClientsReady)
	{
		bBroadcastedAllClientsReady = true;
		OnAllClientsMapReady.Broadcast();
		BP_OnAllClientsMapReady();
	}
}

void AScrubbyMapGenerator::StartAsyncLoadAndBuild()
{
	ActiveAsyncNonce = ReplicatedMapState.GenerationNonce;

	if (ActiveAsyncLoadHandle.IsValid())
	{
		ActiveAsyncLoadHandle->CancelHandle();
		ActiveAsyncLoadHandle.Reset();
	}

	UWorld* World = GetWorld();
	const bool bIsGameWorld = World && World->IsGameWorld();

	// Resolve Theme pointer first (synchronous tiny metadata load if path exists, then async stream heavy room prefabs & meshes)
	UScrubbyMapThemeDataAsset* ThemeObj = DefaultTheme.Get();
	if (ReplicatedMapState.ThemeAssetPath.IsValid())
	{
		ThemeObj = Cast<UScrubbyMapThemeDataAsset>(ReplicatedMapState.ThemeAssetPath.TryLoad());
	}
	ActiveLoadedTheme = ThemeObj ? ThemeObj : ResolveFallbackTransientTheme();

	TArray<FSoftObjectPath> SoftPaths;
	if (ActiveLoadedTheme)
	{
		ActiveLoadedTheme->GatherSoftAssetPathsForAsyncLoad(SoftPaths);
	}

	if (bIsGameWorld && SoftPaths.Num() > 0)
	{
		const int32 CapturedNonce = ActiveAsyncNonce;
		TWeakObjectPtr<AScrubbyMapGenerator> WeakThis(this);
		ActiveAsyncLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			SoftPaths,
			FStreamableDelegate::CreateLambda([WeakThis, CapturedNonce]()
			{
				if (AScrubbyMapGenerator* Self = WeakThis.Get())
				{
					if (Self->ActiveAsyncNonce == CapturedNonce && Self->ReplicatedMapState.bIsGenerated)
					{
						Self->BuildMapFromLoadedTheme();
					}
				}
			}));
	}
	else
	{
		// Editor preview or greybox with zero external soft assets: build synchronously immediately
		if (bIsGameWorld == false)
		{
			for (const FSoftObjectPath& Path : SoftPaths)
			{
				Path.TryLoad();
			}
		}
		BuildMapFromLoadedTheme();
	}
}

void AScrubbyMapGenerator::ClearGeneratedMap()
{
	if (GhostSpawnDirector)
	{
		GhostSpawnDirector->StopAndClearDirector();
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ClientReadyRetryTimerHandle);
	}

	for (UHierarchicalInstancedStaticMeshComponent* Bucket : HISMBuckets)
	{
		if (IsValid(Bucket))
		{
			Bucket->ClearInstances();
		}
	}

	// Sweep any orphaned dynamic HISM components (e.g., serialized into .umap before RF_Transient was enforced)
	TArray<UHierarchicalInstancedStaticMeshComponent*> AllHISMs;
	GetComponents<UHierarchicalInstancedStaticMeshComponent>(AllHISMs);
	for (UHierarchicalInstancedStaticMeshComponent* HISM : AllHISMs)
	{
		if (IsValid(HISM) && !HISM->IsDefaultSubobject() && !HISMBuckets.Contains(HISM))
		{
			HISM->ClearInstances();
			HISM->DestroyComponent();
		}
	}
	HISMBuckets.RemoveAll([](const TObjectPtr<UHierarchicalInstancedStaticMeshComponent>& Entry) { return !IsValid(Entry); });
	for (auto It = HISMBucketMap.CreateIterator(); It; ++It)
	{
		if (!IsValid(It.Value()))
		{
			It.RemoveCurrent();
		}
	}

	for (AActor* Actor : SpawnedLocalActors)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	SpawnedLocalActors.Reset();

	if (HasAuthority())
	{
		for (AActor* Actor : SpawnedServerActors)
		{
			if (IsValid(Actor))
			{
				Actor->Destroy();
			}
		}
		SpawnedServerActors.Reset();

		for (AActor* PatrolActor : SpawnedPatrolTargets)
		{
			if (IsValid(PatrolActor))
			{
				PatrolActor->Destroy();
			}
		}
		SpawnedPatrolTargets.Reset();
	}

	for (ULightComponent* LightComp : SpawnedGeneratedLights)
	{
		if (IsValid(LightComp))
		{
			LightComp->DestroyComponent();
		}
	}
	SpawnedGeneratedLights.Reset();

	// Sweep any orphaned dynamic LightComponents owned by this generator
	TArray<ULightComponent*> AllLights;
	GetComponents<ULightComponent>(AllLights);
	for (ULightComponent* LightComp : AllLights)
	{
		if (IsValid(LightComp) && !LightComp->IsDefaultSubobject() && (LightComp->ComponentTags.Contains(ScrubbyMapGenOwnedTag) || !GetWorld() || !GetWorld()->IsGameWorld()))
		{
			LightComp->DestroyComponent();
		}
	}

	// Sweep any orphaned spawned map actors (including leaked BP_Room_* previously saved into the .umap)
	if (UWorld* World = GetWorld())
	{
		TArray<AActor*> OrphanedActors;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Candidate = *It;
			if (!IsValid(Candidate) || Candidate == this)
			{
				continue;
			}
			const bool bIsOwnedOrRoomPrefab = Candidate->Tags.Contains(ScrubbyMapGenOwnedTag)
				|| Candidate->GetOwner() == this
				|| Candidate->IsA<AScrubbyRoomPrefabBase>();
			if (!bIsOwnedOrRoomPrefab)
			{
				continue;
			}
			if (!Candidate->GetIsReplicated() || HasAuthority() || !World->IsGameWorld())
			{
				OrphanedActors.Add(Candidate);
			}
		}
		for (AActor* Orphan : OrphanedActors)
		{
			if (IsValid(Orphan))
			{
				Orphan->Destroy();
			}
		}
	}

	if (AmbienceAudioComponent && AmbienceAudioComponent->IsPlaying())
	{
		AmbienceAudioComponent->Stop();
	}

	GeneratedLocalBounds.Init();
	bLocalMapBuilt = false;
	OnMapCleared.Broadcast();
}

void AScrubbyMapGenerator::BuildMapFromLoadedTheme()
{
	ClearGeneratedMap();

	const UScrubbyMapThemeDataAsset* Theme = ActiveLoadedTheme ? ActiveLoadedTheme.Get() : ResolveFallbackTransientTheme();
	const FScrubbyMapGenSolverParams Params = FScrubbyMapGenSolverParams::FromTheme(Theme, ReplicatedMapState.Difficulty);

	const int32 SeedToBuild = (ReplicatedMapState.ResolvedSeed != 0) ? ReplicatedMapState.ResolvedSeed : 2026;
	FScrubbyMapGenAlgorithm::GenerateSingleAttempt(Params, SeedToBuild, CurrentLayout);
	CurrentLayout.ValidationReport.RequestedSeed = ReplicatedMapState.RequestedSeed;
	CurrentLayout.ValidationReport.ResolvedSeed = SeedToBuild;

	// Populate WorldTransform on every PlacedRoom & Doorway (shifted by -MainEntranceLocalAnchor for Bus flush snap)
	for (FScrubbyPlacedRoom& Room : CurrentLayout.PlacedRooms)
	{
		const FVector RawCenter(
			(static_cast<double>(Room.GridOrigin.Y) + static_cast<double>(Room.SizeCells.Y) * 0.5) * CurrentLayout.CellSizeCm,
			(static_cast<double>(Room.GridOrigin.X) + static_cast<double>(Room.SizeCells.X) * 0.5) * CurrentLayout.CellSizeCm,
			Room.ElevationCm);
		const FRotator RoomRot(0.0f, static_cast<float>(Room.RotationSteps90) * 90.0f, 0.0f);
		Room.WorldTransform = LayoutLocalToWorld(RawCenter, RoomRot);
	}

	for (FScrubbyDoorwayPlacement& Door : CurrentLayout.Doorways)
	{
		const FIntPoint Delta = FScrubbyMapGenAlgorithm::DirToDelta(Door.DirectionFromRoom);
		float RoomElev = 0.0f;
		if (CurrentLayout.PlacedRooms.IsValidIndex(Door.RoomIndex))
		{
			RoomElev = CurrentLayout.PlacedRooms[Door.RoomIndex].ElevationCm;
		}
		const FVector RawDoorPos = FScrubbyMapGenAlgorithm::GridCellToLocalCenter(Door.RoomCell, CurrentLayout.CellSizeCm, RoomElev)
			+ FVector(Delta.Y, Delta.X, 0.0f) * (0.5f * CurrentLayout.CellSizeCm);
		const FRotator DoorRot(0.0f, FScrubbyMapGenAlgorithm::DirToYawDegrees(Door.DirectionFromRoom), 0.0f);
		Door.WorldTransform = LayoutLocalToWorld(RawDoorPos, DoorRot);
	}

	for (FScrubbyCorridorWindowPlacement& Win : CurrentLayout.CorridorWindows)
	{
		const FIntPoint Delta = FScrubbyMapGenAlgorithm::DirToDelta(Win.Side);
		const FVector RawWinPos = FScrubbyMapGenAlgorithm::GridCellToLocalCenter(Win.Cell, CurrentLayout.CellSizeCm, 0.0f)
			+ FVector(Delta.Y, Delta.X, 0.0f) * (0.5f * CurrentLayout.CellSizeCm);
		const FRotator WinRot(0.0f, FScrubbyMapGenAlgorithm::DirToYawDegrees(Win.Side), 0.0f);
		Win.WorldTransform = LayoutLocalToWorld(RawWinPos, WinRot);
	}

	BuildHISMGeometry(Theme);
	ApplyThemeAtmosphere(Theme);
	SpawnRoomsAndDoors(Theme);
	SpawnGeneratedLights(Theme);

	if (HasAuthority() && bSpawnGameplayActorsOnServer && GetWorld() && GetWorld()->IsGameWorld())
	{
		SpawnGameplayActorsOnServer(Theme);
	}

	if (bRebuildNavMeshAfterGenerate)
	{
		TriggerNavMeshRebuild();
	}

	LastBuiltNonce = ReplicatedMapState.GenerationNonce;
	bLocalMapBuilt = true;

	if (bDrawDebugOverlay)
	{
		DrawDebugLayout(DebugDrawDuration);
	}

	OnMapGenerated.Broadcast(SeedToBuild, CurrentLayout.ValidationReport);
	BP_OnMapGenerated(SeedToBuild, CurrentLayout.ValidationReport);

	// Report readiness to Server (Listen-Server Host directly; Clients via PlayerState RPC)
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		if (HasAuthority())
		{
			if (const APlayerController* LocalPC = GetWorld()->GetFirstPlayerController())
			{
				if (const APlayerState* LocalPS = LocalPC->GetPlayerState<APlayerState>())
				{
					ReadyPlayerIds.Add(LocalPS->GetPlayerId());
				}
			}
			ServerEvaluateAllClientsReady();
		}
		else
		{
			TrySendClientReadyToServer();
		}
	}
}

FVector AScrubbyMapGenerator::LayoutLocalToShiftedLocal(const FVector& RawLayoutLocal) const
{
	return RawLayoutLocal - CurrentLayout.MainEntranceLocalAnchor;
}

FTransform AScrubbyMapGenerator::LayoutLocalToWorld(const FVector& RawLayoutLocal, const FRotator& LocalRot) const
{
	const FTransform LocalT(LocalRot, LayoutLocalToShiftedLocal(RawLayoutLocal));
	return LocalT * GetActorTransform();
}

UHierarchicalInstancedStaticMeshComponent* AScrubbyMapGenerator::GetOrCreateHISMBucket(
	UStaticMesh* Mesh,
	UMaterialInterface* Material,
	FName BucketPrefix)
{
	UStaticMesh* EffectiveMesh = Mesh ? Mesh : FallbackUnitCubeMesh.Get();
	if (!EffectiveMesh)
	{
		return nullptr;
	}

	const FString Key = FString::Printf(
		TEXT("%s_%s_%s"),
		*BucketPrefix.ToString(),
		*EffectiveMesh->GetPathName(),
		Material ? *Material->GetPathName() : TEXT("DefaultMat"));

	if (TObjectPtr<UHierarchicalInstancedStaticMeshComponent>* Found = HISMBucketMap.Find(Key))
	{
		if (IsValid(*Found))
		{
			return *Found;
		}
	}

	const EObjectFlags CompFlags = (GetWorld() && !GetWorld()->IsGameWorld()) ? RF_Transient : RF_NoFlags;
	UHierarchicalInstancedStaticMeshComponent* NewHISM = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, CompFlags);
	if (!NewHISM)
	{
		return nullptr;
	}

	NewHISM->ComponentTags.AddUnique(ScrubbyMapGenOwnedTag);
	NewHISM->SetupAttachment(GeneratorRoot);
	NewHISM->SetStaticMesh(EffectiveMesh);
	if (Material)
	{
		NewHISM->SetMaterial(0, Material);
	}
	NewHISM->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	NewHISM->SetCanEverAffectNavigation(true);
	NewHISM->RegisterComponent();

	HISMBuckets.Add(NewHISM);
	HISMBucketMap.Add(Key, NewHISM);
	return NewHISM;
}

void AScrubbyMapGenerator::AddBoxInstance(
	UHierarchicalInstancedStaticMeshComponent* Bucket,
	const FVector& LocalCenter,
	const FVector& BoxSizeCm,
	const FRotator& LocalRot)
{
	if (!Bucket || BoxSizeCm.X <= 0.1 || BoxSizeCm.Y <= 0.1 || BoxSizeCm.Z <= 0.1)
	{
		return;
	}

	// Standard 100x100x100 cm unit cube scale
	const FVector Scale = BoxSizeCm / 100.0;
	const FTransform InstanceTransform(LocalRot, LocalCenter, Scale);
	Bucket->AddInstance(InstanceTransform, false);
	GeneratedLocalBounds += FBox::BuildAABB(LocalCenter, BoxSizeCm * 0.5);
}

void AScrubbyMapGenerator::BuildHISMGeometry(const UScrubbyMapThemeDataAsset* Theme)
{
	const float CellSize = CurrentLayout.CellSizeCm;
	const float WallH = Theme ? Theme->WallHeightCm : 360.0f;
	const float WallT = Theme ? Theme->WallThicknessCm : 25.0f;
	const float FloorT = Theme ? Theme->FloorThicknessCm : 24.0f;
	const float CeilingT = Theme ? Theme->CeilingThicknessCm : 24.0f;
	const float DoorW = FMath::Clamp(Theme ? Theme->DoorOpeningWidthCm : 140.0f, 60.0f, CellSize - 10.0f);
	const float DoorH = FMath::Clamp(Theme ? Theme->DoorOpeningHeightCm : 240.0f, 160.0f, WallH - 10.0f);

	UStaticMesh* FloorMesh = Theme ? Cast<UStaticMesh>(Theme->FloorMesh.Get()) : nullptr;
	UStaticMesh* CeilingMesh = Theme ? Cast<UStaticMesh>(Theme->CeilingMesh.Get()) : nullptr;
	UStaticMesh* WallMesh = Theme ? Cast<UStaticMesh>(Theme->WallMesh.Get()) : nullptr;
	UStaticMesh* PillarMesh = Theme ? Cast<UStaticMesh>(Theme->CornerPillarMesh.Get()) : nullptr;
	UStaticMesh* StepMesh = Theme ? Cast<UStaticMesh>(Theme->StepMesh.Get()) : nullptr;

	UMaterialInterface* DefaultFloorMat = Theme ? Cast<UMaterialInterface>(Theme->FloorMaterial.Get()) : nullptr;
	UMaterialInterface* DefaultCeilingMat = Theme ? Cast<UMaterialInterface>(Theme->CeilingMaterial.Get()) : nullptr;
	UMaterialInterface* DefaultWallMat = Theme ? Cast<UMaterialInterface>(Theme->WallMaterial.Get()) : nullptr;
	UMaterialInterface* StageFloorMat = Theme ? Cast<UMaterialInterface>(Theme->StageFloorMaterial.Get()) : nullptr;
	UMaterialInterface* WindowGlassMat = Theme ? Cast<UMaterialInterface>(Theme->LightingAndWindows.WindowGlassMaterial.Get()) : nullptr;

	UHierarchicalInstancedStaticMeshComponent* DefaultFloorHISM = GetOrCreateHISMBucket(FloorMesh, DefaultFloorMat, TEXT("Floor"));
	UHierarchicalInstancedStaticMeshComponent* DefaultCeilingHISM = GetOrCreateHISMBucket(CeilingMesh, DefaultCeilingMat, TEXT("Ceiling"));
	UHierarchicalInstancedStaticMeshComponent* DefaultWallHISM = GetOrCreateHISMBucket(WallMesh, DefaultWallMat, TEXT("Wall"));
	UHierarchicalInstancedStaticMeshComponent* PillarHISM = GetOrCreateHISMBucket(PillarMesh ? PillarMesh : WallMesh, DefaultWallMat, TEXT("Pillar"));
	UHierarchicalInstancedStaticMeshComponent* StepHISM = GetOrCreateHISMBucket(StepMesh ? StepMesh : FloorMesh, DefaultFloorMat, TEXT("Step"));
	UHierarchicalInstancedStaticMeshComponent* WindowGlassHISM = GetOrCreateHISMBucket(WallMesh, WindowGlassMat, TEXT("WindowGlass"));
	if (WindowGlassHISM)
	{
		WindowGlassHISM->SetCastShadow(false);
	}

	auto GetCellElevation = [this](const FIntPoint& Cell) -> float
	{
		if (!CurrentLayout.IsValidCoord(Cell))
		{
			return 0.0f;
		}
		const int32 RoomIdx = CurrentLayout.CellRoomIndex[CurrentLayout.ToIndex(Cell)];
		return CurrentLayout.PlacedRooms.IsValidIndex(RoomIdx) ? CurrentLayout.PlacedRooms[RoomIdx].ElevationCm : 0.0f;
	};

	// Build Doorway Lookup for fast edge checks
	struct FDoorLookupEntry
	{
		bool bIsInternalPassage = false;
		bool bIsMainEntrance = false;
		float ElevationDeltaCm = 0.0f;
	};
	TMap<FString, FDoorLookupEntry> EdgeDoorLookup;

	auto MakeEdgeKey = [](const FIntPoint& A, const FIntPoint& B) -> FString
	{
		const bool bAFirst = (A.X < B.X) || (A.X == B.X && A.Y < B.Y);
		const FIntPoint& P1 = bAFirst ? A : B;
		const FIntPoint& P2 = bAFirst ? B : A;
		return FString::Printf(TEXT("%d,%d|%d,%d"), P1.X, P1.Y, P2.X, P2.Y);
	};

	for (const FScrubbyDoorwayPlacement& Door : CurrentLayout.Doorways)
	{
		FDoorLookupEntry Entry;
		Entry.bIsInternalPassage = Door.bIsInternalPassage;
		Entry.bIsMainEntrance = Door.bIsMainEntrance;
		Entry.ElevationDeltaCm = Door.ElevationDeltaCm;
		EdgeDoorLookup.Add(MakeEdgeKey(Door.RoomCell, Door.OutsideCell), Entry);
	}

	TSet<FString> EdgeWindowLookup;
	for (const FScrubbyCorridorWindowPlacement& Win : CurrentLayout.CorridorWindows)
	{
		const FIntPoint Outside = Win.Cell + FScrubbyMapGenAlgorithm::DirToDelta(Win.Side);
		EdgeWindowLookup.Add(MakeEdgeKey(Win.Cell, Outside));
	}

	auto IsRoomShellSkipped = [this](int32 InRoomIdx) -> bool
	{
		return CurrentLayout.PlacedRooms.IsValidIndex(InRoomIdx) && CurrentLayout.PlacedRooms[InRoomIdx].bSkipGreyboxShell;
	};

	// 1. Floors, Ceilings & Stage Plinths
	for (int32 Y = 0; Y < CurrentLayout.GridHeightCells; ++Y)
	{
		for (int32 X = 0; X < CurrentLayout.GridWidthCells; ++X)
		{
			const FIntPoint Cell(X, Y);
			const int32 Idx = CurrentLayout.ToIndex(Cell);
			if (CurrentLayout.Cells[Idx] == EScrubbyMapCellType::Empty)
			{
				continue;
			}

			const int32 RoomIdx = CurrentLayout.CellRoomIndex[Idx];
			if (IsRoomShellSkipped(RoomIdx))
			{
				continue;
			}
			const float Elev = GetCellElevation(Cell);
			const FVector Center = LayoutLocalToShiftedLocal(FScrubbyMapGenAlgorithm::GridCellToLocalCenter(Cell, CellSize, Elev));

			UMaterialInterface* RoomFloorMat = DefaultFloorMat;
			UMaterialInterface* RoomCeilingMat = DefaultCeilingMat;
			if (CurrentLayout.PlacedRooms.IsValidIndex(RoomIdx))
			{
				const FScrubbyPlacedRoom& PR = CurrentLayout.PlacedRooms[RoomIdx];
				if (UMaterialInterface* OverrideFloor = PR.FloorMaterialOverride.IsNull() ? nullptr : Cast<UMaterialInterface>(PR.FloorMaterialOverride.LoadSynchronous()))
				{
					RoomFloorMat = OverrideFloor;
				}
				else if (Elev > 1.0f && StageFloorMat)
				{
					RoomFloorMat = StageFloorMat;
				}

				if (UMaterialInterface* OverrideCeiling = PR.CeilingMaterialOverride.IsNull() ? nullptr : Cast<UMaterialInterface>(PR.CeilingMaterialOverride.LoadSynchronous()))
				{
					RoomCeilingMat = OverrideCeiling;
				}
			}

			UHierarchicalInstancedStaticMeshComponent* FloorBucket = (RoomFloorMat == DefaultFloorMat)
				? DefaultFloorHISM
				: GetOrCreateHISMBucket(FloorMesh, RoomFloorMat, TEXT("FloorRoom"));
			AddBoxInstance(FloorBucket, Center - FVector(0.0, 0.0, FloorT * 0.5), FVector(CellSize, CellSize, FloorT));

			// Solid plinth underneath elevated floors (e.g., Stage +60cm) so players never see under the stage
			if (Elev > FloorT)
			{
				AddBoxInstance(
					DefaultWallHISM,
					Center - FVector(0.0, 0.0, (Elev + FloorT) * 0.5),
					FVector(CellSize, CellSize, Elev - FloorT));
			}

			if (bBuildCeilings)
			{
				UHierarchicalInstancedStaticMeshComponent* CeilingBucket = (RoomCeilingMat == DefaultCeilingMat)
					? DefaultCeilingHISM
					: GetOrCreateHISMBucket(CeilingMesh, RoomCeilingMat, TEXT("CeilingRoom"));
				AddBoxInstance(CeilingBucket, Center + FVector(0.0, 0.0, WallH + CeilingT * 0.5), FVector(CellSize, CellSize, CeilingT));
			}
		}
	}

	// 2. Canonical Walls, Doorframes, Room Material Linings & Lumen Light-Tight Corner Pillars
	static const EScrubbyCardinalDir Dirs[4] = {
		EScrubbyCardinalDir::North,
		EScrubbyCardinalDir::East,
		EScrubbyCardinalDir::South,
		EScrubbyCardinalDir::West
	};

	TSet<FIntPoint> CornerPillarVertices; // vertex (VX, VY) in 0..W x 0..H
	TMap<FIntPoint, TPair<float, float>> VertexZBounds;

	auto RecordPillarVertex = [&](const FIntPoint& Vertex, float MinZ, float MaxZ)
	{
		CornerPillarVertices.Add(Vertex);
		if (TPair<float, float>* Existing = VertexZBounds.Find(Vertex))
		{
			Existing->Key = FMath::Min(Existing->Key, MinZ);
			Existing->Value = FMath::Max(Existing->Value, MaxZ);
		}
		else
		{
			VertexZBounds.Add(Vertex, TPair<float, float>(MinZ, MaxZ));
		}
	};

	auto EmitStepsBetweenCells = [&](const FVector& ThresholdCenter, const FRotator& TowardLowerRot, float HeightDiff)
	{
		const int32 StepCount = 3;
		const float StepH = HeightDiff / static_cast<float>(StepCount);
		const float StepRun = 30.0f;
		const float StepWidth = FMath::Min(DoorW, CellSize - WallT);

		for (int32 s = 0; s < StepCount; ++s)
		{
			const float ZBottom = HeightDiff - static_cast<float>(s + 1) * StepH;
			const float ForwardDist = (static_cast<float>(s) + 0.5f) * StepRun + WallT * 0.5f;
			const FVector StepLocalPos = ThresholdCenter + TowardLowerRot.RotateVector(FVector(ForwardDist, 0.0, ZBottom + StepH * 0.5f));
			AddBoxInstance(StepHISM, StepLocalPos, FVector(StepRun, StepWidth, StepH), TowardLowerRot);
		}
	};

	TSet<FString> ProcessedEdges;

	for (int32 Y = 0; Y < CurrentLayout.GridHeightCells; ++Y)
	{
		for (int32 X = 0; X < CurrentLayout.GridWidthCells; ++X)
		{
			const FIntPoint Cell(X, Y);
			const int32 Idx = CurrentLayout.ToIndex(Cell);
			const EScrubbyMapCellType CellType = CurrentLayout.Cells[Idx];
			if (CellType == EScrubbyMapCellType::Empty)
			{
				continue;
			}

			const int32 RoomIdx = CurrentLayout.CellRoomIndex[Idx];
			const float ElevA = GetCellElevation(Cell);

			for (int32 d = 0; d < 4; ++d)
			{
				const EScrubbyCardinalDir Dir = Dirs[d];
				const FIntPoint Delta = FScrubbyMapGenAlgorithm::DirToDelta(Dir);
				const FIntPoint Neighbor = Cell + Delta;

				const FString EdgeKey = MakeEdgeKey(Cell, Neighbor);
				if (ProcessedEdges.Contains(EdgeKey))
				{
					continue;
				}
				ProcessedEdges.Add(EdgeKey);

				const bool bNeighborInBounds = CurrentLayout.IsValidCoord(Neighbor);
				const EScrubbyMapCellType NeighborType = bNeighborInBounds
					? CurrentLayout.Cells[CurrentLayout.ToIndex(Neighbor)]
					: EScrubbyMapCellType::Empty;
				const int32 NeighborRoomIdx = bNeighborInBounds
					? CurrentLayout.CellRoomIndex[CurrentLayout.ToIndex(Neighbor)]
					: INDEX_NONE;

				// Same zone (same room or two adjacent corridor cells): no wall
				if (CellType == NeighborType && RoomIdx == NeighborRoomIdx)
				{
					continue;
				}

				// Skip greybox outer shell when a room opted out (bSkipGreyboxShell)
				const bool bSkipA = IsRoomShellSkipped(RoomIdx);
				const bool bSkipB = IsRoomShellSkipped(NeighborRoomIdx);
				if ((bSkipA && NeighborType == EScrubbyMapCellType::Empty)
					|| (bSkipB && CellType == EScrubbyMapCellType::Empty)
					|| (bSkipA && bSkipB))
				{
					continue;
				}

				const float ElevB = bNeighborInBounds ? GetCellElevation(Neighbor) : 0.0f;
				const float MinZ = FMath::Min(ElevA, ElevB);
				const float MaxTopZ = FMath::Max(ElevA, ElevB) + WallH;
				const float SpanH = MaxTopZ - MinZ;

				const FVector EdgeMid = LayoutLocalToShiftedLocal(
					FScrubbyMapGenAlgorithm::GridCellToLocalCenter(Cell, CellSize, 0.0f)
					+ FVector(Delta.Y, Delta.X, 0.0f) * (0.5f * CellSize));
				const FRotator EdgeRot(0.0f, FScrubbyMapGenAlgorithm::DirToYawDegrees(Dir), 0.0f);

				// Edge endpoint grid vertices for Lumen light-tight pillars
				FIntPoint Vert1(X, Y);
				FIntPoint Vert2(X, Y);
				switch (Dir)
				{
				case EScrubbyCardinalDir::North:
					Vert1 = FIntPoint(X, Y + 1);
					Vert2 = FIntPoint(X + 1, Y + 1);
					break;
				case EScrubbyCardinalDir::South:
					Vert1 = FIntPoint(X, Y);
					Vert2 = FIntPoint(X + 1, Y);
					break;
				case EScrubbyCardinalDir::East:
					Vert1 = FIntPoint(X + 1, Y);
					Vert2 = FIntPoint(X + 1, Y + 1);
					break;
				case EScrubbyCardinalDir::West:
				default:
					Vert1 = FIntPoint(X, Y);
					Vert2 = FIntPoint(X, Y + 1);
					break;
				}

				const FDoorLookupEntry* DoorEntry = EdgeDoorLookup.Find(EdgeKey);
				if (DoorEntry && DoorEntry->bIsInternalPassage)
				{
					// Internal passage: no wall, emit steps if elevation changes (e.g. Auditorium -> Stage)
					if (FMath::Abs(ElevA - ElevB) > 5.0f)
					{
						const FRotator TowardLower = (ElevA > ElevB)
							? EdgeRot
							: FRotator(0.0f, FScrubbyMapGenAlgorithm::DirToYawDegrees(FScrubbyMapGenAlgorithm::OppositeDir(Dir)), 0.0f);
						EmitStepsBetweenCells(EdgeMid, TowardLower, FMath::Abs(ElevA - ElevB));
					}
					continue;
				}

				RecordPillarVertex(Vert1, MinZ - FloorT, MaxTopZ + CeilingT);
				RecordPillarVertex(Vert2, MinZ - FloorT, MaxTopZ + CeilingT);

				if (DoorEntry)
				{
					// Doorframe cutout: left jamb, right jamb, and top header
					const float JambW = (CellSize - DoorW) * 0.5f;
					const float JambOffsetY = (DoorW + JambW) * 0.5f;
					const float DoorBaseZ = FMath::Max(ElevA, ElevB);
					const float JambCenterZ = MinZ + ((DoorBaseZ - MinZ) + DoorH) * 0.5f;
					const float JambHeight = (DoorBaseZ - MinZ) + DoorH;

					AddBoxInstance(
						DefaultWallHISM,
						EdgeMid + EdgeRot.RotateVector(FVector(0.0, -JambOffsetY, JambCenterZ)),
						FVector(WallT, JambW, JambHeight),
						EdgeRot);
					AddBoxInstance(
						DefaultWallHISM,
						EdgeMid + EdgeRot.RotateVector(FVector(0.0, JambOffsetY, JambCenterZ)),
						FVector(WallT, JambW, JambHeight),
						EdgeRot);

					const float HeaderBottomZ = DoorBaseZ + DoorH;
					const float HeaderH = MaxTopZ - HeaderBottomZ;
					if (HeaderH > 1.0f)
					{
						AddBoxInstance(
							DefaultWallHISM,
							EdgeMid + FVector(0.0, 0.0, (HeaderBottomZ + MaxTopZ) * 0.5f),
							FVector(WallT, CellSize, HeaderH),
							EdgeRot);
					}

					// Backstage/exterior steps if doorway crosses elevation (e.g., Stage -> Backstage corridor)
					if (FMath::Abs(ElevA - ElevB) > 5.0f && !DoorEntry->bIsMainEntrance)
					{
						const FRotator TowardLower = (ElevA > ElevB)
							? EdgeRot
							: FRotator(0.0f, FScrubbyMapGenAlgorithm::DirToYawDegrees(FScrubbyMapGenAlgorithm::OppositeDir(Dir)), 0.0f);
						EmitStepsBetweenCells(EdgeMid, TowardLower, FMath::Abs(ElevA - ElevB));
					}
				}
				else
				{
					const bool bHasCorridorWindow = EdgeWindowLookup.Contains(EdgeKey);
					if (bHasCorridorWindow && Theme)
					{
						const float WinW = FMath::Clamp(Theme->LightingAndWindows.WindowWidthCm, 40.0f, CellSize - 20.0f);
						const float WinSill = FMath::Clamp(Theme->LightingAndWindows.WindowSillHeightCm, 10.0f, WallH - 60.0f);
						const float WinH = FMath::Clamp(Theme->LightingAndWindows.WindowHeightCm, 40.0f, WallH - WinSill - 10.0f);
						const float JambW = (CellSize - WinW) * 0.5f;
						const float JambOffsetY = (WinW + JambW) * 0.5f;

						// Sill wall below window
						AddBoxInstance(DefaultWallHISM, EdgeMid + FVector(0.0, 0.0, MinZ + WinSill * 0.5f), FVector(WallT, CellSize, WinSill), EdgeRot);
						// Header wall above window
						const float TopBottom = MinZ + WinSill + WinH;
						const float TopH = MaxTopZ - TopBottom;
						if (TopH > 1.0f)
						{
							AddBoxInstance(DefaultWallHISM, EdgeMid + FVector(0.0, 0.0, (TopBottom + MaxTopZ) * 0.5f), FVector(WallT, CellSize, TopH), EdgeRot);
						}
						// Left & Right window jambs
						AddBoxInstance(DefaultWallHISM, EdgeMid + EdgeRot.RotateVector(FVector(0.0, -JambOffsetY, MinZ + WinSill + WinH * 0.5f)), FVector(WallT, JambW, WinH), EdgeRot);
						AddBoxInstance(DefaultWallHISM, EdgeMid + EdgeRot.RotateVector(FVector(0.0, JambOffsetY, MinZ + WinSill + WinH * 0.5f)), FVector(WallT, JambW, WinH), EdgeRot);
						// Translucent glass pane (no shadows)
						AddBoxInstance(WindowGlassHISM, EdgeMid + FVector(0.0, 0.0, MinZ + WinSill + WinH * 0.5f), FVector(6.0f, WinW, WinH), EdgeRot);
					}
					else
					{
						// Solid wall
						AddBoxInstance(
							DefaultWallHISM,
							EdgeMid + FVector(0.0, 0.0, (MinZ + MaxTopZ) * 0.5f),
							FVector(WallT, CellSize, SpanH),
							EdgeRot);
					}

					// Optional inward-facing room wall lining if the room overrides WallMaterial
					auto TryEmitRoomWallLining = [&](int32 SideRoomIdx, const FRotator& OutwardRot)
					{
						if (!CurrentLayout.PlacedRooms.IsValidIndex(SideRoomIdx))
						{
							return;
						}
						UMaterialInterface* RoomWallMat = CurrentLayout.PlacedRooms[SideRoomIdx].WallMaterialOverride.IsNull()
							? nullptr
							: Cast<UMaterialInterface>(CurrentLayout.PlacedRooms[SideRoomIdx].WallMaterialOverride.LoadSynchronous());
						if (!RoomWallMat || RoomWallMat == DefaultWallMat)
						{
							return;
						}
						UHierarchicalInstancedStaticMeshComponent* LiningHISM = GetOrCreateHISMBucket(WallMesh, RoomWallMat, TEXT("WallLining"));
						const float LiningT = 2.5f;
						const float RoomElev = CurrentLayout.PlacedRooms[SideRoomIdx].ElevationCm;
						const FVector InwardOffset = OutwardRot.RotateVector(FVector(-(WallT * 0.5f + LiningT * 0.5f), 0.0, RoomElev + WallH * 0.5f));
						AddBoxInstance(LiningHISM, EdgeMid + InwardOffset, FVector(LiningT, CellSize - WallT, WallH), OutwardRot);
					};

					TryEmitRoomWallLining(RoomIdx, EdgeRot);
					TryEmitRoomWallLining(NeighborRoomIdx, FRotator(0.0f, FScrubbyMapGenAlgorithm::DirToYawDegrees(FScrubbyMapGenAlgorithm::OppositeDir(Dir)), 0.0f));
				}
			}
		}
	}

	// 3. Lumen Light-Tight Corner Pillars at every wall vertex
	for (const FIntPoint& Vertex : CornerPillarVertices)
	{
		const TPair<float, float>* ZBound = VertexZBounds.Find(Vertex);
		const float MinZ = ZBound ? ZBound->Key : -FloorT;
		const float MaxZ = ZBound ? ZBound->Value : (WallH + CeilingT);
		const float PillarH = FMath::Max(10.0f, MaxZ - MinZ);

		const FVector RawVertexLocal(
			static_cast<double>(Vertex.Y) * CellSize,
			static_cast<double>(Vertex.X) * CellSize,
			(MinZ + MaxZ) * 0.5);
		AddBoxInstance(PillarHISM, LayoutLocalToShiftedLocal(RawVertexLocal), FVector(WallT, WallT, PillarH));
	}

	// 4. Static Mesh Corridor Props (HISM)
	for (const FScrubbyCorridorPropInstance& Prop : CurrentLayout.CorridorProps)
	{
		if (!Theme || !Theme->CorridorPropRules.IsValidIndex(Prop.RuleIndex))
		{
			continue;
		}
		const FScrubbyCorridorPropRule& Rule = Theme->CorridorPropRules[Prop.RuleIndex];
		UStaticMesh* PropMesh = Cast<UStaticMesh>(Rule.PropMesh.Get());
		if (!PropMesh)
		{
			continue;
		}

		UHierarchicalInstancedStaticMeshComponent* PropHISM = GetOrCreateHISMBucket(PropMesh, nullptr, TEXT("CorridorProp"));
		if (PropHISM)
		{
			const FTransform ShiftedLocal(Prop.LocalTransform.GetRotation(), LayoutLocalToShiftedLocal(Prop.LocalTransform.GetLocation()), Prop.LocalTransform.GetScale3D());
			PropHISM->AddInstance(ShiftedLocal, false);
		}
	}
}

void AScrubbyMapGenerator::ApplyThemeAtmosphere(const UScrubbyMapThemeDataAsset* Theme)
{
	if (!Theme)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FScrubbyMapThemeAtmospherePreset& Atmo = Theme->Atmosphere;
	if (Atmo.bApplyAtmosphere)
	{
		for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
		{
			if (UExponentialHeightFogComponent* FogComp = It->GetComponent())
			{
				FogComp->SetFogInscatteringColor(Atmo.FogInscatteringColor);
				FogComp->SetFogDensity(Atmo.FogDensity);
				FogComp->SetFogHeightFalloff(Atmo.FogHeightFalloff);
			}
			break;
		}

		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			if (USkyLightComponent* SkyComp = It->GetLightComponent())
			{
				SkyComp->SetLightColor(Atmo.SkyLightColor);
				SkyComp->SetIntensity(Atmo.SkyLightIntensity);
			}
			break;
		}

		for (TActorIterator<APostProcessVolume> It(World); It; ++It)
		{
			if (It->bUnbound)
			{
				It->Settings.bOverride_SceneColorTint = true;
				It->Settings.SceneColorTint = Atmo.PostProcessTint;
				It->Settings.bOverride_AutoExposureBias = true;
				It->Settings.AutoExposureBias = Atmo.ExposureBias;
				break;
			}
		}
	}

	if (World->IsGameWorld() && AmbienceAudioComponent)
	{
		if (USoundBase* AmbSound = Cast<USoundBase>(Atmo.BackgroundAmbienceSound.Get()))
		{
			AmbienceAudioComponent->SetSound(AmbSound);
			AmbienceAudioComponent->SetVolumeMultiplier(Atmo.AmbienceVolume);
			AmbienceAudioComponent->Play();
		}
	}
}

void AScrubbyMapGenerator::SpawnRoomsAndDoors(const UScrubbyMapThemeDataAsset* Theme)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	auto SpawnClassWithReplicationGuard = [this, World](UClass* ActorClass, const FTransform& WorldT) -> AActor*
	{
		if (!ActorClass)
		{
			return nullptr;
		}
		const AActor* CDO = Cast<AActor>(ActorClass->GetDefaultObject());
		const bool bClassReplicates = CDO && CDO->GetIsReplicated();

		// Critical multiplayer rule: replicated classes spawn ONLY on Server; non-replicated shells spawn locally on all machines.
		if (bClassReplicates && !HasAuthority())
		{
			return nullptr;
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = this;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (!World->IsGameWorld())
		{
			SpawnParams.ObjectFlags |= RF_Transient;
		}
		AActor* Spawned = World->SpawnActor<AActor>(ActorClass, WorldT, SpawnParams);
		if (Spawned)
		{
			Spawned->Tags.AddUnique(ScrubbyMapGenOwnedTag);
			if (bClassReplicates)
			{
				SpawnedServerActors.Add(Spawned);
			}
			else
			{
				SpawnedLocalActors.Add(Spawned);
			}
		}
		return Spawned;
	};

	const int32 Seed = ReplicatedMapState.ResolvedSeed;

	// 1. Room Prefabs
	for (const FScrubbyPlacedRoom& Room : CurrentLayout.PlacedRooms)
	{
		AActor* SpawnedRoom = nullptr;
		if (UClass* PrefabClass = Room.RoomPrefabClass.Get())
		{
			SpawnedRoom = SpawnClassWithReplicationGuard(PrefabClass, Room.WorldTransform);
			if (SpawnedRoom && SpawnedRoom->GetClass()->ImplementsInterface(UScrubbyMapRoomInterface::StaticClass()))
			{
				TArray<FScrubbyDoorwayPlacement> RoomDoors;
				for (const FScrubbyDoorwayPlacement& D : CurrentLayout.Doorways)
				{
					if (D.RoomIndex == Room.RoomIndex)
					{
						RoomDoors.Add(D);
					}
				}
				IScrubbyMapRoomInterface::Execute_OnMapRoomInitialized(SpawnedRoom, Room, RoomDoors, Seed);
			}
		}

		BP_OnRoomSpawned(Room, SpawnedRoom);
	}

	// 2. Doors (skip internal passages)
	UClass* DefaultDoorClass = Theme ? Theme->DoorActorClass.Get() : nullptr;
	UClass* MainDoorClass = (Theme && Theme->MainEntranceDoorActorClass.Get())
		? Theme->MainEntranceDoorActorClass.Get()
		: DefaultDoorClass;

	for (const FScrubbyDoorwayPlacement& Door : CurrentLayout.Doorways)
	{
		if (Door.bIsInternalPassage)
		{
			continue;
		}

		UClass* DoorClass = Door.bIsMainEntrance ? MainDoorClass : DefaultDoorClass;
		AActor* SpawnedDoor = SpawnClassWithReplicationGuard(DoorClass, Door.WorldTransform);
		BP_OnDoorwaySpawned(Door, SpawnedDoor);
	}

	// 3. Actor-Based Corridor Props (when PropActorClass is specified instead of PropMesh)
	for (const FScrubbyCorridorPropInstance& Prop : CurrentLayout.CorridorProps)
	{
		if (!Theme || !Theme->CorridorPropRules.IsValidIndex(Prop.RuleIndex))
		{
			continue;
		}
		UClass* PropActorClass = Theme->CorridorPropRules[Prop.RuleIndex].PropActorClass.Get();
		if (PropActorClass)
		{
			const FTransform WorldT = FTransform(Prop.LocalTransform.GetRotation(), LayoutLocalToShiftedLocal(Prop.LocalTransform.GetLocation()), Prop.LocalTransform.GetScale3D())
				* GetActorTransform();
			SpawnClassWithReplicationGuard(PropActorClass, WorldT);
		}
	}
}

void AScrubbyMapGenerator::SpawnGeneratedLights(const UScrubbyMapThemeDataAsset* Theme)
{
	if (!Theme || !GetWorld())
	{
		return;
	}

	const FScrubbyMapLightingAndWindowConfig& LightCfg = Theme->LightingAndWindows;
	const float CellSize = CurrentLayout.CellSizeCm;

	// 1. Exterior Moonlight SpotLights shining inward through generated corridor windows
	if (LightCfg.bSpawnMoonlightSpotLights)
	{
		for (const FScrubbyCorridorWindowPlacement& Win : CurrentLayout.CorridorWindows)
		{
			const FIntPoint Delta = FScrubbyMapGenAlgorithm::DirToDelta(Win.Side);
			const FVector OutwardLocal(static_cast<double>(Delta.Y), static_cast<double>(Delta.X), 0.0);
			const FVector CellCenterLocal = LayoutLocalToShiftedLocal(
				FScrubbyMapGenAlgorithm::GridCellToLocalCenter(Win.Cell, CellSize, 0.0f));

			const EObjectFlags CompFlags = !GetWorld()->IsGameWorld() ? RF_Transient : RF_NoFlags;
			USpotLightComponent* MoonLight = NewObject<USpotLightComponent>(this, NAME_None, CompFlags);
			if (!MoonLight)
			{
				continue;
			}
			MoonLight->ComponentTags.AddUnique(ScrubbyMapGenOwnedTag);
			MoonLight->SetupAttachment(GeneratorRoot);
			MoonLight->SetMobility(EComponentMobility::Movable);
			MoonLight->SetRelativeLocation(CellCenterLocal + OutwardLocal * (CellSize * 1.09) + FVector(0.0, 0.0, 327.0));
			MoonLight->SetRelativeRotation((-OutwardLocal + FVector(0.0, 0.0, -0.92)).Rotation());
			MoonLight->SetIntensityUnits(ELightUnits::Candelas);
			MoonLight->SetIntensity(LightCfg.MoonlightIntensityCandelas);
			MoonLight->SetLightColor(LightCfg.MoonlightColor);
			MoonLight->SetInnerConeAngle(21.0f);
			MoonLight->SetOuterConeAngle(36.0f);
			MoonLight->SetAttenuationRadius(620.0f);
			MoonLight->SetSourceRadius(4.0f);
			MoonLight->SetCastShadows(true);
			MoonLight->MaxDrawDistance = 1850.0f;
			MoonLight->MaxDistanceFadeRange = 450.0f;
			MoonLight->RegisterComponent();
			SpawnedGeneratedLights.Add(MoonLight);
		}
	}

	// 2. Shadowless Interior PointLights inside random rooms and spaced corridors
	if (LightCfg.bSpawnInteriorPointLights)
	{
		auto SpawnLampAtLocal = [this, &LightCfg](const FVector& LocalPos, float Intensity)
		{
			const EObjectFlags CompFlags = !GetWorld()->IsGameWorld() ? RF_Transient : RF_NoFlags;
			UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this, NAME_None, CompFlags);
			if (!Lamp)
			{
				return;
			}
			Lamp->ComponentTags.AddUnique(ScrubbyMapGenOwnedTag);
			Lamp->SetupAttachment(GeneratorRoot);
			Lamp->SetMobility(EComponentMobility::Movable);
			Lamp->SetRelativeLocation(LocalPos);
			Lamp->SetLightColor(LightCfg.InteriorLightColor);
			Lamp->SetIntensityUnits(ELightUnits::Candelas);
			Lamp->SetIntensity(Intensity);
			Lamp->SetAttenuationRadius(520.0f);
			Lamp->SetCastShadows(false);
			Lamp->RegisterComponent();
			SpawnedGeneratedLights.Add(Lamp);
		};

		for (const FScrubbyPlacedRoom& Room : CurrentLayout.PlacedRooms)
		{
			if (Room.bIsFixedRoom || Room.bSkipGreyboxShell)
			{
				continue;
			}
			const FVector RoomLocal = GetActorTransform().InverseTransformPosition(Room.WorldTransform.GetLocation());
			SpawnLampAtLocal(RoomLocal + FVector(0.0, 0.0, 290.0), LightCfg.RoomLightIntensityCandelas);
		}

		TArray<FIntPoint> LitCells;
		const int32 MinDistSq = FMath::Square(FMath::Max(1, LightCfg.MinCorridorLightSpacingCells));
		for (int32 Y = 0; Y < CurrentLayout.GridHeightCells; ++Y)
		{
			for (int32 X = 0; X < CurrentLayout.GridWidthCells; ++X)
			{
				const FIntPoint C(X, Y);
				if (CurrentLayout.Cells[CurrentLayout.ToIndex(C)] != EScrubbyMapCellType::Corridor)
				{
					continue;
				}
				const bool bTooClose = LitCells.ContainsByPredicate([&C, MinDistSq](const FIntPoint& Other)
				{
					const int32 DX = C.X - Other.X;
					const int32 DY = C.Y - Other.Y;
					return (DX * DX + DY * DY) < MinDistSq;
				});
				if (!bTooClose)
				{
					LitCells.Add(C);
					const FVector CellLocal = LayoutLocalToShiftedLocal(
						FScrubbyMapGenAlgorithm::GridCellToLocalCenter(C, CellSize, 290.0f));
					SpawnLampAtLocal(CellLocal, LightCfg.CorridorLightIntensityCandelas);
				}
			}
		}
	}
}

void AScrubbyMapGenerator::SpawnGameplayActorsOnServer(const UScrubbyMapThemeDataAsset* Theme)
{
	if (!HasAuthority() || !Theme)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FRandomStream Stream(ReplicatedMapState.ResolvedSeed + 997);

	float TaskMultiplier = 1.0f;
	float BreakableMultiplier = 1.0f;
	if (const FScrubbyMapDifficultyModifier* Mod = Theme->DifficultyModifiers.Find(ReplicatedMapState.Difficulty))
	{
		TaskMultiplier = Mod->CleaningTaskCountMultiplier;
		BreakableMultiplier = Mod->BreakableCountMultiplier;
	}

	auto GatherAllMarkers = [this]() -> TArray<UScrubbyMapMarkerComponent*>
	{
		TArray<UScrubbyMapMarkerComponent*> Markers;
		auto CollectFromList = [&Markers](const TArray<TObjectPtr<AActor>>& Actors)
		{
			for (AActor* Actor : Actors)
			{
				if (!IsValid(Actor))
				{
					continue;
				}
				TInlineComponentArray<UScrubbyMapMarkerComponent*> CompList;
				Actor->GetComponents<UScrubbyMapMarkerComponent>(CompList);
				Markers.Append(CompList);
			}
		};
		CollectFromList(SpawnedLocalActors);
		CollectFromList(SpawnedServerActors);
		return Markers;
	};

	const TArray<UScrubbyMapMarkerComponent*> AllMarkers = GatherAllMarkers();

	auto SpawnServerActor = [this, World](UClass* ClassToSpawn, const FTransform& WorldT) -> AActor*
	{
		if (!ClassToSpawn)
		{
			return nullptr;
		}
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		AActor* Spawned = World->SpawnActor<AActor>(ClassToSpawn, WorldT, Params);
		if (Spawned)
		{
			SpawnedServerActors.Add(Spawned);
		}
		return Spawned;
	};

	auto PickRandomClass = [&Stream](const TArray<TSoftClassPtr<AActor>>& Pool) -> UClass*
	{
		TArray<UClass*> ValidClasses;
		for (const TSoftClassPtr<AActor>& Soft : Pool)
		{
			if (UClass* Loaded = Soft.Get())
			{
				ValidClasses.Add(Loaded);
			}
		}
		if (ValidClasses.IsEmpty())
		{
			return nullptr;
		}
		return ValidClasses[Stream.RandRange(0, ValidClasses.Num() - 1)];
	};

	// 1. Spawn Patrol Waypoints (ATargetPoint tagged "GhostPatrol") at every room center + corridor junctions + markers
	auto SpawnPatrolTarget = [this, World](const FVector& WorldLoc)
	{
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ATargetPoint* Point = World->SpawnActor<ATargetPoint>(ATargetPoint::StaticClass(), WorldLoc + FVector(0.0, 0.0, 30.0), FRotator::ZeroRotator, Params))
		{
			Point->Tags.AddUnique(TEXT("GhostPatrol"));
			SpawnedPatrolTargets.Add(Point);
		}
	};

	bool bHasExplicitPatrolMarkers = false;
	for (UScrubbyMapMarkerComponent* Marker : AllMarkers)
	{
		if (IsValid(Marker) && Marker->MarkerType == EScrubbyMapMarkerType::GhostPatrolWaypoint)
		{
			SpawnPatrolTarget(Marker->GetComponentLocation());
			bHasExplicitPatrolMarkers = true;
		}
	}

	if (!bHasExplicitPatrolMarkers)
	{
		for (const FScrubbyPlacedRoom& Room : CurrentLayout.PlacedRooms)
		{
			SpawnPatrolTarget(Room.WorldTransform.GetLocation());
		}

		for (int32 i = 0; i < CurrentLayout.Cells.Num(); ++i)
		{
			if (CurrentLayout.Cells[i] == EScrubbyMapCellType::Corridor
				&& CurrentLayout.CellCorridorKind.IsValidIndex(i)
				&& CurrentLayout.CellCorridorKind[i] == EScrubbyCorridorCellKind::Junction)
			{
				const FIntPoint Cell(i % CurrentLayout.GridWidthCells, i / CurrentLayout.GridWidthCells);
				SpawnPatrolTarget(GridCellToWorldCenter(Cell, 0.0f));
			}
		}
	}

	// 2. Spawn Marker-Driven Cleaning Tasks + Breakable Collectibles
	TSet<AActor*> RoomsWithTaskMarkers;
	TArray<UScrubbyMapMarkerComponent*> BreakableMarkers;

	for (UScrubbyMapMarkerComponent* Marker : AllMarkers)
	{
		if (!IsValid(Marker))
		{
			continue;
		}

		UClass* ChosenClass = Marker->ActorClassOverride.Get();
		bool bIsCleanable = false;

		switch (Marker->MarkerType)
		{
		case EScrubbyMapMarkerType::CleaningTask_Stain:
			if (!ChosenClass) { ChosenClass = PickRandomClass(Theme->StainClasses); }
			bIsCleanable = true;
			break;
		case EScrubbyMapMarkerType::CleaningTask_Cobweb:
			if (!ChosenClass) { ChosenClass = PickRandomClass(Theme->CobwebClasses); }
			bIsCleanable = true;
			break;
		case EScrubbyMapMarkerType::CleaningTask_Garbage:
			if (!ChosenClass) { ChosenClass = PickRandomClass(Theme->GarbageClasses); }
			bIsCleanable = true;
			break;
		case EScrubbyMapMarkerType::BreakableCollectible:
			BreakableMarkers.Add(Marker);
			break;
		default:
			break;
		}

		if (bIsCleanable && ChosenClass)
		{
			RoomsWithTaskMarkers.Add(Marker->GetOwner());
			if (AActor* TaskActor = SpawnServerActor(ChosenClass, Marker->GetComponentTransform()))
			{
				if (UScrubbyCleanableComponent* CleanComp = TaskActor->FindComponentByClass<UScrubbyCleanableComponent>())
				{
					// Weight and mandatory state are driven by component defaults/markers
					(void)CleanComp;
				}
			}
		}
	}

	// Greybox fallback cleaning spots for rooms without authored markers yet
	const int32 FallbackPerRoom = FMath::RoundToInt(static_cast<float>(Theme->FallbackCleanablesPerRoom) * TaskMultiplier);
	if (FallbackPerRoom > 0)
	{
		const bool bAnyCleanableClasses = !Theme->StainClasses.IsEmpty() || !Theme->GarbageClasses.IsEmpty() || !Theme->CobwebClasses.IsEmpty();
		if (bAnyCleanableClasses)
		{
			for (const FScrubbyPlacedRoom& Room : CurrentLayout.PlacedRooms)
			{
				if (Room.bIsStartRoom)
				{
					continue;
				}

				for (int32 i = 0; i < FallbackPerRoom; ++i)
				{
					UClass* TaskClass = (i % 2 == 0)
						? PickRandomClass(Theme->StainClasses)
						: PickRandomClass(Theme->GarbageClasses);
					if (!TaskClass)
					{
						TaskClass = PickRandomClass(Theme->StainClasses);
					}
					if (!TaskClass)
					{
						TaskClass = PickRandomClass(Theme->GarbageClasses);
					}
					if (!TaskClass)
					{
						continue;
					}

					const float OffsetX = Stream.FRandRange(-0.35f, 0.35f) * static_cast<float>(Room.SizeCells.Y) * CurrentLayout.CellSizeCm;
					const float OffsetY = Stream.FRandRange(-0.35f, 0.35f) * static_cast<float>(Room.SizeCells.X) * CurrentLayout.CellSizeCm;
					const FVector Loc = Room.WorldTransform.GetLocation() + Room.WorldTransform.GetRotation().RotateVector(FVector(OffsetX, OffsetY, 2.0));
					SpawnServerActor(TaskClass, FTransform(FRotator(0.0f, Stream.FRandRange(0.0f, 360.0f), 0.0f), Loc));
				}
			}
		}
	}

	// Spawn Breakable Collectibles up to difficulty-scaled cap
	const int32 TargetBreakables = FMath::RoundToInt(static_cast<float>(Theme->MaxBreakablesPerMap) * BreakableMultiplier);
	if (TargetBreakables > 0 && BreakableMarkers.Num() > 0)
	{
		for (int32 i = BreakableMarkers.Num() - 1; i > 0; --i)
		{
			BreakableMarkers.Swap(i, Stream.RandRange(0, i));
		}

		const int32 Count = FMath::Min(TargetBreakables, BreakableMarkers.Num());
		for (int32 i = 0; i < Count; ++i)
		{
			UScrubbyMapMarkerComponent* Marker = BreakableMarkers[i];
			UClass* BreakClass = Marker->ActorClassOverride.Get()
				? Marker->ActorClassOverride.Get()
				: PickRandomClass(Theme->BreakableCollectibleClasses);
			if (BreakClass)
			{
				SpawnServerActor(BreakClass, Marker->GetComponentTransform());
			}
		}
	}

	// Refresh CleaningProgress totals so dynamically spawned tasks register cleanly
	if (UScrubbyCleaningProgressComponent* ProgressComp = UScrubbyCleaningProgressComponent::FindInWorld(this))
	{
		ProgressComp->RefreshTotalsFromWorld();
	}
}

void AScrubbyMapGenerator::ServerActivateGeneratedGhosts()
{
	if (!HasAuthority() || bGhostsActivated)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	bGhostsActivated = true;

	const UScrubbyMapThemeDataAsset* Theme = ActiveLoadedTheme ? ActiveLoadedTheme.Get() : ResolveFallbackTransientTheme();
	if (Theme && GhostSpawnDirector)
	{
		GhostSpawnDirector->StartDirector(
			Theme,
			CurrentLayout,
			GetActorTransform(),
			ReplicatedMapState.Difficulty,
			ReplicatedMapState.ResolvedSeed);
	}
}

void AScrubbyMapGenerator::TriggerNavMeshRebuild()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
	{
		if (GeneratedLocalBounds.IsValid)
		{
			const FBox WorldBounds = GeneratedLocalBounds.TransformBy(GetActorTransform()).ExpandBy(FVector(300.0, 300.0, 300.0));
			NavSys->AddDirtyArea(WorldBounds, ENavigationDirtyFlag::All);
		}
		NavSys->Build();
	}
}

void AScrubbyMapGenerator::TrySendClientReadyToServer()
{
	if (HasAuthority() || !bLocalMapBuilt)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (const APlayerController* LocalPC = World->GetFirstPlayerController())
	{
		if (AScrubbyMissionPlayerState* MissionPS = LocalPC->GetPlayerState<AScrubbyMissionPlayerState>())
		{
			World->GetTimerManager().ClearTimer(ClientReadyRetryTimerHandle);
			MissionPS->Server_NotifyClientMapReady(ReplicatedMapState.GenerationNonce);
			return;
		}
	}

	// PlayerState may not have replicated yet immediately after travel; retry briefly.
	World->GetTimerManager().SetTimer(
		ClientReadyRetryTimerHandle,
		this,
		&AScrubbyMapGenerator::TrySendClientReadyToServer,
		0.15f,
		false);
}

void AScrubbyMapGenerator::ServerNotifyClientReady(int32 PlayerId, int32 BuiltNonce)
{
	if (!HasAuthority() || !ReplicatedMapState.bIsGenerated || BuiltNonce != ReplicatedMapState.GenerationNonce)
	{
		return;
	}

	ReadyPlayerIds.Add(PlayerId);
	ServerEvaluateAllClientsReady();
}

void AScrubbyMapGenerator::ServerEvaluateAllClientsReady()
{
	if (!HasAuthority() || ReplicatedMapState.bAllClientsReady || !bLocalMapBuilt)
	{
		return;
	}

	UWorld* World = GetWorld();
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	if (!GS)
	{
		return;
	}

	int32 ExpectedPlayers = 0;
	int32 ReadyCount = 0;

	for (const APlayerState* PS : GS->PlayerArray)
	{
		if (!IsValid(PS) || PS->IsOnlyASpectator())
		{
			continue;
		}
		++ExpectedPlayers;
		if (ReadyPlayerIds.Contains(PS->GetPlayerId()))
		{
			++ReadyCount;
		}
	}

	if (ExpectedPlayers > 0 && ReadyCount >= ExpectedPlayers)
	{
		World->GetTimerManager().ClearTimer(ClientReadyTimeoutTimerHandle);
		ReplicatedMapState.bAllClientsReady = true;
		OnRep_MapSeedState();
		ForceNetUpdate();

		if (bActivateGhostsWhenBusDoorUnlocks)
		{
			ServerActivateGeneratedGhosts();
		}
	}
}

void AScrubbyMapGenerator::HandleClientReadyTimeout()
{
	if (!HasAuthority() || ReplicatedMapState.bAllClientsReady)
	{
		return;
	}

	UE_LOG(LogScrubbyBooGame, Warning,
		TEXT("[MapGen] Client readiness timeout (%.1fs) reached; unlocking Bus airlock for %d ready clients."),
		ClientReadyTimeoutSeconds,
		ReadyPlayerIds.Num());

	ReplicatedMapState.bAllClientsReady = true;
	OnRep_MapSeedState();
	ForceNetUpdate();

	if (bActivateGhostsWhenBusDoorUnlocks)
	{
		ServerActivateGeneratedGhosts();
	}
}

void AScrubbyMapGenerator::EditorGeneratePreview()
{
#if WITH_EDITOR
	const UScrubbyMapThemeDataAsset* EffectiveTheme = DefaultTheme ? DefaultTheme.Get() : ResolveFallbackTransientTheme();
	if (EffectiveTheme)
	{
		EffectiveTheme->LoadRoomPrefabClassesSynchronous();
	}
	const FScrubbyMapGenSolverParams Params = FScrubbyMapGenSolverParams::FromTheme(EffectiveTheme, EScrubbyMissionDifficulty::Normal);

	const int32 ReqSeed = (PreviewSeed != 0) ? PreviewSeed : 2026;
	FScrubbyMapGenLayout ValidatedLayout;
	FScrubbyMapGenAlgorithm::GenerateValidatedLayout(Params, ReqSeed, ValidatedLayout);

	ReplicatedMapState.ThemeAssetPath = DefaultTheme ? FSoftObjectPath(DefaultTheme.Get()) : FSoftObjectPath();
	ReplicatedMapState.RequestedSeed = ReqSeed;
	ReplicatedMapState.ResolvedSeed = (ValidatedLayout.ValidationReport.ResolvedSeed != 0)
		? ValidatedLayout.ValidationReport.ResolvedSeed
		: ReqSeed;
	ReplicatedMapState.Difficulty = EScrubbyMissionDifficulty::Normal;
	++ReplicatedMapState.GenerationNonce;
	ReplicatedMapState.bIsGenerated = true;
	ReplicatedMapState.bAllClientsReady = true;

	StartAsyncLoadAndBuild();
#endif
}

void AScrubbyMapGenerator::EditorNextSeedPreview()
{
#if WITH_EDITOR
	PreviewSeed = (PreviewSeed == 0) ? 2026 : (PreviewSeed + 1);
	EditorGeneratePreview();
#endif
}

void AScrubbyMapGenerator::EditorClearPreview()
{
#if WITH_EDITOR
	ClearGeneratedMap();
	ReplicatedMapState.bIsGenerated = false;
	ReplicatedMapState.bAllClientsReady = false;
#endif
}

void AScrubbyMapGenerator::EditorValidateSeedBatch()
{
#if WITH_EDITOR
	const UScrubbyMapThemeDataAsset* EffectiveTheme = DefaultTheme ? DefaultTheme.Get() : ResolveFallbackTransientTheme();
	if (EffectiveTheme)
	{
		EffectiveTheme->LoadRoomPrefabClassesSynchronous();
	}
	const FScrubbyMapGenSolverParams Params = FScrubbyMapGenSolverParams::FromTheme(EffectiveTheme, EScrubbyMissionDifficulty::Normal);

	const int32 StartSeed = (PreviewSeed != 0) ? PreviewSeed : 2026;
	const int32 BatchCount = 50;
	int32 PassCount = 0;
	int32 TotalAttempts = 0;
	float SumCorridorMeters = 0.0f;
	int32 SumDeadEnds = 0;
	int32 SumHubLoops = 0;
	float SumMaxWalk = 0.0f;

	for (int32 i = 0; i < BatchCount; ++i)
	{
		FScrubbyMapGenLayout Layout;
		const bool bPassed = FScrubbyMapGenAlgorithm::GenerateValidatedLayout(Params, StartSeed + i, Layout);
		TotalAttempts += Layout.ValidationReport.AttemptsUsed;
		if (bPassed)
		{
			++PassCount;
			SumCorridorMeters += Layout.ValidationReport.TotalCorridorMeters;
			SumDeadEnds += Layout.ValidationReport.DeadEndCount;
			SumHubLoops += Layout.ValidationReport.HubLoopCount;
			SumMaxWalk += Layout.ValidationReport.MaxWalkDistanceMeters;
		}
		else
		{
			UE_LOG(LogScrubbyBooGame, Warning, TEXT("[MapGen QA] Seed %d FAILED: %s"), StartSeed + i, *Layout.ValidationReport.FailureReason);
		}
	}

	const float Divisor = static_cast<float>(FMath::Max(1, PassCount));
	UE_LOG(LogScrubbyBooGame, Log,
		TEXT("[MapGen QA] Batch %d..%d: Passed %d/%d (AvgRetries=%.2f, AvgCorridors=%.1fm, AvgDeadEnds=%.2f, AvgHubLoops=%.2f, AvgMaxWalk=%.1fm)"),
		StartSeed,
		StartSeed + BatchCount - 1,
		PassCount,
		BatchCount,
		static_cast<float>(TotalAttempts) / static_cast<float>(BatchCount),
		SumCorridorMeters / Divisor,
		static_cast<float>(SumDeadEnds) / Divisor,
		static_cast<float>(SumHubLoops) / Divisor,
		SumMaxWalk / Divisor);
#endif
}

FText AScrubbyMapGenerator::GetZoneNameAtLocation(const FVector& WorldLocation) const
{
	if (!bLocalMapBuilt)
	{
		return FText::GetEmpty();
	}

	const FIntPoint Cell = WorldLocationToGridCell(WorldLocation);
	if (!CurrentLayout.IsValidCoord(Cell))
	{
		return NSLOCTEXT("ScrubbyMapGen", "Zone_Exterior", "EXTERIOR / BUS");
	}

	const int32 Idx = CurrentLayout.ToIndex(Cell);
	const int32 RoomIdx = CurrentLayout.CellRoomIndex[Idx];
	if (CurrentLayout.PlacedRooms.IsValidIndex(RoomIdx))
	{
		return CurrentLayout.PlacedRooms[RoomIdx].DisplayName;
	}

	const int32 SegIdx = CurrentLayout.CellCorridorSegmentIndex[Idx];
	if (CurrentLayout.CorridorSegments.IsValidIndex(SegIdx))
	{
		return FText::FromString(CurrentLayout.CorridorSegments[SegIdx].CorridorName);
	}

	return NSLOCTEXT("ScrubbyMapGen", "Zone_Exterior", "EXTERIOR / BUS");
}

bool AScrubbyMapGenerator::GetRoomById(FName RoomId, FScrubbyPlacedRoom& OutRoom) const
{
	for (const FScrubbyPlacedRoom& Room : CurrentLayout.PlacedRooms)
	{
		if (Room.RoomId == RoomId)
		{
			OutRoom = Room;
			return true;
		}
	}
	return false;
}

bool AScrubbyMapGenerator::GetPuppetSpawnRoom(FScrubbyPlacedRoom& OutRoom) const
{
	for (const FScrubbyPlacedRoom& Room : CurrentLayout.PlacedRooms)
	{
		if (Room.bIsPuppetSpawnRoom)
		{
			OutRoom = Room;
			return true;
		}
	}
	return false;
}

FVector AScrubbyMapGenerator::GridCellToWorldCenter(const FIntPoint& Cell, float ElevationCm) const
{
	const FVector RawLocal = FScrubbyMapGenAlgorithm::GridCellToLocalCenter(Cell, CurrentLayout.CellSizeCm, ElevationCm);
	return GetActorTransform().TransformPosition(LayoutLocalToShiftedLocal(RawLocal));
}

FIntPoint AScrubbyMapGenerator::WorldLocationToGridCell(const FVector& WorldLocation) const
{
	const FVector ShiftedLocal = GetActorTransform().InverseTransformPosition(WorldLocation);
	const FVector RawLocal = ShiftedLocal + CurrentLayout.MainEntranceLocalAnchor;
	return FScrubbyMapGenAlgorithm::LocalPositionToGridCell(RawLocal, CurrentLayout.CellSizeCm);
}

void AScrubbyMapGenerator::DrawDebugLayout(float Duration) const
{
	UWorld* World = GetWorld();
	if (!World || CurrentLayout.PlacedRooms.IsEmpty())
	{
		return;
	}

	const float ZOffset = 220.0f;

	// Delaunay (gray), MST (cyan), Forced Hub Loop (yellow), Extra Loops (magenta)
	for (const FScrubbyGraphEdge& Edge : CurrentLayout.DelaunayEdges)
	{
		if (CurrentLayout.PlacedRooms.IsValidIndex(Edge.NodeA) && CurrentLayout.PlacedRooms.IsValidIndex(Edge.NodeB))
		{
			const FVector A = CurrentLayout.PlacedRooms[Edge.NodeA].WorldTransform.GetLocation() + FVector(0.0, 0.0, ZOffset - 20.0);
			const FVector B = CurrentLayout.PlacedRooms[Edge.NodeB].WorldTransform.GetLocation() + FVector(0.0, 0.0, ZOffset - 20.0);
			DrawDebugLine(World, A, B, FColor(110, 110, 110), false, Duration, 0, 2.0f);
		}
	}

	for (const FScrubbyGraphEdge& Edge : CurrentLayout.SelectedGraphEdges)
	{
		if (CurrentLayout.PlacedRooms.IsValidIndex(Edge.NodeA) && CurrentLayout.PlacedRooms.IsValidIndex(Edge.NodeB))
		{
			const FVector A = CurrentLayout.PlacedRooms[Edge.NodeA].WorldTransform.GetLocation() + FVector(0.0, 0.0, ZOffset);
			const FVector B = CurrentLayout.PlacedRooms[Edge.NodeB].WorldTransform.GetLocation() + FVector(0.0, 0.0, ZOffset);
			FColor Color = FColor::Cyan;
			if (Edge.bIsForcedHubLoopEdge) { Color = FColor::Yellow; }
			else if (Edge.bIsExtraLoopEdge) { Color = FColor::Magenta; }
			else if (Edge.bIsInternalStructuralEdge) { Color = FColor::Green; }

			DrawDebugLine(World, A, B, Color, false, Duration, 0, 6.0f);
		}
	}

	for (const FScrubbyPlacedRoom& Room : CurrentLayout.PlacedRooms)
	{
		const FString Label = FString::Printf(TEXT("%s (%s)"), *Room.RoomCode, *Room.DisplayName.ToString());
		DrawDebugString(World, Room.WorldTransform.GetLocation() + FVector(0.0, 0.0, ZOffset + 40.0), Label, nullptr, FColor::White, Duration, true, 1.2f);
	}

	for (const FScrubbyCorridorSegment& Seg : CurrentLayout.CorridorSegments)
	{
		if (Seg.Cells.Num() > 0)
		{
			const FIntPoint MidCell = Seg.Cells[Seg.Cells.Num() / 2];
			const FVector WorldMid = GridCellToWorldCenter(MidCell, ZOffset);
			DrawDebugString(World, WorldMid, Seg.CorridorName, nullptr, FColor::Orange, Duration, true, 1.1f);
		}
	}
}
