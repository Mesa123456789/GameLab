// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Progression/ScrubbyProgressionSubsystem.h"

#include "Kismet/GameplayStatics.h"
#include "Systems/Progression/ScrubbyProgressionSaveGame.h"
#include "Systems/Progression/ScrubbyShopCatalogDataAsset.h"

const FString UScrubbyProgressionSubsystem::SaveSlotName = TEXT("ScrubbyBoo_Profile");

void UScrubbyProgressionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadProgression();
}

int32 UScrubbyProgressionSubsystem::GetUpgradeCost(int32 CurrentLevel)
{
	if (CurrentLevel == 1)
	{
		return 5;
	}
	if (CurrentLevel == 2)
	{
		return 10;
	}
	return -1;
}

bool UScrubbyProgressionSubsystem::CanAffordUpgrade(EScrubbyEquipmentType EquipmentType) const
{
	const int32 CurrentLevel = CachedProgression.GetLevelForType(EquipmentType);
	const int32 Cost = GetUpgradeCost(CurrentLevel);
	return Cost > 0 && CachedProgression.Coins >= Cost;
}

void UScrubbyProgressionSubsystem::AddCoinsLocal(int32 DeltaCoins)
{
	if (DeltaCoins == 0)
	{
		return;
	}

	CachedProgression.Coins = FMath::Max(0, CachedProgression.Coins + DeltaCoins);
	SaveProgression();
	OnProgressionUpdated.Broadcast(CachedProgression);
}

void UScrubbyProgressionSubsystem::AddStorageItemsLocal(const TArray<FScrubbyOwnedItemStack>& ReturnedItems)
{
	bool bAnyChanged = false;
	for (const FScrubbyOwnedItemStack& Stack : ReturnedItems)
	{
		if (!Stack.ItemId.IsNone() && Stack.Quantity > 0)
		{
			if (CachedProgression.AddOwnedItemCount(Stack.ItemId, Stack.Quantity))
			{
				bAnyChanged = true;
			}
		}
	}

	if (bAnyChanged)
	{
		SaveProgression();
		OnProgressionUpdated.Broadcast(CachedProgression);
	}
}

void UScrubbyProgressionSubsystem::SetOutfitColorLocal(int32 ColorIndex)
{
	CachedProgression.SelectedOutfitColorIndex = FMath::Max(0, ColorIndex);
	SaveProgression();
	OnProgressionUpdated.Broadcast(CachedProgression);
}

void UScrubbyProgressionSubsystem::ApplyAuthoritativeProgression(const FScrubbyPlayerProgressionData& ServerData)
{
	CachedProgression = ServerData;
	CachedProgression.Coins = FMath::Max(0, CachedProgression.Coins);
	CachedProgression.MopLevel = FMath::Clamp(CachedProgression.MopLevel, 1, MaxEquipmentLevel);
	CachedProgression.BroomLevel = FMath::Clamp(CachedProgression.BroomLevel, 1, MaxEquipmentLevel);
	CachedProgression.TrashBagLevel = FMath::Clamp(CachedProgression.TrashBagLevel, 1, MaxEquipmentLevel);
	CachedProgression.SelectedOutfitColorIndex = FMath::Max(0, CachedProgression.SelectedOutfitColorIndex);

	for (int32 i = CachedProgression.OwnedStorageItems.Num() - 1; i >= 0; --i)
	{
		if (CachedProgression.OwnedStorageItems[i].ItemId.IsNone() || CachedProgression.OwnedStorageItems[i].Quantity <= 0)
		{
			CachedProgression.OwnedStorageItems.RemoveAt(i);
		}
	}

	SaveProgression();
	OnProgressionUpdated.Broadcast(CachedProgression);
}

void UScrubbyProgressionSubsystem::LoadProgression()
{
	if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0))
	{
		if (UScrubbyProgressionSaveGame* Loaded = Cast<UScrubbyProgressionSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0)))
		{
			CachedProgression = Loaded->ProgressionData;
			CachedProgression.MopLevel = FMath::Clamp(CachedProgression.MopLevel, 1, MaxEquipmentLevel);
			CachedProgression.BroomLevel = FMath::Clamp(CachedProgression.BroomLevel, 1, MaxEquipmentLevel);
			CachedProgression.TrashBagLevel = FMath::Clamp(CachedProgression.TrashBagLevel, 1, MaxEquipmentLevel);
			CachedProgression.Coins = FMath::Max(0, CachedProgression.Coins);
			return;
		}
	}

	CachedProgression = FScrubbyPlayerProgressionData();
}

void UScrubbyProgressionSubsystem::SaveProgression()
{
	if (UScrubbyProgressionSaveGame* SaveObj = Cast<UScrubbyProgressionSaveGame>(UGameplayStatics::CreateSaveGameObject(UScrubbyProgressionSaveGame::StaticClass())))
	{
		SaveObj->ProgressionData = CachedProgression;
		UGameplayStatics::SaveGameToSlot(SaveObj, SaveSlotName, 0);
	}
}

void UScrubbyProgressionSubsystem::ServerSetPendingMissionLoadout(const TArray<FScrubbyMissionLoadoutEntry>& Entries, UScrubbyShopCatalogDataAsset* Catalog)
{
	PendingMissionLoadout = Entries;
	PendingShopCatalog = Catalog;
}

void UScrubbyProgressionSubsystem::ServerClearPendingMissionLoadout()
{
	PendingMissionLoadout.Empty();
	PendingShopCatalog = nullptr;
}

void UScrubbyProgressionSubsystem::ServerSetPendingMissionJob(const FScrubbyPendingJobTransit& InJob)
{
	PendingMissionJob = InJob;
}

void UScrubbyProgressionSubsystem::ServerClearPendingMissionJob()
{
	PendingMissionJob = FScrubbyPendingJobTransit();
}
