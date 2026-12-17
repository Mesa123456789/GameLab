// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Systems/Progression/ScrubbyProgressionTypes.h"
#include "ScrubbyMissionPlayerState.generated.h"

class AScrubbyMissionPlayerState;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyMissionPlayerDurabilityUpdated, int32, CurrentDurability, int32, MaxDurability);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnScrubbyMissionPlayerSoulDetachedChanged, AScrubbyMissionPlayerState*, PlayerState, bool, bIsSoulDetached);

/**
 * Replicated match PlayerState tracking 3-step durability, soul-detached status,
 * round stats (falls, revives), and per-player coin rewards.
 */
UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyMissionPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AScrubbyMissionPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void CopyProperties(APlayerState* PlayerState) override;

	/** Fires on Server and all Clients whenever this player's durability changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Mission")
	FOnScrubbyMissionPlayerDurabilityUpdated OnPlayerDurabilityUpdated;

	/** Fires on Server and all Clients whenever this player enters or exits Soul-Detached state. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Mission")
	FOnScrubbyMissionPlayerSoulDetachedChanged OnPlayerSoulDetachedChanged;

	/** Server-only setter synchronizing current and max durability steps. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerSetDurability(int32 NewCurrent, int32 NewMax);

	/** Server-only setter marking whether this player is Soul-Detached. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerSetSoulDetached(bool bNewSoulDetached);

	/** Server-only increment when this player suffers a ragdoll knockdown. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerRecordFall();

	/** Server-only increment when this player successfully revives a teammate. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerRecordRevive();

	/** Server-only setter recording coins awarded to this player for the round. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerSetCoinsEarned(int32 NewCoinsEarned);

	/** Server-only setter synchronizing player equipment levels and outfit color from Lobby. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Mission")
	void ServerSetProgressionSnapshot(int32 InMopLevel, int32 InBroomLevel, int32 InTrashBagLevel, int32 InOutfitColorIndex);

	/** Server-only grant of purchased loadout items physically brought back to the Exit Zone. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Shop")
	void ServerGrantExtractedItems(const TArray<FScrubbyOwnedItemStack>& Items);

	/** Client-to-Server notification confirming this client finished building procedural map geometry for BuiltGenerationNonce. */
	UFUNCTION(Server, Reliable, Category = "ScrubbyBoo|MapGen")
	void Server_NotifyClientMapReady(int32 BuiltGenerationNonce);

	/** Returns current durability steps [0..MaxDurability]. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetCurrentDurability() const { return CurrentDurability; }

	/** Returns maximum durability steps (default 3). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetMaxDurability() const { return MaxDurability; }

	/** Returns true when this player's durability hit 0 (Soul-Detached). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	bool IsSoulDetached() const { return bIsSoulDetached; }

	/** Returns total ragdoll falls recorded for this player this round. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetFallCount() const { return FallCount; }

	/** Returns total revivals performed by this player this round. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetRevivesCount() const { return RevivesCount; }

	/** Returns coins earned by this player in the current/completed round. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetCoinsEarned() const { return CoinsEarned; }

	/** Returns replicated Mop upgrade level (1..3). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetMopLevel() const { return MopLevel; }

	/** Returns replicated Broom upgrade level (1..3). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetBroomLevel() const { return BroomLevel; }

	/** Returns replicated Trash Bag upgrade level (1..3). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetTrashBagLevel() const { return TrashBagLevel; }

	/** Returns replicated Locker outfit color index. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Mission")
	int32 GetSelectedOutfitColorIndex() const { return SelectedOutfitColorIndex; }

protected:
	/** Current durability steps replicated for HUD and teammate status. */
	UPROPERTY(ReplicatedUsing = OnRep_Durability, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 CurrentDurability = 3;

	/** Maximum durability steps replicated for HUD. */
	UPROPERTY(ReplicatedUsing = OnRep_Durability, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 MaxDurability = 3;

	/** True while this player is Soul-Detached awaiting revival. */
	UPROPERTY(ReplicatedUsing = OnRep_IsSoulDetached, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	bool bIsSoulDetached = false;

	/** Number of ragdoll falls suffered this round. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 FallCount = 0;

	/** Number of teammate revivals performed this round. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 RevivesCount = 0;

	/** Coins earned in this mission (persisted locally on owning client once awarded). */
	UPROPERTY(ReplicatedUsing = OnRep_CoinsEarned, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 CoinsEarned = 0;

	/** Replicated Mop level carried over from Lobby (1..3). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 MopLevel = 1;

	/** Replicated Broom level carried over from Lobby (1..3). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 BroomLevel = 1;

	/** Replicated Trash Bag level carried over from Lobby (1..3). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 TrashBagLevel = 1;

	/** Replicated outfit color index carried over from Lobby. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Mission")
	int32 SelectedOutfitColorIndex = 0;

	/** Purchased loadout items physically extracted at the Exit Zone for this player. */
	UPROPERTY(ReplicatedUsing = OnRep_ReturnedLoadoutItems, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	TArray<FScrubbyOwnedItemStack> ReturnedLoadoutItems;

	UFUNCTION()
	void OnRep_Durability();

	UFUNCTION()
	void OnRep_IsSoulDetached();

	UFUNCTION()
	void OnRep_CoinsEarned();

	UFUNCTION()
	void OnRep_ReturnedLoadoutItems();

private:
	bool bPersistedMissionCoins = false;
	bool bPersistedReturnedItems = false;
};
