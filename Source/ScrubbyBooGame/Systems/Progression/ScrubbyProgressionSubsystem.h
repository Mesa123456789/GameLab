// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Multiplayer/ScrubbyJobCatalogDataAsset.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Systems/Progression/ScrubbyProgressionTypes.h"
#include "ScrubbyProgressionSubsystem.generated.h"

class UScrubbyShopCatalogDataAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyProgressionUpdated, const FScrubbyPlayerProgressionData&, NewData);

/**
 * Local GameInstanceSubsystem managing per-player Coins, personal Storage inventory,
 * and Locker outfit color persisted via USaveGame ("ScrubbyBoo_Profile").
 * Also holds the server's transient PendingMissionLoadout across Lobby -> Match ServerTravel.
 */
UCLASS()
class SCRUBBYBOOGAME_API UScrubbyProgressionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Fires whenever local Coins, Storage inventory, or outfit color change. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Progression")
	FOnScrubbyProgressionUpdated OnProgressionUpdated;

	/** Returns legacy coin cost to upgrade from CurrentLevel (Lv.1->2 = 5, Lv.2->3 = 10, -1 if maxed). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Progression")
	static int32 GetUpgradeCost(int32 CurrentLevel);

	/** Returns the local player's current progression snapshot. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Progression")
	const FScrubbyPlayerProgressionData& GetProgressionData() const { return CachedProgression; }

	/** Returns how many units of ItemId are currently in the local player's personal Storage. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	int32 GetOwnedItemCount(FName ItemId) const { return CachedProgression.GetOwnedItemCount(ItemId); }

	/** Returns current level (1..3) for EquipmentType. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Progression")
	int32 GetEquipmentLevel(EScrubbyEquipmentType EquipmentType) const { return CachedProgression.GetLevelForType(EquipmentType); }

	/** Returns true if the local player has enough Coins and EquipmentType is below Lv.3. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Progression")
	bool CanAffordUpgrade(EScrubbyEquipmentType EquipmentType) const;

	/** Adds Coins locally and saves immediately (called when a mission succeeds). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Progression")
	void AddCoinsLocal(int32 DeltaCoins);

	/** Returns extracted purchased items back into the local player's Storage and saves immediately. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Shop")
	void AddStorageItemsLocal(const TArray<FScrubbyOwnedItemStack>& ReturnedItems);

	/** Updates local Locker outfit color index and saves immediately. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Progression")
	void SetOutfitColorLocal(int32 ColorIndex);

	/** Applies server-authoritative progression data received from Lobby RPC and saves locally. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Progression")
	void ApplyAuthoritativeProgression(const FScrubbyPlayerProgressionData& ServerData);

	/** Reloads SaveGame from disk. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Progression")
	void LoadProgression();

	/** Saves current CachedProgression to disk. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Progression")
	void SaveProgression();

	// --- Server Cross-Travel Loadout Transit ---

	/** Server-only: stores the Lobby's MissionLoadout before ServerTravel so the match spawner spawns them. */
	void ServerSetPendingMissionLoadout(const TArray<FScrubbyMissionLoadoutEntry>& Entries, UScrubbyShopCatalogDataAsset* Catalog);

	/** Returns pending mission loadout entries queued by the Lobby host. */
	const TArray<FScrubbyMissionLoadoutEntry>& GetPendingMissionLoadout() const { return PendingMissionLoadout; }

	/** Returns the ShopCatalog queued by the Lobby host (may be null if map uses its own fallback). */
	UScrubbyShopCatalogDataAsset* GetPendingShopCatalog() const { return PendingShopCatalog.Get(); }

	/** Server-only: clears pending loadout once spawned in the match map. */
	void ServerClearPendingMissionLoadout();

	/** Server-only: stores the active Job selection across Lobby -> Match ServerTravel. */
	void ServerSetPendingMissionJob(const FScrubbyPendingJobTransit& InJob);

	/** Returns the pending job snapshot forwarded from the Lobby (bHasPendingJob == false if launched standalone). */
	const FScrubbyPendingJobTransit& GetPendingMissionJob() const { return PendingMissionJob; }

	/** Server-only: clears the pending job snapshot once consumed by MissionGameMode. */
	void ServerClearPendingMissionJob();

private:
	static constexpr int32 MaxEquipmentLevel = 3;
	static const FString SaveSlotName;

	FScrubbyPlayerProgressionData CachedProgression;

	UPROPERTY(Transient)
	TArray<FScrubbyMissionLoadoutEntry> PendingMissionLoadout;

	UPROPERTY(Transient)
	TObjectPtr<UScrubbyShopCatalogDataAsset> PendingShopCatalog;

	UPROPERTY(Transient)
	FScrubbyPendingJobTransit PendingMissionJob;
};
