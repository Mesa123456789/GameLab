// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Systems/Progression/ScrubbyProgressionTypes.h"
#include "ScrubbyLobbyPlayerState.generated.h"

class AScrubbyLobbyPlayerState;
class UScrubbyShopCatalogDataAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyLobbyReadyChanged, AScrubbyLobbyPlayerState*, PlayerState, bool, bNewReady);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyLobbyProgressionChanged, const FScrubbyPlayerProgressionData&, NewProgression);

/**
 * Replicated player state used inside the walkable 3D lobby to sync Ready and Host status.
 */
UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyLobbyPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AScrubbyLobbyPlayerState();

	/** Fires whenever this player's Ready flag changes (on both server and clients). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Lobby")
	FOnScrubbyLobbyReadyChanged OnLobbyReadyChanged;

	/** Fires on Server and all Clients whenever this player's progression or outfit color updates. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Lobby")
	FOnScrubbyLobbyProgressionChanged OnProgressionDataChanged;

	/** Server-only setter for whether this player is ready to start the match. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby")
	void SetLobbyReady(bool bNewReady);

	/** Server-only setter marking whether this player is the listen-server host. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby")
	void SetLobbyHost(bool bNewHost);

	/** Server-only setter applying local player progression synced from client SaveGame. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby")
	void ServerSyncProgressionFromClient(const FScrubbyPlayerProgressionData& ClientData);

	/** Server-only setter updating this player's Locker outfit color index. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby")
	void ServerSetOutfitColorIndex(int32 NewColorIndex);

	/** Server-only validated upgrade purchase deducting Coins and incrementing equipment level (up to Lv.3). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Lobby")
	bool ServerPurchaseEquipmentUpgrade(EScrubbyEquipmentType EquipmentType);

	/** Server-only validated Phasmophobia shop purchase: deducts Coins and adds 1 unit to OwnedStorageItems. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Shop")
	bool ServerBuyShopItem(FName ItemId, const UScrubbyShopCatalogDataAsset* Catalog);

	/** Server-only consumption of items committed to the Mission Loadout upon match start. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Shop")
	bool ServerConsumeStorageItem(FName ItemId, int32 Quantity = 1);

	/** Returns how many units of ItemId this player owns in Storage. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	int32 GetOwnedItemCount(FName ItemId) const { return ProgressionData.GetOwnedItemCount(ItemId); }

	/** Returns true when this player has marked themselves Ready in the lobby. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	bool IsLobbyReady() const { return bIsLobbyReady; }

	/** Returns true when this player is the listen-server host. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	bool IsLobbyHost() const { return bIsLobbyHost; }

	/** Returns replicated progression snapshot for this lobby player. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	const FScrubbyPlayerProgressionData& GetProgressionData() const { return ProgressionData; }

	/** Returns replicated Coins count. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	int32 GetCoins() const { return ProgressionData.Coins; }

	/** Returns replicated equipment level (1..3) for EquipmentType. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	int32 GetEquipmentLevel(EScrubbyEquipmentType EquipmentType) const { return ProgressionData.GetLevelForType(EquipmentType); }

	/** Returns replicated Locker outfit color index. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	int32 GetOutfitColorIndex() const { return ProgressionData.SelectedOutfitColorIndex; }

protected:
	/** True when the player has confirmed Ready in the lobby. */
	UPROPERTY(ReplicatedUsing = OnRep_IsLobbyReady, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	bool bIsLobbyReady = false;

	/** True when this player is the listen-server host. */
	UPROPERTY(ReplicatedUsing = OnRep_IsLobbyHost, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	bool bIsLobbyHost = false;

	/** Replicated Coins, Lv.1-3 equipment levels, and Locker outfit color index. */
	UPROPERTY(ReplicatedUsing = OnRep_ProgressionData, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby")
	FScrubbyPlayerProgressionData ProgressionData;

	/** Blueprint cosmetic hook triggered on both server and clients when Ready state changes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Lobby")
	void BP_OnLobbyReadyChanged(bool bNewReady);

	/** Blueprint cosmetic hook triggered on Server and Clients when Locker outfit color changes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Lobby")
	void BP_OnOutfitColorChanged(int32 NewColorIndex);

	UFUNCTION()
	void OnRep_IsLobbyReady();

	UFUNCTION()
	void OnRep_IsLobbyHost();

	UFUNCTION()
	void OnRep_ProgressionData();

	virtual void OnRep_PlayerName() override;
	virtual void CopyProperties(APlayerState* PlayerState) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	void NotifyGameStateLobbyChanged() const;
};
