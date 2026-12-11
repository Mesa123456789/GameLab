// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "ScrubbyProgressionTypes.generated.h"

class AActor;

/** Equipment types (kept for backwards compatibility with existing upgrade helpers). */
UENUM(BlueprintType)
enum class EScrubbyEquipmentType : uint8
{
	Mop      UMETA(DisplayName = "Mop"),
	Broom    UMETA(DisplayName = "Broom"),
	TrashBag UMETA(DisplayName = "Trash Bag")
};

/** Stack of a purchased item stored in the player's personal Storage. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyOwnedItemStack
{
	GENERATED_BODY()

	/** Catalog ItemId identifying this item type. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Shop")
	FName ItemId = NAME_None;

	/** Number of units owned in personal Storage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Shop", meta = (ClampMin = "0"))
	int32 Quantity = 0;
};

/** Single entry in the Lobby's shared Mission Loadout (items brought into the next mission). */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyMissionLoadoutEntry
{
	GENERATED_BODY()

	/** Catalog ItemId to spawn at the map starting point. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	FName ItemId = NAME_None;

	/** PlayerId of the player who contributed this item from their Storage. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	int32 OwnerPlayerId = INDEX_NONE;

	/** Display name of the contributing player (fallback match across ServerTravel). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	FString OwnerPlayerName;

	/** Replicated UniqueNetId string of the contributing player (primary match across ServerTravel). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	FString OwnerUniqueNetId;

	/** Number of units contributed by this player for this ItemId. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	int32 Quantity = 1;
};

/** Data-driven shop catalog definition for a buyable item in UScrubbyShopCatalogDataAsset. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyShopItemDefinition
{
	GENERATED_BODY()

	/** Unique identifier for this catalog item (e.g. "Mop_Lv2", "Mop_Lv3", "Broom_Lv2"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	FName ItemId = NAME_None;

	/** Localized display name shown in the Lobby Shop & Loadout UI. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	FText DisplayName;

	/** Coin price to buy 1 unit into personal Storage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop", meta = (ClampMin = "0"))
	int32 Cost = 5;

	/** Replicated Actor/Blueprint class spawned at the map's starting point when brought in Loadout. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	TSubclassOf<AActor> ItemActorClass;

	/** Maximum units of this item the team can bring together in one mission. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop", meta = (ClampMin = "1"))
	int32 MaxPerMission = 4;

	/** If > 0 and spawned actor has UScrubbyCleaningToolComponent, sets its ToolLevel (1..3). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop", meta = (ClampMin = "0", ClampMax = "3"))
	int32 ToolLevelOverride = 0;
};

/** Free starter item always spawned at the starting point of a map so broke/new players can always play. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyStarterItemSpawn
{
	GENERATED_BODY()

	/** Actor/Blueprint class to spawn for free (e.g. BP_Mop, BP_CobwebBroom, BP_GarbageBin). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	TSubclassOf<AActor> ActorClass;

	/** Number of free copies spawned at match start. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop", meta = (ClampMin = "1"))
	int32 Count = 1;

	/** If > 0 and spawned actor has UScrubbyCleaningToolComponent, sets its ToolLevel (1..3). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Shop", meta = (ClampMin = "0", ClampMax = "3"))
	int32 ToolLevelOverride = 1;
};

/** Per-player persistent progression data (Coins, Storage inventory, Locker outfit color). */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyPlayerProgressionData
{
	GENERATED_BODY()

	/** Total coins earned by this player across completed missions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Progression")
	int32 Coins = 0;

	/** Legacy Mop level (1..3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Progression", meta = (ClampMin = "1", ClampMax = "3"))
	int32 MopLevel = 1;

	/** Legacy Broom level (1..3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Progression", meta = (ClampMin = "1", ClampMax = "3"))
	int32 BroomLevel = 1;

	/** Legacy Trash Bag level (1..3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Progression", meta = (ClampMin = "1", ClampMax = "3"))
	int32 TrashBagLevel = 1;

	/** Selected locker outfit color preset index (0..N). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Progression", meta = (ClampMin = "0"))
	int32 SelectedOutfitColorIndex = 0;

	/** Items purchased and currently stored in this player's permanent personal Storage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Shop")
	TArray<FScrubbyOwnedItemStack> OwnedStorageItems;

	int32 GetLevelForType(EScrubbyEquipmentType Type) const
	{
		switch (Type)
		{
		case EScrubbyEquipmentType::Mop:
			return MopLevel;
		case EScrubbyEquipmentType::Broom:
			return BroomLevel;
		case EScrubbyEquipmentType::TrashBag:
			return TrashBagLevel;
		default:
			return 1;
		}
	}

	void SetLevelForType(EScrubbyEquipmentType Type, int32 NewLevel)
	{
		const int32 Clamped = FMath::Clamp(NewLevel, 1, 3);
		switch (Type)
		{
		case EScrubbyEquipmentType::Mop:
			MopLevel = Clamped;
			break;
		case EScrubbyEquipmentType::Broom:
			BroomLevel = Clamped;
			break;
		case EScrubbyEquipmentType::TrashBag:
			TrashBagLevel = Clamped;
			break;
		default:
			break;
		}
	}

	int32 GetOwnedItemCount(FName ItemId) const
	{
		if (ItemId.IsNone())
		{
			return 0;
		}

		for (const FScrubbyOwnedItemStack& Stack : OwnedStorageItems)
		{
			if (Stack.ItemId == ItemId)
			{
				return FMath::Max(0, Stack.Quantity);
			}
		}
		return 0;
	}

	bool AddOwnedItemCount(FName ItemId, int32 Delta)
	{
		if (ItemId.IsNone() || Delta == 0)
		{
			return false;
		}

		for (int32 i = 0; i < OwnedStorageItems.Num(); ++i)
		{
			if (OwnedStorageItems[i].ItemId == ItemId)
			{
				const int32 NewQty = OwnedStorageItems[i].Quantity + Delta;
				if (NewQty < 0)
				{
					return false;
				}
				if (NewQty == 0)
				{
					OwnedStorageItems.RemoveAt(i);
				}
				else
				{
					OwnedStorageItems[i].Quantity = NewQty;
				}
				return true;
			}
		}

		if (Delta < 0)
		{
			return false;
		}

		FScrubbyOwnedItemStack NewStack;
		NewStack.ItemId = ItemId;
		NewStack.Quantity = Delta;
		OwnedStorageItems.Add(NewStack);
		return true;
	}
};
