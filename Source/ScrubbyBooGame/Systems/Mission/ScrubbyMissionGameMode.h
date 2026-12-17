// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/ScrubbyBooGameGameMode.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "Systems/Director/ScrubbyChaosDirectorTypes.h"
#include "Systems/Mission/ScrubbyMissionTypes.h"
#include "TimerManager.h"
#include "ScrubbyMissionGameMode.generated.h"

class AController;
class APlayerController;
class UScrubbyCleaningProgressComponent;

/**
 * Server-authoritative GameMode governing ScrubbyBoo cleaning missions:
 * - Tracks 100% mandatory cleaning completion + exit zone extraction (Win)
 * - Tracks team Soul-Detached wipe / Solo Soul-Detached instant fail (Game Over)
 * - Calculates round summary stats and per-player coin rewards, then travels back to Lobby.
 */
UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyMissionGameMode : public AScrubbyBooGameGameMode
{
	GENERATED_BODY()

public:
	AScrubbyMissionGameMode();

	/** Server-only evaluation of current cleaning progress, alive player count, and exit occupancy. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void EvaluateMissionState();

	/** Called on server by UScrubbyDurabilityComponent when a player enters or exits Soul-Detached state. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void NotifyPlayerSoulDetachedChanged(AController* PlayerController, bool bSoulDetached);

	/** Called on server by AScrubbyExitZoneBase when the count of alive players in the exit changes. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerNotifyExitZonePlayersChanged(int32 NewPlayersInExitCount);

	/** Server-only early mission abort (ends mission as TeamAborted with 0 reward). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerAbortMission();

	/** Server-only travel back to ReturnLobbyMapPath after mission completion/failure. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerReturnToLobby();

	/** Returns the active JobId forwarded from Lobby Job Board (NAME_None when launched standalone). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	FName GetActiveJobId() const { return ActiveJobId; }

	/** Returns the active Job display name forwarded from Lobby Job Board. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	FText GetActiveJobDisplayName() const { return ActiveJobDisplayName; }

	/** Returns the active Job reward multiplier applied to BaseWinCoins. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	float GetActiveJobRewardMultiplier() const { return ActiveJobRewardMultiplier; }

	/** Returns the resolved deterministic match seed used for MapGen, Task Scaling, and Chaos Director. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetMatchSeed() const { return MatchSeed; }

protected:
	/** Lobby map package path returned to when a mission ends. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	FString ReturnLobbyMapPath = TEXT("/Game/ScrubbyBoo/Maps/Lvl_Lobby");

	/** Base coins awarded per player upon completing 100% cleaning and extracting (GDD: 10). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Mission", meta = (ClampMin = "0"))
	int32 BaseWinCoins = 10;

	/** Maximum bonus coins awarded per player on clean/low-fall runs (GDD: 0-3). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Mission", meta = (ClampMin = "0"))
	int32 MaxBonusCoins = 3;

	/** Seconds after mission end before automatically traveling back to Lobby (0 = manual return only). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Mission", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float ReturnToLobbyDelaySeconds = 6.0f;

	/** When false (default), returning to Lobby uses clean non-seamless ServerTravel so PlayerController swaps cleanly without SeamlessTravel crashes. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	bool bUseSeamlessTravelForReturnToLobby = false;

	/** Deterministic seed used for Chaos Director and 1-4 player task scaling (0 = random per match). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 MatchSeed = 0;

	/** Mission difficulty preset controlling Chaos Director pacing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	EScrubbyMissionDifficulty MissionDifficulty = EScrubbyMissionDifficulty::Normal;

	/** Active contract JobId carried from the Lobby Job Board (if any). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	FName ActiveJobId = NAME_None;

	/** Active contract title carried from the Lobby Job Board (if any). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	FText ActiveJobDisplayName;

	/** Payout multiplier carried from the active Job definition (1.0x when standalone). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Mission", meta = (ClampMin = "0.1"))
	float ActiveJobRewardMultiplier = 1.0f;

	/** Optional Theme DataAsset path forwarded from the Lobby Job Board for single-level theme switching. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	FSoftObjectPath ActiveMapThemePath;

	/** When true, automatically scales registered cleaning tasks for 1-4 players using MatchSeed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	bool bEnablePlayerCountTaskScaling = true;

	/** Blueprint hook fired on the server when the mission concludes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Mission")
	void BP_OnMissionEnded(const FScrubbyMissionSummary& Summary);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

private:
	void TryBindCleaningProgress();
	void EndMission(bool bSuccess, EScrubbyMissionEndReason EndReason);
	int32 ComputeBonusCoins(int32 TotalFalls, int32 TotalPlayers) const;

	UFUNCTION()
	void HandleCleaningProgressUpdated(const FScrubbyCleaningProgress& Progress);

	UFUNCTION()
	void HandleAllCleaningCompleted();

	TWeakObjectPtr<UScrubbyCleaningProgressComponent> BoundCleaningProgress;
	double MissionStartServerTime = 0.0;
	int32 PlayersInExitCount = 0;
	bool bHasEnded = false;
	FTimerHandle ReturnToLobbyTimerHandle;
};
