// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/Progression/ScrubbyProgressionTypes.h"
#include "ScrubbyEquipmentRackBase.generated.h"

class APlayerController;
class USceneComponent;
class UScrubbyShopCatalogDataAsset;

/**
 * Thin C++ base for Lobby Station #10 (Equipment Rack / ชั้นอุปกรณ์ #10).
 * Provides UI/interactable helpers querying upgrade costs and forwarding upgrade requests
 * through AScrubbyLobbyPlayerController for server-authoritative coin deduction.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyEquipmentRackBase : public AActor
{
	GENERATED_BODY()

public:
	AScrubbyEquipmentRackBase();

	/** Returns coin cost for the player's next upgrade level on EquipmentType (-1 if already Lv.3). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Progression")
	int32 GetUpgradeCostForPlayer(const APlayerController* PlayerController, EScrubbyEquipmentType EquipmentType) const;

	/** Returns true if PlayerController has enough Coins and EquipmentType is below Lv.3. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Progression")
	bool CanPlayerAffordUpgrade(const APlayerController* PlayerController, EScrubbyEquipmentType EquipmentType) const;

	/** Client-callable helper requesting a server-validated upgrade for EquipmentType (legacy). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Progression")
	bool RequestUpgradeForPlayer(APlayerController* PlayerController, EScrubbyEquipmentType EquipmentType);

	/** Returns the active ShopCatalog DataAsset from Lobby GameState. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	UScrubbyShopCatalogDataAsset* GetShopCatalog() const;

	/** Client-callable helper buying 1 unit of ItemId into the player's personal Storage. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Shop")
	bool RequestBuyItemForPlayer(APlayerController* PlayerController, FName ItemId);

	/** Client-callable helper adding 1 unit of ItemId from Storage to the shared Mission Loadout. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Shop")
	bool RequestAddToLoadoutForPlayer(APlayerController* PlayerController, FName ItemId);

	/** Client-callable helper removing 1 unit of ItemId from the shared Mission Loadout. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Shop")
	bool RequestRemoveFromLoadoutForPlayer(APlayerController* PlayerController, FName ItemId);

protected:
	/** Root scene anchor for Blueprint rack mesh & interaction collider. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Progression")
	TObjectPtr<USceneComponent> RootScene;

	/** Cosmetic Blueprint hook fired on the requesting client when an upgrade request is dispatched. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Progression")
	void BP_OnUpgradeRequested(APlayerController* PlayerController, EScrubbyEquipmentType EquipmentType);
};
