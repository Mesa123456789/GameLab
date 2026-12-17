// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/Actor.h"
#include "Systems/MapGen/ScrubbyMapGenTypes.h"
#include "TimerManager.h"
#include "ScrubbyMapGenerator.generated.h"

class UAudioComponent;
class UHierarchicalInstancedStaticMeshComponent;
class ULightComponent;
class UMaterialInterface;
class UScrubbyGhostSpawnDirectorComponent;
class UScrubbyMapMarkerComponent;
class UScrubbyMapThemeDataAsset;
class UStaticMesh;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyMapGenerated, int32, ResolvedSeed, const FScrubbyMapGenValidationReport&, Report);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnScrubbyMapCleared);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnScrubbyAllClientsMapReady);

/**
 * Server-authoritative procedural Map Generator for ScrubbyBooGame.
 * Place at the Bus/Van exit doorway (red-box Main Entrance anchor) in Lvl_Mission_Procedural.
 * Replicates (Theme, ResolvedSeed, Difficulty, Nonce, bAllClientsReady) so Server & all Clients
 * asynchronously stream the Theme, build identical Lumen-tight HISM geometry, snap the Main Entrance
 * flush to the Bus door, rebuild Dynamic NavMesh, and unlock the Bus door once all players are ready.
 */
UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyMapGenerator : public AActor
{
	GENERATED_BODY()

public:
	AScrubbyMapGenerator();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// --- Delegates ---

	/** Fires locally on Server and each Client once geometry & prefabs finish building for the current seed. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|MapGen")
	FOnScrubbyMapGenerated OnMapGenerated;

	/** Fires when generated geometry and spawned actors are cleared. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|MapGen")
	FOnScrubbyMapCleared OnMapCleared;

	/** Fires on Server and all Clients once every player's map is built & NavMesh is ready (unlocks Bus door). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|MapGen")
	FOnScrubbyAllClientsMapReady OnAllClientsMapReady;

	// --- Server Authority API ---

	/** Generates and replicates a validated procedural map using InSeed (0 = random), optional Theme override, and Difficulty. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|MapGen")
	void ServerGenerateMap(
		int32 InSeed = 0,
		UScrubbyMapThemeDataAsset* OverrideTheme = nullptr,
		EScrubbyMissionDifficulty InDifficulty = EScrubbyMissionDifficulty::Normal);

	/** Clears all generated geometry and spawned actors across Server and Clients. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|MapGen")
	void ServerClearMap();

	/** Called internally by AScrubbyMissionPlayerState::Server_NotifyClientMapReady to report client build completion. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|MapGen")
	void ServerNotifyClientReady(int32 PlayerId, int32 BuiltNonce);

	/** Spawns deferred Ghosts (forcing Puppet into PuppetStorage) after NavMesh is ready. Auto-called on Bus unlock if enabled. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|MapGen")
	void ServerActivateGeneratedGhosts();

	// --- Editor Preview & QA Tooling ---

	/** Generates an instant greybox/prefab preview directly inside the Level Editor viewport using PreviewSeed. */
	UFUNCTION(CallInEditor, Category = "ScrubbyBoo|MapGen|EditorPreview")
	void EditorGeneratePreview();

	/** Increments PreviewSeed and immediately regenerates the Editor preview. */
	UFUNCTION(CallInEditor, Category = "ScrubbyBoo|MapGen|EditorPreview")
	void EditorNextSeedPreview();

	/** Clears the Editor preview geometry and spawned preview actors. */
	UFUNCTION(CallInEditor, Category = "ScrubbyBoo|MapGen|EditorPreview")
	void EditorClearPreview();

	/** QA stress test: validates 50 consecutive seeds starting at PreviewSeed and logs pass rate + metrics. */
	UFUNCTION(CallInEditor, Category = "ScrubbyBoo|MapGen|EditorPreview")
	void EditorValidateSeedBatch();

	// --- Queries & Helpers ---

	/** Returns true when AScrubbyMissionGameMode should auto-trigger generation using Job Board theme & seed. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	bool ShouldAutoGenerateFromMissionGameMode() const { return bAutoGenerateFromMissionGameMode; }

	/** Returns the latest generated layout snapshot. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	const FScrubbyMapGenLayout& GetCurrentLayout() const { return CurrentLayout; }

	/** Returns the latest layout validation report. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	const FScrubbyMapGenValidationReport& GetValidationReport() const { return CurrentLayout.ValidationReport; }

	/** Returns the active resolved seed replicated across Server and Clients. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	int32 GetResolvedSeed() const { return ReplicatedMapState.ResolvedSeed; }

	/** Returns true once this machine has finished building geometry for the active generation nonce. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	bool IsMapGenerated() const { return bLocalMapBuilt && ReplicatedMapState.bIsGenerated; }

	/** Returns true once Server confirmed all connected clients are ready (Bus airlock unlocked). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	bool AreAllClientsMapReady() const { return ReplicatedMapState.bAllClientsReady; }

	/** Returns the active Theme DataAsset resolved for the current generation (may be null if using Theatre fallback). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	UScrubbyMapThemeDataAsset* GetActiveTheme() const { return ActiveLoadedTheme; }

	/** Returns the R.E.P.O.-style Ghost Spawn & Relocation Director component managing ghost rosters and off-screen relocations. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|GhostDirector")
	UScrubbyGhostSpawnDirectorComponent* GetGhostSpawnDirector() const { return GhostSpawnDirector; }

	/** O(1) location lookup returning the Room DisplayName or Corridor Name (e.g., "THEATER LOBBY", "09-A") for HUD. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	FText GetZoneNameAtLocation(const FVector& WorldLocation) const;

	/** Finds a placed room by its RoomId (e.g., "Foyer", "Auditorium", "PuppetStorage"). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	bool GetRoomById(FName RoomId, FScrubbyPlacedRoom& OutRoom) const;

	/** Finds the Puppet spawn room (bIsPuppetSpawnRoom == true). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	bool GetPuppetSpawnRoom(FScrubbyPlacedRoom& OutRoom) const;

	/** Converts a grid cell to world center coordinates, accounting for Bus anchor & Generator transform. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	FVector GridCellToWorldCenter(const FIntPoint& Cell, float ElevationCm = 0.0f) const;

	/** Converts a world location back to grid cell coordinates. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|MapGen")
	FIntPoint WorldLocationToGridCell(const FVector& WorldLocation) const;

	/** Draws 3D debug lines for Delaunay, MST, Forced Hub Loop, Room Labels, and Corridor Names. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|MapGen|Debug")
	void DrawDebugLayout(float Duration = 30.0f) const;

protected:
	/** Default Theme DataAsset used when no Job Board override is supplied (falls back to Abandoned Theatre defaults if null). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TObjectPtr<UScrubbyMapThemeDataAsset> DefaultTheme;

	/** When true and standalone (no MissionGameMode override), generates automatically on Server BeginPlay. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bAutoGenerateOnBeginPlay = true;

	/** When true, AScrubbyMissionGameMode automatically drives Theme, Seed, and Difficulty on BeginPlay. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bAutoGenerateFromMissionGameMode = true;

	/** Seed used by Editor previews (and fallback standalone BeginPlay when non-zero; 0 = random). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	int32 PreviewSeed = 2026;

	/** If true, Server spawns Cleaning Tasks, Breakables, Patrol Waypoints, and Ghosts from theme/markers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bSpawnGameplayActorsOnServer = true;

	/** If true, Ghosts stay deferred until all clients finish building and the Bus door unlocks. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bActivateGhostsWhenBusDoorUnlocks = true;

	/** Maximum seconds Server waits for slower clients to report map build completion before unlocking the Bus door anyway. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen", meta = (ClampMin = "1.0", ClampMax = "60.0"))
	float ClientReadyTimeoutSeconds = 10.0f;

	/** If true, triggers a runtime Dynamic NavMesh dirty-area rebuild after building geometry. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bRebuildNavMeshAfterGenerate = true;

	/** If true, emits solid ceiling slabs above rooms and corridors (disable temporarily in top-down Editor inspection if desired). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	bool bBuildCeilings = true;

	/** When true, draws debug graph & corridor names automatically after generation. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Debug")
	bool bDrawDebugOverlay = false;

	/** Duration in seconds for automatic debug draw lines. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen|Debug", meta = (ClampMin = "1.0"))
	float DebugDrawDuration = 60.0f;

	/** Replicated map generation state synchronized to all clients. */
	UPROPERTY(ReplicatedUsing = OnRep_MapSeedState, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	FScrubbyReplicatedMapSeedState ReplicatedMapState;

	/** Root scene component for all procedural geometry. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TObjectPtr<USceneComponent> GeneratorRoot;

	/** Audio component playing the active theme's ambient loop locally. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|MapGen")
	TObjectPtr<UAudioComponent> AmbienceAudioComponent;

	/** Server-authoritative R.E.P.O.-style Ghost Spawn & Relocation Director. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|GhostDirector")
	TObjectPtr<UScrubbyGhostSpawnDirectorComponent> GhostSpawnDirector;

	/** Fallback 100x100x100 cm unit cube mesh (/Engine/BasicShapes/Cube) used when Theme meshes are unassigned. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> FallbackUnitCubeMesh;

	/** Blueprint hook fired when local geometry finishes building. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|MapGen")
	void BP_OnMapGenerated(int32 ResolvedSeed, const FScrubbyMapGenValidationReport& Report);

	/** Blueprint hook fired when all clients confirm map readiness (unlock Bus/MainEntrance door here). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|MapGen")
	void BP_OnAllClientsMapReady();

	/** Blueprint hook fired for each spawned room prefab (or greybox room slot). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|MapGen")
	void BP_OnRoomSpawned(const FScrubbyPlacedRoom& RoomData, AActor* SpawnedRoomActor);

	/** Blueprint hook fired for each spawned doorway actor. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|MapGen")
	void BP_OnDoorwaySpawned(const FScrubbyDoorwayPlacement& Doorway, AActor* SpawnedDoorActor);

	UFUNCTION()
	void OnRep_MapSeedState();

private:
	struct FLocalTileRect
	{
		FVector Center = FVector::ZeroVector;
		FVector Extent = FVector::ZeroVector;
		float TopZ = 0.0f;
	};

	void ClearGeneratedMap();
	void StartAsyncLoadAndBuild();
	void BuildMapFromLoadedTheme();
	void BuildHISMGeometry(const UScrubbyMapThemeDataAsset* Theme);
	void ApplyThemeAtmosphere(const UScrubbyMapThemeDataAsset* Theme);
	void SpawnRoomsAndDoors(const UScrubbyMapThemeDataAsset* Theme);
	void SpawnGeneratedLights(const UScrubbyMapThemeDataAsset* Theme);
	void SpawnGameplayActorsOnServer(const UScrubbyMapThemeDataAsset* Theme);
	void TriggerNavMeshRebuild();

	UHierarchicalInstancedStaticMeshComponent* GetOrCreateHISMBucket(
		UStaticMesh* Mesh,
		UMaterialInterface* Material,
		FName BucketPrefix);
	void AddBoxInstance(
		UHierarchicalInstancedStaticMeshComponent* Bucket,
		const FVector& LocalCenter,
		const FVector& BoxSizeCm,
		const FRotator& LocalRot = FRotator::ZeroRotator);

	FVector LayoutLocalToShiftedLocal(const FVector& RawLayoutLocal) const;
	FTransform LayoutLocalToWorld(const FVector& RawLayoutLocal, const FRotator& LocalRot = FRotator::ZeroRotator) const;

	void TrySendClientReadyToServer();
	void ServerEvaluateAllClientsReady();
	void HandleClientReadyTimeout();

	static UScrubbyMapThemeDataAsset* ResolveFallbackTransientTheme();

	UPROPERTY(Transient)
	TObjectPtr<UScrubbyMapThemeDataAsset> ActiveLoadedTheme;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> HISMBuckets;

	TMap<FString, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> HISMBucketMap;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedLocalActors;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedServerActors;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedPatrolTargets;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULightComponent>> SpawnedGeneratedLights;

	FScrubbyMapGenLayout CurrentLayout;
	FBox GeneratedLocalBounds = FBox(ForceInit);

	TSharedPtr<FStreamableHandle> ActiveAsyncLoadHandle;
	int32 ActiveAsyncNonce = 0;
	int32 LastBuiltNonce = 0;
	bool bLocalMapBuilt = false;
	bool bBroadcastedAllClientsReady = false;
	bool bGhostsActivated = false;

	TSet<int32> ReadyPlayerIds;
	FTimerHandle ClientReadyRetryTimerHandle;
	FTimerHandle ClientReadyTimeoutTimerHandle;
};
