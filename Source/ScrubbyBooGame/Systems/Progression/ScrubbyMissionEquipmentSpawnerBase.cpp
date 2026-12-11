// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Progression/ScrubbyMissionEquipmentSpawnerBase.h"

#include "Components/SceneComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "ScrubbyBooGame.h"
#include "Systems/Cleaning/ScrubbyCleaningToolComponent.h"
#include "Systems/Progression/ScrubbyLoadoutItemTagComponent.h"
#include "Systems/Progression/ScrubbyProgressionSubsystem.h"
#include "Systems/Progression/ScrubbyShopCatalogDataAsset.h"

AScrubbyMissionEquipmentSpawnerBase::AScrubbyMissionEquipmentSpawnerBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);
}

void AScrubbyMissionEquipmentSpawnerBase::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority())
	{
		return;
	}

	int32 SlotIndex = 0;
	int32 StarterSpawned = 0;
	int32 PurchasedSpawned = 0;

	// 1. Always spawn free default starter items for beginners / zero-coin runs.
	for (const FScrubbyStarterItemSpawn& Starter : DefaultStarterItems)
	{
		if (!Starter.ActorClass)
		{
			continue;
		}

		for (int32 i = 0; i < FMath::Max(1, Starter.Count); ++i)
		{
			const FTransform SlotTM = ComputeGridSlotTransform(SlotIndex++);
			if (AActor* SpawnedStarter = SpawnEquipmentActor(Starter.ActorClass, SlotTM, Starter.ToolLevelOverride))
			{
				UE_LOG(LogScrubbyBooGame, Log, TEXT("[EquipmentSpawner] Spawned starter %s (Replicates=%s, ToolLevelOverride=%d)."),
					*GetNameSafe(SpawnedStarter),
					SpawnedStarter->GetIsReplicated() ? TEXT("true") : TEXT("false"),
					Starter.ToolLevelOverride);
				++StarterSpawned;
			}
		}
	}

	// 2. Spawn all purchased items queued from Lobby's shared Mission Loadout.
	if (const UWorld* World = GetWorld())
	{
		if (const UGameInstance* GI = World->GetGameInstance())
		{
			if (UScrubbyProgressionSubsystem* ProgSub = GI->GetSubsystem<UScrubbyProgressionSubsystem>())
			{
				const UScrubbyShopCatalogDataAsset* EffectiveCatalog = ProgSub->GetPendingShopCatalog()
					? ProgSub->GetPendingShopCatalog()
					: ShopCatalog.Get();

				if (EffectiveCatalog)
				{
					const TArray<FScrubbyMissionLoadoutEntry>& PendingEntries = ProgSub->GetPendingMissionLoadout();
					for (const FScrubbyMissionLoadoutEntry& Entry : PendingEntries)
					{
						FScrubbyShopItemDefinition ItemDef;
						if (!EffectiveCatalog->FindItemById(Entry.ItemId, ItemDef) || !ItemDef.ItemActorClass)
						{
							continue;
						}

						for (int32 i = 0; i < FMath::Max(1, Entry.Quantity); ++i)
						{
							const FTransform SlotTM = ComputeGridSlotTransform(SlotIndex++);
							if (AActor* Spawned = SpawnEquipmentActor(ItemDef.ItemActorClass, SlotTM, ItemDef.ToolLevelOverride))
							{
								UScrubbyLoadoutItemTagComponent* TagComp = NewObject<UScrubbyLoadoutItemTagComponent>(Spawned);
								if (TagComp)
								{
									TagComp->RegisterComponent();
									TagComp->ServerInitializeTag(Entry.ItemId, Entry.OwnerPlayerId, Entry.OwnerPlayerName, Entry.OwnerUniqueNetId);
								}

								if (!Spawned->GetIsReplicated())
								{
									UE_LOG(LogScrubbyBooGame, Warning,
										TEXT("[EquipmentSpawner] Purchased item '%s' (%s) has bReplicates=false! Clients will not see or grab it."),
										*Entry.ItemId.ToString(), *GetNameSafe(Spawned));
								}
								else
								{
									UE_LOG(LogScrubbyBooGame, Log,
										TEXT("[EquipmentSpawner] Spawned purchased '%s' (%s, ToolLevel=%d) for buyer '%s' (PlayerId=%d, NetId=%s)."),
										*Entry.ItemId.ToString(), *GetNameSafe(Spawned), ItemDef.ToolLevelOverride,
										*Entry.OwnerPlayerName, Entry.OwnerPlayerId, *Entry.OwnerUniqueNetId);
								}
								++PurchasedSpawned;
							}
						}
					}
				}

				ProgSub->ServerClearPendingMissionLoadout();
			}
		}
	}

	BP_OnEquipmentSpawned(StarterSpawned, PurchasedSpawned);
}

FTransform AScrubbyMissionEquipmentSpawnerBase::ComputeGridSlotTransform(int32 SlotIndex) const
{
	const int32 Cols = FMath::Max(1, GridColumns);
	const int32 Row = SlotIndex / Cols;
	const int32 Col = SlotIndex % Cols;

	const FVector LocalOffset(
		static_cast<float>(Row) * GridSpacing.X,
		static_cast<float>(Col) * GridSpacing.Y,
		SpawnHeightOffset);

	return FTransform(GetActorRotation(), GetActorTransform().TransformPosition(LocalOffset));
}

AActor* AScrubbyMissionEquipmentSpawnerBase::SpawnEquipmentActor(TSubclassOf<AActor> ActorClass, const FTransform& SpawnTM, int32 ToolLevelOverride)
{
	UWorld* World = GetWorld();
	if (!World || !ActorClass)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	AActor* Spawned = World->SpawnActor<AActor>(ActorClass, SpawnTM, SpawnParams);
	if (Spawned && ToolLevelOverride > 0)
	{
		if (UScrubbyCleaningToolComponent* ToolComp = Spawned->FindComponentByClass<UScrubbyCleaningToolComponent>())
		{
			ToolComp->ServerSetToolLevel(ToolLevelOverride);
		}
	}

	return Spawned;
}
