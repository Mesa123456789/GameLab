// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "ScrubbyLobbyStartPlatformBase.generated.h"

class APawn;
class UBoxComponent;
class UPrimitiveComponent;
class USceneComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyStartPlatformOccupancyChanged, int32, PlayersOnPlatform, int32, TotalPlayers);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnScrubbyStartPlatformCountdownChanged, bool, bIsActive, float, RemainingSeconds, float, TotalDuration);

/**
 * Server-authoritative Lobby Start Platform base class (for BP_LobbyStartPlatform).
 * Standing inside PlatformTrigger marks each player Ready in AScrubbyLobbyPlayerState;
 * once all connected lobby players (including the Host) stand on the platform together,
 * a configurable countdown begins and launches AScrubbyLobbyGameMode::TryStartMatch when reaching 0.
 * Stepping off or a new player joining cancels the countdown immediately.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyLobbyStartPlatformBase : public AActor
{
	GENERATED_BODY()

public:
	AScrubbyLobbyStartPlatformBase();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Fires on Server and all Clients whenever the count of players on the platform or total players updates. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Lobby")
	FOnScrubbyStartPlatformOccupancyChanged OnPlatformOccupancyChanged;

	/** Fires on Server and all Clients when the launch countdown starts, updates, or cancels. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Lobby")
	FOnScrubbyStartPlatformCountdownChanged OnCountdownStateChanged;

	/** Returns number of distinct lobby players currently standing on the platform. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	int32 GetPlayersOnPlatformCount() const { return PlayersOnPlatformCount; }

	/** Returns total connected lobby players required on the platform to start. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	int32 GetTotalLobbyPlayersCount() const { return TotalLobbyPlayersCount; }

	/** Returns true while the launch countdown is actively ticking down. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	bool IsCountdownActive() const { return bCountdownActive; }

	/** Returns remaining seconds before mission launch (0 when inactive). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	float GetCountdownRemainingSeconds() const { return CountdownRemainingSeconds; }

	/** Returns total countdown duration configured on this platform. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	float GetCountdownDurationSeconds() const { return CountdownDurationSeconds; }

protected:
	/** Countdown duration (seconds) once every player in the lobby stands on the platform. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby", meta = (ClampMin = "1.0", ClampMax = "30.0"))
	float CountdownDurationSeconds = 5.0f;

	/** Server timer tick interval (seconds) for smooth replicated countdown updates. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float CountdownTickIntervalSeconds = 0.1f;

	/** Scene root component. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	TObjectPtr<USceneComponent> RootScene = nullptr;

	/** Overlap zone detecting players standing on the Start Platform. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	TObjectPtr<UBoxComponent> PlatformTrigger = nullptr;

	/** Replicated number of players currently standing inside PlatformTrigger. */
	UPROPERTY(ReplicatedUsing = OnRep_PlatformOccupancy, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	int32 PlayersOnPlatformCount = 0;

	/** Replicated total number of players currently in the lobby. */
	UPROPERTY(ReplicatedUsing = OnRep_PlatformOccupancy, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	int32 TotalLobbyPlayersCount = 0;

	/** Replicated flag indicating whether the launch countdown is running. */
	UPROPERTY(ReplicatedUsing = OnRep_CountdownState, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	bool bCountdownActive = false;

	/** Replicated remaining countdown seconds. */
	UPROPERTY(ReplicatedUsing = OnRep_CountdownState, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	float CountdownRemainingSeconds = 0.0f;

	/** Cosmetic Blueprint hook fired on Server and Clients when occupancy counts change. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Lobby")
	void BP_OnPlatformOccupancyChanged(int32 PlayersOnPlatform, int32 TotalPlayers);

	/** Cosmetic Blueprint hook fired on Server and Clients when the countdown updates or cancels. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Lobby")
	void BP_OnCountdownStateChanged(bool bIsActive, float RemainingSeconds, float TotalDuration);

	UFUNCTION()
	void OnRep_PlatformOccupancy();

	UFUNCTION()
	void OnRep_CountdownState();

private:
	UFUNCTION()
	void HandleTriggerBeginOverlap(
		UPrimitiveComponent* OverlappedComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void HandleTriggerEndOverlap(
		UPrimitiveComponent* OverlappedComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

	UFUNCTION()
	void HandleLobbyPlayersChanged();

	void ServerRefreshPlatformState();
	void StartCountdown();
	void CancelCountdown();
	void HandleCountdownTick();

	TSet<TWeakObjectPtr<APawn>> OverlappingPawns;
	FTimerHandle CountdownTimerHandle;
	bool bIsRefreshingPlatform = false;
};
