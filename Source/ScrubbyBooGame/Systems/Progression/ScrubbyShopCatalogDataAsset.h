// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Systems/Progression/ScrubbyProgressionTypes.h"
#include "ScrubbyShopCatalogDataAsset.generated.h"

/**
 * DataAsset defining all items available for purchase in the Lobby Shop.
 */
UCLASS(BlueprintType)
class SCRUBBYBOOGAME_API UScrubbyShopCatalogDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** List of buyable items configured by designers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	TArray<FScrubbyShopItemDefinition> Items;

	/** Looks up an item definition by ItemId. Returns true if found. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	bool FindItemById(FName ItemId, FScrubbyShopItemDefinition& OutItem) const;
};
