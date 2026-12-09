// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/Progression/ScrubbyProgressionTypes.h"
#include "ScrubbyMissionEquipmentSpawnerBase.generated.h"

class USceneComponent;
class UScrubbyShopCatalogDataAsset;

/**
 * Place one instance at the starting point of each mission map.
 * Spawns:
 * 1) Free DefaultStarterItems so new players without coins always have basic tools.
 * 2) Purchased team MissionLoadout items brought from the Lobby (tagged with owner info
 *    so bringing them to the Exit Zone upon win returns them to the owner's Storage).
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyMissionEquipmentSpawnerBase : public AActor
{
	GENERATED_BODY()

public:
	AScrubbyMissionEquipmentSpawnerBase();

	virtual void BeginPlay() override;

protected:
	/** Root scene anchor marking the top-left corner of the spawn grid. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	TObjectPtr<USceneComponent> RootScene;

	/** Fallback ShopCatalog used if none was forwarded from Lobby during ServerTravel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	TObjectPtr<UScrubbyShopCatalogDataAsset> ShopCatalog;

	/** Free default items always spawned at the starting point of this map. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	TArray<FScrubbyStarterItemSpawn> DefaultStarterItems;

	/** Spacing (cm) between spawned equipment items in local space. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	FVector GridSpacing = FVector(75.0f, 75.0f, 0.0f);

	/** Number of columns before wrapping to the next row. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop", meta = (ClampMin = "1"))
	int32 GridColumns = 4;

	/** Vertical Z offset (cm) above this actor's origin when spawning items. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	float SpawnHeightOffset = 20.0f;

	/** Blueprint hook fired on Server after starter and purchased loadout items finish spawning. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Shop")
	void BP_OnEquipmentSpawned(int32 StarterCount, int32 PurchasedCount);

private:
	FTransform ComputeGridSlotTransform(int32 SlotIndex) const;
	AActor* SpawnEquipmentActor(TSubclassOf<AActor> ActorClass, const FTransform& SpawnTM, int32 ToolLevelOverride);
};
