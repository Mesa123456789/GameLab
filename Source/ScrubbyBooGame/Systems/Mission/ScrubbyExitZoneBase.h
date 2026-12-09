// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "ScrubbyExitZoneBase.generated.h"

class UBoxComponent;
class UPrimitiveComponent;
class USceneComponent;
class UScrubbyCleaningProgressComponent;
class UScrubbyLoadoutItemTagComponent;
struct FHitResult;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyExitUnlockedChanged, bool, bNewExitUnlocked);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyExitZoneOccupancyChanged, int32, AlivePlayersInZone);

/**
 * Thin server-authoritative C++ base for the level Extraction / Exit Zone.
 * Unlocks once mandatory cleaning tasks hit 100% and notifies AScrubbyMissionGameMode
 * as alive players enter or leave the zone.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyExitZoneBase : public AActor
{
	GENERATED_BODY()

public:
	AScrubbyExitZoneBase();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Fires on Server and all Clients when the exit zone unlocks or relocks (e.g. due to re-dirtying). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Mission")
	FOnScrubbyExitUnlockedChanged OnExitUnlockedChanged;

	/** Fires on Server when the number of alive players inside the exit zone changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Mission")
	FOnScrubbyExitZoneOccupancyChanged OnExitZoneOccupancyChanged;

	/** Server-only request to abort the mission early (counts as non-win TeamAborted). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerRequestEarlyAbort();

	/** Returns true when mandatory cleaning is 100% finished and this exit is ready for extraction. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	bool IsExitUnlocked() const { return bExitUnlocked; }

	/** Returns the number of alive (non-Soul-Detached) player pawns currently inside the exit trigger. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetAlivePlayersInZoneCount() const;

	/** Server-only scan collecting all purchased loadout items physically inside the exit or held by exiting players. */
	void CollectExtractedPurchasedItems(TArray<UScrubbyLoadoutItemTagComponent*>& OutExtractedTags) const;

protected:
	/** Root scene anchor for Blueprint placement and visuals. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	TObjectPtr<USceneComponent> RootScene;

	/** Overlap trigger volume detecting player pawns at the exit. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	TObjectPtr<UBoxComponent> ExitTrigger;

	/** Replicated unlock flag mirroring mandatory 100% cleaning completion. */
	UPROPERTY(ReplicatedUsing = OnRep_ExitUnlocked, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	bool bExitUnlocked = false;

	/** Cosmetic Blueprint hook fired on Server and Clients when the exit opens/closes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Mission")
	void BP_OnExitUnlockedChanged(bool bNewUnlocked);

	UFUNCTION()
	void OnRep_ExitUnlocked();

private:
	UFUNCTION()
	void HandleExitTriggerBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void HandleExitTriggerEndOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

	UFUNCTION()
	void HandleCleaningProgressUpdated(const FScrubbyCleaningProgress& Progress);

	UFUNCTION()
	void HandlePlayerSoulDetachedChanged(bool bNewSoulDetached);

	void RefreshExitOccupancyOnServer();

	TSet<TWeakObjectPtr<APawn>> OverlappingPawns;
};
