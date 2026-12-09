// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Multiplayer/ScrubbyJobCatalogDataAsset.h"
#include "Multiplayer/ScrubbySessionTypes.h"
#include "Systems/Director/ScrubbyChaosDirectorTypes.h"
#include "Systems/Progression/ScrubbyProgressionTypes.h"
#include "ScrubbyLobbyGameState.generated.h"

class AScrubbyLobbyPlayerState;
class UScrubbyShopCatalogDataAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnScrubbyLobbyStateUpdated);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnScrubbyLobbyJobSelectionChanged, const FString&, MapPath, EScrubbyMissionDifficulty, Difficulty, int32, MatchSeed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyLobbyJobCatalogChanged, UScrubbyJobCatalogDataAsset*, JobCatalog);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyLobbyMissionLoadoutChanged, const TArray<FScrubbyMissionLoadoutEntry>&, MissionLoadout);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnScrubbyLobbyStartCountdownChanged, bool, bIsActive, float, RemainingSeconds, float, TotalDuration);

/**
 * Replicated lobby state shared with all connected clients for UMG lobby lists and Ready checks.
 */
UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyLobbyGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AScrubbyLobbyGameState();

	/** Fires whenever players join, leave, rename, or change Ready/Host status. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Lobby")
	FOnScrubbyLobbyStateUpdated OnLobbyPlayersChanged;

	/** Fires whenever room name, max player count, or solo-start settings replicate. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Lobby")
	FOnScrubbyLobbyStateUpdated OnLobbyInfoChanged;

	/** Fires on all clients and host when the match starts and travel is imminent. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Lobby")
	FOnScrubbyLobbyStateUpdated OnMatchStarting;

	/** Fires on Server and all Clients whenever Job Board (#02) map, difficulty, or seed changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Lobby")
	FOnScrubbyLobbyJobSelectionChanged OnJobSelectionChanged;

	/** Fires on Server and all Clients whenever the replicated JobCatalog DataAsset updates. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Lobby|Jobs")
	FOnScrubbyLobbyJobCatalogChanged OnJobCatalogChanged;

	/** Fires on Server and all Clients whenever the shared Mission Loadout changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Shop")
	FOnScrubbyLobbyMissionLoadoutChanged OnMissionLoadoutChanged;

	/** Fires on Server and all Clients whenever the Start Platform countdown starts, ticks, or cancels. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Lobby")
	FOnScrubbyLobbyStartCountdownChanged OnStartCountdownChanged;

	/** Server-only setup called by LobbyGameMode to publish room metadata to clients. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby")
	void ConfigureLobbyInfo(const FString& InRoomName, int32 InMaxPlayers, bool bInAllowSoloHostStart);

	/** Server-only setter updating Job Board (#02) map path, difficulty, and deterministic seed. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby")
	void ServerSetJobSelection(const FString& InMapPath, EScrubbyMissionDifficulty InDifficulty, int32 InSeed = 0);

	/** Server-only setter binding the JobCatalog DataAsset and auto-selecting its default job when unset. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	void ServerSetJobCatalog(UScrubbyJobCatalogDataAsset* InCatalog);

	/** Server-only setter selecting a contract by JobId from JobCatalog. Returns true if applied. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	bool ServerSelectJobById(FName JobId, EScrubbyMissionDifficulty InDifficulty, int32 InSeed = 0);

	/** Server-only setter changing only the selected contract JobId/map while preserving Difficulty & Seed. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	bool ServerSelectJob(FName JobId);

	/** Server-only setter changing only the selected mission Difficulty while preserving the selected Job/map. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	void ServerSetDifficulty(EScrubbyMissionDifficulty InDifficulty);

	/** Server-only setter binding the active ShopCatalog DataAsset replicated to clients. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Shop")
	void ServerSetShopCatalog(UScrubbyShopCatalogDataAsset* InCatalog);

	/** Server-only addition of 1 unit from PlayerState's Storage to the shared Mission Loadout. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Shop")
	bool ServerAddItemToLoadout(AScrubbyLobbyPlayerState* PlayerState, FName ItemId);

	/** Server-only removal of 1 unit owned by PlayerState from the shared Mission Loadout. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Shop")
	bool ServerRemoveItemFromLoadout(AScrubbyLobbyPlayerState* PlayerState, FName ItemId);

	/** Server-only cleanup removing all Loadout items contributed by TargetPlayerId (e.g., on disconnect). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Shop")
	void ServerRemoveAllItemsForPlayer(int32 TargetPlayerId);

	/** Server-only setter marking that match travel has begun. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby")
	void SetMatchStarting(bool bInStarting);

	/** Server-only setter updating the replicated Lobby Start Platform countdown state. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby")
	void ServerSetStartCountdownState(bool bInActive, float InRemainingSeconds, float InTotalDuration);

	/** Broadcasts OnLobbyPlayersChanged; called internally when PlayerStates update. */
	void NotifyLobbyPlayersChanged();

	/** Returns a sorted snapshot of all players in the lobby (Host first, then PlayerId). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	TArray<FScrubbyLobbyPlayerInfo> GetLobbyPlayers() const;

	/** Returns the number of players currently marked Ready. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	int32 GetReadyPlayerCount() const;

	/** Returns the total number of players currently in the lobby. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	int32 GetTotalPlayerCount() const;

	/** Returns true when at least one player is present and every joined player is Ready. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	bool AreAllPlayersReady() const;

	/** Returns true if the host is currently allowed to start the match. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	bool CanHostStartMatch() const;

	/** Returns the advertised room name. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	const FString& GetLobbyRoomName() const { return LobbyRoomName; }

	/** Returns the maximum player limit for this lobby. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	int32 GetMaxLobbyPlayers() const { return MaxLobbyPlayers; }

	/** Returns true when a solo host is allowed to start without toggling Ready first. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	bool IsSoloHostStartAllowed() const { return bAllowSoloHostStart; }

	/** Returns true once match start / ServerTravel has been triggered. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	bool IsMatchStarting() const { return bMatchStarting; }

	/** Returns currently selected mission map path on the Job Board (#02). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	const FString& GetSelectedMapPath() const { return SelectedMapPath; }

	/** Returns currently selected mission difficulty on the Job Board (#02). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	EScrubbyMissionDifficulty GetSelectedDifficulty() const { return SelectedDifficulty; }

	/** Returns replicated deterministic seed chosen for the next match. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	int32 GetSelectedMatchSeed() const { return SelectedMatchSeed; }

	/** Returns the replicated JobCatalog DataAsset configured for this lobby. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby|Jobs")
	UScrubbyJobCatalogDataAsset* GetJobCatalog() const { return JobCatalog; }

	/** Returns the currently selected JobId (NAME_None if selected via raw map path or before selection). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby|Jobs")
	FName GetSelectedJobId() const { return SelectedJobId; }

	/** Returns all available jobs from the replicated JobCatalog for populating WBP_JobBoard. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby|Jobs")
	TArray<FScrubbyJobDefinition> GetAvailableJobs() const;

	/** Resolves the currently selected FScrubbyJobDefinition from JobCatalog. Returns true if matched. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby|Jobs")
	bool GetSelectedJobDefinition(FScrubbyJobDefinition& OutJob) const;

	/** Returns a friendly display title for the currently selected job (falls back to clean map name). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby|Jobs")
	FText GetSelectedJobDisplayName() const;

	/** Returns the replicated ShopCatalog DataAsset configured for this lobby. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	UScrubbyShopCatalogDataAsset* GetShopCatalog() const { return ShopCatalog; }

	/** Returns the shared team Mission Loadout entries queued for the next match. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	const TArray<FScrubbyMissionLoadoutEntry>& GetMissionLoadout() const { return MissionLoadout; }

	/** Returns total quantity of ItemId currently added by the whole team to MissionLoadout. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	int32 GetTotalLoadoutCountForItem(FName ItemId) const;

	/** Returns quantity of ItemId currently added by PlayerId to MissionLoadout. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	int32 GetPlayerLoadoutCountForItem(int32 TargetPlayerId, FName ItemId) const;

	/** Returns how many units of ItemId PlayerState still has unallocated in personal Storage. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	int32 GetAvailableStorageCountForPlayer(const AScrubbyLobbyPlayerState* PlayerState, FName ItemId) const;

	/** Returns true while the Lobby Start Platform countdown is actively counting down. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	bool IsStartCountdownActive() const { return bIsStartCountdownActive; }

	/** Returns remaining seconds on the Lobby Start Platform countdown (0 when inactive). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	float GetStartCountdownRemainingSeconds() const { return StartCountdownRemainingSeconds; }

	/** Returns total configured duration (seconds) of the Lobby Start Platform countdown. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	float GetStartCountdownDurationSeconds() const { return StartCountdownDurationSeconds; }

protected:
	/** Room name shown on the lobby HUD. */
	UPROPERTY(ReplicatedUsing = OnRep_LobbyInfoChanged, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	FString LobbyRoomName = TEXT("ScrubbyBoo Lobby");

	/** Maximum player slots for this lobby (GDD: 1-4 players). */
	UPROPERTY(ReplicatedUsing = OnRep_LobbyInfoChanged, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	int32 MaxLobbyPlayers = 4;

	/** Allows a single player on the listen server to start immediately for quick testing. */
	UPROPERTY(ReplicatedUsing = OnRep_LobbyInfoChanged, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	bool bAllowSoloHostStart = true;

	/** True once the host has initiated match start. */
	UPROPERTY(ReplicatedUsing = OnRep_MatchStarting, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	bool bMatchStarting = false;

	/** Job Board (#02) selected level map package path (empty uses LobbyGameMode's default map). */
	UPROPERTY(ReplicatedUsing = OnRep_JobSelection, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	FString SelectedMapPath;

	/** Job Board (#02) selected JobId when chosen from JobCatalog. */
	UPROPERTY(ReplicatedUsing = OnRep_JobSelection, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	FName SelectedJobId = NAME_None;

	/** Job Board (#02) selected mission difficulty (host-chosen, defaults to Easy). */
	UPROPERTY(ReplicatedUsing = OnRep_JobSelection, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	EScrubbyMissionDifficulty SelectedDifficulty = EScrubbyMissionDifficulty::Easy;

	/** Job Board (#02) deterministic match seed (0 = random). */
	UPROPERTY(ReplicatedUsing = OnRep_JobSelection, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	int32 SelectedMatchSeed = 0;

	/** Job Catalog DataAsset replicated to clients for the Job Board (#02). */
	UPROPERTY(EditDefaultsOnly, ReplicatedUsing = OnRep_JobCatalog, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	TObjectPtr<UScrubbyJobCatalogDataAsset> JobCatalog;

	/** Shop Catalog DataAsset replicated to clients for Lobby Shop & Loadout UI. */
	UPROPERTY(EditDefaultsOnly, Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	TObjectPtr<UScrubbyShopCatalogDataAsset> ShopCatalog;

	/** Shared Mission Loadout entries brought by players for the next mission. */
	UPROPERTY(ReplicatedUsing = OnRep_MissionLoadout, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	TArray<FScrubbyMissionLoadoutEntry> MissionLoadout;

	/** True while the Lobby Start Platform countdown is counting down. */
	UPROPERTY(ReplicatedUsing = OnRep_StartCountdown, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	bool bIsStartCountdownActive = false;

	/** Remaining countdown seconds replicated to clients for world-space/HUD display. */
	UPROPERTY(ReplicatedUsing = OnRep_StartCountdown, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	float StartCountdownRemainingSeconds = 0.0f;

	/** Total countdown duration replicated alongside RemainingSeconds for progress bars. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	float StartCountdownDurationSeconds = 5.0f;

	UFUNCTION()
	void OnRep_LobbyInfoChanged();

	UFUNCTION()
	void OnRep_MatchStarting();

	UFUNCTION()
	void OnRep_JobSelection();

	UFUNCTION()
	void OnRep_JobCatalog();

	UFUNCTION()
	void OnRep_MissionLoadout();

	UFUNCTION()
	void OnRep_StartCountdown();

	virtual void AddPlayerState(APlayerState* PlayerState) override;
	virtual void RemovePlayerState(APlayerState* PlayerState) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};
