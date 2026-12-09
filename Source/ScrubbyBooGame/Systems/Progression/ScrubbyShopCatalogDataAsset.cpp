// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Progression/ScrubbyShopCatalogDataAsset.h"

bool UScrubbyShopCatalogDataAsset::FindItemById(FName ItemId, FScrubbyShopItemDefinition& OutItem) const
{
	if (ItemId.IsNone())
	{
		return false;
	}

	for (const FScrubbyShopItemDefinition& Entry : Items)
	{
		if (Entry.ItemId == ItemId)
		{
			OutItem = Entry;
			return true;
		}
	}

	return false;
}
