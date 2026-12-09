// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/ScrubbyBooGamePlayerController.h"
#include "Systems/Director/ScrubbyChaosDirectorTypes.h"
#include "Systems/Progression/ScrubbyProgressionTypes.h"
#include "ScrubbyLobbyPlayerController.generated.h"

class APlayerState;

/**
 * Walkable 3D lobby PlayerController extending the First Person controller with Ready-Up and Host Start RPCs.
 */
UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyLobbyPlayerController : public AScrubbyBooGamePlayerController
{
	GENERATED_BODY()

public:
	/** Client/UMG call to set this player's Ready state in the lobby. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Lobby")
	void RequestSetLobbyReady(bool bReady);

	/** Client/UMG call to toggle this player's current Ready state. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Lobby")
	void RequestToggleLobbyReady();

	/** Host-only UI call to lock the session and ServerTravel everyone into the match map. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Lobby")
	void RequestStartMatch(const FString& OverrideMatchMapPath = TEXT(""));

	/** Client/UMG call to change Locker (#01) outfit color index. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Lobby")
	void RequestSetOutfitColor(int32 ColorIndex);

	/** Client/UMG call to purchase an equipment upgrade at Rack #10 (legacy). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Lobby")
	void RequestPurchaseEquipmentUpgrade(EScrubbyEquipmentType EquipmentType);

	/** Client/UMG call to buy 1 unit of ItemId from the Lobby Shop into personal Storage. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Shop")
	void RequestBuyShopItem(FName ItemId);

	/** Client/UMG call to move 1 unit of ItemId from personal Storage into the shared Mission Loadout. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Shop")
	void RequestAddItemToLoadout(FName ItemId);

	/** Client/UMG call to remove 1 unit of ItemId owned by this player from the shared Mission Loadout. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Shop")
	void RequestRemoveItemFromLoadout(FName ItemId);

	/** Client RPC persisting server-authoritative Coins and Storage inventory to local SaveGame. */
	UFUNCTION(Client, Reliable)
	void Client_ApplyAuthoritativeProgression(const FScrubbyPlayerProgressionData& ServerData);

	/** Host-only UI call to select mission map, difficulty, and seed at Job Board (#02). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Lobby")
	void RequestSetJobSelection(const FString& MapPath, EScrubbyMissionDifficulty Difficulty, int32 Seed = 0);

	/** Host-only UI call to select a Job Board contract, Difficulty, and Seed together. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Lobby|Jobs")
	void RequestSelectJobById(FName JobId, EScrubbyMissionDifficulty Difficulty = EScrubbyMissionDifficulty::Easy, int32 Seed = 0);

	/** Host-only UI call to select only the mission Level/Job from JobCatalog (preserves current Difficulty). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Lobby|Jobs")
	void RequestSelectJob(FName JobId);

	/** Host-only UI call to change only the mission Difficulty (preserves currently selected Level/Job). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Lobby|Jobs")
	void RequestSetDifficulty(EScrubbyMissionDifficulty Difficulty);

	/** Host-only UI call to kick TargetPlayer from the lobby. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Lobby")
	void RequestKickPlayer(APlayerState* TargetPlayer);

	/** Returns true if this local controller belongs to the Listen Server lobby host. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby")
	bool IsLocalLobbyHost() const;

protected:
	/** Server RPC updating this player's replicated Ready flag on PlayerState. */
	UFUNCTION(Server, Reliable)
	void Server_SetLobbyReady(bool bReady);

	/** Server RPC requesting match start (validated for Lobby Host authority). */
	UFUNCTION(Server, Reliable)
	void Server_RequestStartMatch(const FString& OverrideMatchMapPath);

	UFUNCTION(Server, Reliable)
	void Server_SyncProgressionFromClient(const FScrubbyPlayerProgressionData& ClientData);

	UFUNCTION(Server, Reliable)
	void Server_SetOutfitColor(int32 ColorIndex);

	UFUNCTION(Server, Reliable)
	void Server_PurchaseEquipmentUpgrade(EScrubbyEquipmentType EquipmentType);

	UFUNCTION(Server, Reliable)
	void Server_BuyShopItem(FName ItemId);

	UFUNCTION(Server, Reliable)
	void Server_AddItemToLoadout(FName ItemId);

	UFUNCTION(Server, Reliable)
	void Server_RemoveItemFromLoadout(FName ItemId);

	UFUNCTION(Server, Reliable)
	void Server_SetJobSelection(const FString& MapPath, EScrubbyMissionDifficulty Difficulty, int32 Seed);

	UFUNCTION(Server, Reliable)
	void Server_SelectJobById(FName JobId, EScrubbyMissionDifficulty Difficulty, int32 Seed);

	UFUNCTION(Server, Reliable)
	void Server_SelectJob(FName JobId);

	UFUNCTION(Server, Reliable)
	void Server_SetDifficulty(EScrubbyMissionDifficulty Difficulty);

	UFUNCTION(Server, Reliable)
	void Server_KickPlayer(APlayerState* TargetPlayer);

	virtual void BeginPlay() override;
	virtual void OnRep_PlayerState() override;

private:
	void PushLocalProgressionToServer();
};
